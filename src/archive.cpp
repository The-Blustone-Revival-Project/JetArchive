// SPDX-License-Identifier: GPL-3.0-only
#include "jetarchive/archive.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <random>
#include <sstream>
#include <system_error>
#include <unordered_set>
#include <zlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#else
#include <cerrno>
#include <openssl/sha.h>
#include <sys/stat.h>
#endif

namespace jetarchive {
namespace fs = std::filesystem;
namespace {
constexpr std::size_t header_size = 24;
constexpr std::uint64_t max_archive_bytes = 1024ull * 1024 * 1024;
constexpr std::string_view catalog_magic = "JetArchive-Catalog/2\n";
constexpr std::string_view legacy_catalog_magic = "JetArchive-Catalog/1\n";
constexpr std::string_view native_alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ._";

std::uint32_t word(std::span<const std::uint8_t> bytes, std::size_t at) {
    return bytes[at] | (std::uint32_t(bytes[at + 1]) << 8)
        | (std::uint32_t(bytes[at + 2]) << 16) | (std::uint32_t(bytes[at + 3]) << 24);
}

void append_word(Bytes& bytes, std::uint32_t value) {
    for (int i = 0; i != 4; ++i) {
        bytes.push_back(static_cast<std::uint8_t>(value));
        value >>= 8;
    }
}

std::string sha256(std::span<const std::uint8_t> bytes) {
    std::array<std::uint8_t, 32> hash{};
#ifdef _WIN32
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                   const_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(bytes.size()),
                   hash.data(), static_cast<ULONG>(hash.size())) < 0)
        throw Error("SHA-256 computation failed");
#else
    if (!SHA256(bytes.data(), bytes.size(), hash.data()))
        throw Error("SHA-256 computation failed");
#endif
    constexpr std::string_view hex = "0123456789abcdef";
    std::string result;
    for (auto byte : hash) {
        result += hex[byte >> 4];
        result += hex[byte & 15];
    }
    return result;
}

bool valid_name(std::string_view name) {
    if (name.size() > 255) return false;
    std::size_t pos = 0;
    while (pos < name.size()) {
        const auto start = static_cast<unsigned char>(name[pos++]);
        if (start < 32 || start == 127) return false;
        if (start < 128) continue;
        if (start < 0xc2 || start > 0xf4) return false;
        const auto continuation = start < 0xe0 ? 1u : start < 0xf0 ? 2u : 3u;
        if (continuation > name.size() - pos) return false;
        const auto second = static_cast<unsigned char>(name[pos]);
        if ((start == 0xe0 && second < 0xa0) || (start == 0xed && second > 0x9f)
            || (start == 0xf0 && second < 0x90) || (start == 0xf4 && second > 0x8f)) return false;
        for (unsigned i = 0; i < continuation; ++i)
            if ((static_cast<unsigned char>(name[pos++]) & 0xc0) != 0x80) return false;
    }
    return true;
}

std::uint32_t type_flags(std::span<const std::uint8_t> data) {
    if (data.size() < 2) return 0;
    const std::string_view tag(reinterpret_cast<const char*>(data.data()), 2);
    if (tag != "RW" && tag != "I2" && tag != "S2" && tag != "AT" && tag != "SN") return 0;
    return (std::uint32_t(data[0]) << 16) | (std::uint32_t(data[1]) << 24);
}

void transaction(const fs::path& path, bool overwrite, const auto& write) {
    const auto parent = path.has_parent_path() ? path.parent_path() : fs::path(".");
    std::random_device random;
    fs::path directory;
    for (int attempt = 0; attempt != 32; ++attempt) {
        auto candidate = parent / (".jetarc-" + std::to_string(random()));
#ifdef _WIN32
        const bool reserved = fs::create_directory(candidate);
#else
        const bool reserved = ::mkdir(candidate.c_str(), S_IRWXU) == 0;
        if (!reserved && errno != EEXIST)
            throw std::system_error(errno, std::generic_category(), "could not reserve temporary directory");
#endif
        if (reserved) {
            directory = std::move(candidate);
            break;
        }
    }
    if (directory.empty()) throw Error("could not reserve a temporary directory");
    struct Cleanup {
        fs::path directory;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove(directory / "data", ignored);
            fs::remove(directory, ignored);
        }
    } cleanup{directory};
    const auto temporary = directory / "data";
    write(temporary);
#ifdef _WIN32
    const bool replacing = overwrite && fs::exists(path);
    const auto published = replacing
        ? ReplaceFileW(path.c_str(), temporary.c_str(), nullptr, 0, nullptr, nullptr)
        : MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH);
    if (!published)
        throw std::system_error(static_cast<int>(GetLastError()), std::system_category(),
                                "could not publish output");
#else
    if (overwrite) {
        constexpr auto access = fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all;
        if (fs::exists(path)) fs::permissions(temporary, fs::status(path).permissions() & access);
        fs::rename(temporary, path);
    }
    else fs::create_hard_link(temporary, path);
#endif
}

void emit(std::ofstream& stream, std::span<const std::uint8_t> bytes) {
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
} // namespace

std::string format_id(std::uint64_t id) {
    std::array<char, 16> buffer{};
    auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), id, 16);
    const auto length = static_cast<std::size_t>(result.ptr - buffer.data());
    return std::string(16 - length, '0') + std::string(buffer.data(), length);
}

std::uint64_t native_id(std::string_view name) {
    if (name.empty() || name.size() > 12) throw Error("native names require 1 to 12 characters");
    std::uint64_t id = 0;
    for (char c : name) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c == '[') c = '.';
        const auto digit = native_alphabet.find(c);
        if (digit == std::string_view::npos) throw Error("invalid character in native name");
        id = id * 38 + digit;
    }
    return id;
}

std::string native_name(std::uint64_t id) {
    std::string name;
    do {
        name += native_alphabet[id % 38];
        id /= 38;
    } while (id);
    if (name.size() > 12) return {};
    std::ranges::reverse(name);
    return name;
}

bool valid_filename(std::string_view filename) {
    if (filename.empty() || !valid_name(filename) || filename.back() == '.' || filename.back() == ' '
        || filename.find_first_of("/\\:\"<>|?*") != std::string_view::npos) return false;
    auto stem = filename.substr(0, filename.find('.'));
    while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1);
    std::string upper(stem);
    for (char& c : upper) if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL"
        || upper == "CONIN$" || upper == "CONOUT$") return false;
    if (upper.starts_with("COM") || upper.starts_with("LPT")) {
        const auto suffix = std::string_view(upper).substr(3);
        if ((suffix.size() == 1 && suffix[0] >= '0' && suffix[0] <= '9')
            || suffix == "\xc2\xb9" || suffix == "\xc2\xb2" || suffix == "\xc2\xb3") return false;
    }
    return true;
}

Bytes read_file(const fs::path& path, std::uint64_t limit) {
    if (!fs::is_regular_file(path)) throw Error("input is not a regular file");
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    const auto size = stream.tellg();
    if (size < 0 || static_cast<std::uint64_t>(size) > limit)
        throw Error("input could not be sized or exceeds the configured limit");
    Bytes bytes(static_cast<std::size_t>(size));
    stream.seekg(0);
    if (!bytes.empty() && !stream.read(reinterpret_cast<char*>(bytes.data()), size))
        throw Error("could not read input");
    if (stream.peek() != std::char_traits<char>::eof()) throw Error("input size changed during read");
    return bytes;
}

void write_file(const fs::path& path, std::span<const std::uint8_t> bytes, bool overwrite) {
    transaction(path, overwrite, [&](const fs::path& temp) {
        std::ofstream stream(temp, std::ios::binary);
        stream.exceptions(std::ios::badbit | std::ios::failbit);
        emit(stream, bytes);
        stream.close();
    });
}

Archive Archive::open(const fs::path& path) {
    return parse(read_file(path, max_archive_bytes));
}

Archive Archive::parse(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > max_archive_bytes) throw Error("archive exceeds the configured limit");
    Archive result;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        Resource entry;
        std::uint64_t total = 0;
        std::uint32_t flags{};
        do {
            if (bytes.size() - offset < header_size) throw Error("truncated block header");
            auto header = bytes.subspan(offset, header_size);
            const auto declared = word(header, 0), unpacked = word(header, 4), stored = word(header, 8);
            const auto id = std::uint64_t(word(header, 12)) | (std::uint64_t(word(header, 16)) << 32);
            if (!stored || !unpacked || unpacked > declared || declared > max_resource_bytes
                || stored > bytes.size() - offset - header_size)
                throw Error("invalid block lengths at byte " + std::to_string(offset));
            if (entry.blocks.empty()) {
                entry.id = id;
                entry.size = declared;
                flags = word(header, 20);
            }
            if (entry.id != id || entry.size != declared || total + unpacked > declared
                || (declared != unpacked && ((word(header, 20) & 0xffff) != entry.blocks.size()
                    || (word(header, 20) >> 16) != (flags >> 16))))
                throw Error("invalid multipart resource " + format_id(id));
            auto encoded = bytes.subspan(offset, header_size + stored);
            entry.blocks.push_back(Block{Bytes(encoded.begin(), encoded.end())});
            offset += encoded.size();
            total += unpacked;
        } while (total < entry.size);
        result.resources_.push_back(std::move(entry));
    }
    result.read_catalog();
    return result;
}

Bytes Archive::decode(const Resource& entry) {
    Bytes result(entry.size);
    std::size_t offset = 0;
    for (const auto& block : entry.blocks) {
        const auto unpacked = word(block.encoded, 4), stored = word(block.encoded, 8);
        auto source = block.encoded.data() + header_size;
        if (stored == unpacked) std::copy_n(source, stored, result.data() + offset);
        else {
            uLongf output_size = unpacked;
            uLong source_size = stored;
            if (uncompress2(result.data() + offset, &output_size, source, &source_size) != Z_OK
                || output_size != unpacked || source_size != stored)
                throw Error("invalid compressed data in resource " + format_id(entry.id));
        }
        offset += unpacked;
    }
    return result;
}

Archive::Resource Archive::encode(std::uint64_t id, std::span<const std::uint8_t> data,
                                  std::uint32_t flags) {
    if (data.empty() || data.size() > max_resource_bytes) throw Error("invalid resource size");
    const auto size = static_cast<std::uint32_t>(data.size());
    Bytes encoded;
    for (auto value : {size, size, size, static_cast<std::uint32_t>(id),
                       static_cast<std::uint32_t>(id >> 32), flags})
        append_word(encoded, value);
    encoded.insert(encoded.end(), data.begin(), data.end());
    return Resource{id, size, {{std::move(encoded)}}, {}, {}};
}

std::vector<Entry> Archive::entries() const {
    std::vector<Entry> result;
    result.reserve(resources_.size());
    for (const auto& resource : resources_)
        result.push_back({resource.id, resource.size, resource.blocks.size(), resource.filename});
    return result;
}

Entry Archive::entry(std::size_t index) const {
    const auto& resource = resources_.at(index);
    return {resource.id, resource.size, resource.blocks.size(), resource.filename};
}

std::size_t Archive::resolve(std::string_view selector) const {
    if (selector.starts_with("#")) {
        selector.remove_prefix(1);
        std::size_t index{};
        auto parsed = std::from_chars(selector.data(), selector.data() + selector.size(), index);
        if (parsed.ec != std::errc{} || parsed.ptr != selector.data() + selector.size()
            || index >= resources_.size()) throw Error("invalid resource index");
        return index;
    }
    const bool by_filename = selector.starts_with("filename:");
    if (by_filename) selector.remove_prefix(9);
    else if (selector.starts_with("native:")) selector.remove_prefix(7);
    const auto id = by_filename ? 0 : native_id(selector);
    std::vector<std::size_t> matches;
    for (std::size_t index = 0; index < resources_.size(); ++index) {
        const auto& entry = resources_[index];
        if (by_filename ? !selector.empty() && entry.filename == selector : entry.id == id)
            matches.push_back(index);
    }
    if (matches.empty()) throw Error("resource not found");
    if (matches.size() > 1) {
        std::string message = "ambiguous resource selector; use one of";
        for (const auto index : std::span(matches).first(std::min<std::size_t>(matches.size(), 8)))
            message += " #" + std::to_string(index);
        if (matches.size() > 8) message += " (see list for all matches)";
        throw Error(message);
    }
    return matches.front();
}

Bytes Archive::extract(std::size_t index) const {
    const auto& entry = resources_.at(index);
    auto bytes = decode(entry);
    if (!entry.digest.empty() && sha256(bytes) != entry.digest)
        throw Error("catalog hash mismatch for " + format_id(entry.id));
    return bytes;
}

void Archive::verify() const {
    for (std::size_t index = 0; index < resources_.size(); ++index)
        (void)extract(index);
}

void Archive::add(std::uint64_t id, std::span<const std::uint8_t> data, std::string filename) {
    if (id == catalog_id) throw Error("reserved catalog resource ID");
    if (!filename.empty() && !valid_filename(filename)) throw Error("invalid catalog filename");
    for (const auto& entry : resources_)
        if (entry.id == id || (!filename.empty() && entry.filename == filename)) throw Error("duplicate resource");
    auto entry = encode(id, data, type_flags(data));
    entry.filename = std::move(filename);
    resources_.push_back(std::move(entry));
    if (!resources_.back().filename.empty()) enable_catalog();
}

void Archive::replace(std::size_t index, std::span<const std::uint8_t> data) {
    auto& previous = resources_.at(index);
    const auto& header = previous.blocks.front().encoded;
    auto entry = encode(previous.id, data, word(header, 20));
    entry.filename = previous.filename;
    previous = std::move(entry);
}

void Archive::set_filename(std::size_t index, std::string filename) {
    auto& target = resources_.at(index);
    if (!filename.empty() && !valid_filename(filename)) throw Error("invalid catalog filename");
    for (const auto& entry : resources_)
        if (&entry != &target && !filename.empty() && entry.filename == filename)
            throw Error("duplicate catalog filename");
    if (!filename.empty()) enable_catalog();
    target.filename = std::move(filename);
}

void Archive::erase(std::size_t index) {
    (void)resources_.at(index);
    resources_.erase(resources_.begin() + static_cast<std::ptrdiff_t>(index));
}

void Archive::remove_catalog() noexcept {
    catalog_ = false;
    for (auto& entry : resources_) {
        entry.filename.clear();
        entry.digest.clear();
    }
}

Bytes Archive::catalog_payload() const {
    std::string text(catalog_magic);
    for (const auto& entry : resources_) {
        if (entry.id == catalog_id) throw Error("archive already uses the reserved catalog ID");
        text += format_id(entry.id) + '\t' + std::to_string(entry.size) + '\t'
            + sha256(decode(entry)) + '\t' + entry.filename + '\n';
    }
    if (text.size() > max_resource_bytes - 6) throw Error("catalog exceeds the configured limit");
    Bytes result{'R', 'W'};
    append_word(result, static_cast<std::uint32_t>(text.size()));
    result.insert(result.end(), text.begin(), text.end());
    return result;
}

void Archive::read_catalog() {
    for (std::size_t i = 0; i + 1 < resources_.size(); ++i) {
        const auto& entry = resources_[i];
        if (entry.id != catalog_id) continue;
        const auto data = decode(entry);
        if (data.size() < 6 || data[0] != 'R' || data[1] != 'W') continue;
        const std::string_view text(reinterpret_cast<const char*>(data.data() + 6), data.size() - 6);
        if (text.starts_with("JetArchive-Catalog/"))
            throw Error("archive catalog must be the last logical resource");
    }
    if (resources_.empty() || resources_.back().id != catalog_id) return;
    const auto data = decode(resources_.back());
    if (data.size() < 6 || data[0] != 'R' || data[1] != 'W') return;
    const std::string_view text(reinterpret_cast<const char*>(data.data() + 6), data.size() - 6);
    if (!text.starts_with("JetArchive-Catalog/")) return;
    const bool legacy = text.starts_with(legacy_catalog_magic);
    if ((!legacy && !text.starts_with(catalog_magic)) || word(data, 2) != text.size() || text.back() != '\n'
        || resources_.back().blocks.size() != 1)
        throw Error("invalid or unsupported archive catalog");
    resources_.pop_back();
    std::istringstream lines(std::string(text.substr(catalog_magic.size())));
    std::unordered_set<std::string> names;
    for (auto& entry : resources_) {
        std::string line, id, size;
        if (!std::getline(lines, line)) throw Error("catalog is missing an entry");
        std::istringstream fields(line);
        std::getline(fields, id, '\t');
        std::getline(fields, size, '\t');
        std::getline(fields, entry.digest, '\t');
        std::getline(fields, entry.filename);
        const auto full_id = format_id(entry.id);
        if (id != std::string_view(full_id).substr(legacy ? 8 : 0) || size != std::to_string(entry.size)
            || std::ranges::count(line, '\t') != 3
            || entry.digest.size() != 64
            || entry.digest.find_first_not_of("0123456789abcdef") != std::string::npos
            || !valid_name(entry.filename) || (!entry.filename.empty() && !names.insert(entry.filename).second))
            throw Error("catalog entry does not match the archive");
    }
    std::string extra;
    if (std::getline(lines, extra)) throw Error("catalog has extra entries");
    catalog_ = true;
}

void Archive::save(const fs::path& path, bool overwrite) const {
    verify();
    transaction(path, overwrite, [&](const fs::path& temp) {
        std::ofstream stream(temp, std::ios::binary);
        stream.exceptions(std::ios::badbit | std::ios::failbit);
        for (const auto& entry : resources_)
            for (const auto& block : entry.blocks) emit(stream, block.encoded);
        if (catalog_) {
            const auto metadata = encode(catalog_id, catalog_payload(), 0x57520000);
            emit(stream, metadata.blocks.front().encoded);
        }
        stream.close();
        open(temp).verify();
    });
}
} // namespace jetarchive
