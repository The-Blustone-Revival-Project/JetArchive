// SPDX-License-Identifier: GPL-3.0-only
#include "jetarchive/archive.hpp"

#include <iostream>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {
namespace ja = jetarchive;
namespace fs = std::filesystem;
constexpr std::string_view usage =
    "JetArchive " JETARCHIVE_VERSION "\n"
    "  jetarc --version\n"
    "  jetarc list ARCHIVE [--json]\n"
    "  jetarc verify ARCHIVE\n"
    "  jetarc extract ARCHIVE SELECTOR [OUTPUT]\n"
    "  jetarc extract-all ARCHIVE NEW_DIRECTORY\n"
    "  jetarc create ARCHIVE [--catalog]\n"
    "  jetarc add ARCHIVE INPUT [--native NAME] [--filename FILENAME]\n"
    "  jetarc replace ARCHIVE SELECTOR INPUT\n"
    "  jetarc delete ARCHIVE SELECTOR\n"
    "  jetarc filename ARCHIVE SELECTOR FILENAME\n"
    "  jetarc catalog ARCHIVE enable|remove\n"
    "  jetarc repack ARCHIVE OUTPUT\n"
    "Selectors: native NAME, native:NAME, filename:FILENAME, or #0-based-index.\n";

fs::path path(const std::string& value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

std::string utf8(const fs::path& value) {
    const auto bytes = value.u8string();
    return {bytes.begin(), bytes.end()};
}

std::string quote(std::string_view value) {
    std::string result = "\"";
    for (auto c : value) {
        if (c == '"' || c == '\\') result += '\\';
        result += c;
    }
    return result + '"';
}

void list(const ja::Archive& archive, bool json) {
    if (json) std::cout << '[';
    std::size_t index = 0;
    for (const auto& entry : archive.entries()) {
        if (json) {
            if (index) std::cout << ',';
            std::cout << "{\"index\":" << index << ",\"id\":" << quote(ja::format_id(entry.id))
                << ",\"size\":" << entry.size << ",\"blocks\":" << entry.blocks
                << ",\"native_name\":" << quote(ja::native_name(entry.id))
                << ",\"filename\":" << quote(entry.filename) << '}';
        } else {
            std::cout << '#' << index << '\t' << ja::format_id(entry.id) << '\t'
                << entry.size << '\t' << entry.blocks << '\t' << ja::native_name(entry.id)
                << '\t' << entry.filename << '\n';
        }
        ++index;
    }
    if (json) std::cout << "]\n";
}

class WriteLock {
public:
    explicit WriteLock(const fs::path& archive) : directory_(archive) {
        directory_ += ".jetarc-lock";
        if (!fs::create_directory(directory_))
            throw ja::Error("archive is locked by another jetarc writer");
    }
    ~WriteLock() {
        std::error_code ignored;
        fs::remove(directory_, ignored);
    }
    WriteLock(const WriteLock&) = delete;
    WriteLock& operator=(const WriteLock&) = delete;

private:
    fs::path directory_;
};

std::string extension(const ja::Bytes& bytes) {
    const std::string_view prefix(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (prefix.starts_with("I2V2")) return ".i2v2";
    if (prefix.starts_with("I2")) return ".i2";
    if (prefix.starts_with("S2")) return ".s2";
    if (prefix.starts_with("RW")) return ".rw";
    if (prefix.starts_with("AT")) return ".at";
    if (prefix.starts_with("SN")) return ".sn";
    return ".bin";
}

std::string extraction_name(const ja::Entry& entry, std::size_t index, const ja::Bytes& bytes) {
    if (entry.filename.empty()) return std::to_string(index) + "_" + ja::format_id(entry.id) + extension(bytes);
    if (!ja::valid_filename(entry.filename))
        throw ja::Error("unsafe catalog filename; supply an explicit output path or change the catalog filename");
    return entry.filename;
}

void extract_all(const ja::Archive& archive, const fs::path& output) {
    archive.verify();
    std::unordered_set<std::string> used;
    std::vector<fs::path> targets;
    for (std::size_t index = 0; index < archive.entry_count(); ++index) {
        const auto entry = archive.entry(index);
        auto filename = extraction_name(entry, index, entry.filename.empty() ? archive.extract(index) : ja::Bytes{});
        targets.push_back(output / path(filename));
        for (auto& ch : filename) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        if (!used.insert(filename).second) throw ja::Error("catalog filenames collide on extraction");
    }
    std::vector<fs::path> written;
    written.reserve(archive.entry_count());
    if (!fs::create_directory(output)) throw ja::Error("extract-all requires a new directory");
    try {
        for (std::size_t index = 0; index < archive.entry_count(); ++index) {
            ja::write_file(targets[index], archive.extract(index));
            written.push_back(std::move(targets[index]));
        }
    } catch (...) {
        std::error_code ignored;
        for (const auto& target : written) fs::remove(target, ignored);
        fs::remove(output, ignored);
        throw;
    }
}

void add_entry(ja::Archive& archive, const std::vector<std::string>& args) {
    const auto input = path(args[2]);
    std::optional<std::string> native, filename;
    for (std::size_t i = 3; i < args.size(); i += 2) {
        if (i + 1 == args.size()) throw ja::Error("missing add option value");
        if (args[i] == "--native" && !native) native = args[i + 1];
        else if (args[i] == "--filename" && !filename) filename = args[i + 1];
        else throw ja::Error("invalid or repeated add option");
    }
    const auto id = ja::native_id(native.value_or(utf8(input.stem())));
    if (filename && filename->empty()) throw ja::Error("expected a catalog filename");
    if (!filename && archive.has_catalog()) filename = utf8(input.filename());
    archive.add(id, ja::read_file(input), filename.value_or(""));
}

int run(const std::vector<std::string>& args) {
    const auto count = args.size();
    if (count == 1 && (args[0] == "--help" || args[0] == "-h" || args[0] == "--version")) {
        std::cout << (args[0] == "--version" ? "JetArchive " JETARCHIVE_VERSION "\n" : usage);
        return 0;
    }
    if (count < 2) throw ja::Error("expected a command and archive; see --help");
    const auto& cmd = args[0];
    const auto file = path(args[1]);
    if (cmd == "create" && (count == 2 || (count == 3 && args[2] == "--catalog"))) {
        ja::Archive archive;
        if (count == 3) archive.enable_catalog();
        archive.save(file);
    } else if (cmd == "list" && (count == 2 || (count == 3 && args[2] == "--json"))) {
        list(ja::Archive::open(file), count == 3);
    } else if (cmd == "verify" && count == 2) {
        const auto archive = ja::Archive::open(file);
        archive.verify();
        std::cout << archive.entries().size() << " resources verified"
                  << (archive.has_catalog() ? " with SHA-256" : " without catalog hashes") << '\n';
    } else if (cmd == "repack" && count == 3) {
        ja::Archive::open(file).save(path(args[2]));
    } else if (cmd == "extract" && (count == 3 || count == 4)) {
        const auto archive = ja::Archive::open(file);
        const auto index = archive.resolve(args[2]);
        const auto bytes = archive.extract(index);
        ja::write_file(path(count == 4 ? args[3] : extraction_name(archive.entry(index), index, bytes)), bytes);
    } else if (cmd == "extract-all" && count == 3) {
        extract_all(ja::Archive::open(file), path(args[2]));
    } else if ((cmd == "add" && count >= 3)
               || ((cmd == "replace" || cmd == "filename") && count == 4) || (cmd == "delete" && count == 3)
               || (cmd == "catalog" && count == 3 && (args[2] == "enable" || args[2] == "remove"))) {
        const auto target = fs::canonical(file);
        const WriteLock lock(target);
        auto archive = ja::Archive::open(target);
        archive.verify();
        if (cmd == "add") add_entry(archive, args);
        else if (cmd == "replace") archive.replace(archive.resolve(args[2]), ja::read_file(path(args[3])));
        else if (cmd == "filename") archive.set_filename(archive.resolve(args[2]), args[3]);
        else if (cmd == "delete") archive.erase(archive.resolve(args[2]));
        else if (args[2] == "enable") archive.enable_catalog();
        else archive.remove_catalog();
        archive.save(target, true);
    } else {
        throw ja::Error("invalid command or arguments; see --help");
    }
    return 0;
}

int entry(const auto& arguments) {
    try {
        return run(arguments());
    } catch (const std::exception& error) {
        std::cerr << "jetarc: " << error.what() << '\n';
        return 1;
    }
}
} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    return entry([&] {
        std::vector<std::string> args;
        for (int i = 1; i < argc; ++i) {
            int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1, nullptr, 0,
                                           nullptr, nullptr);
            if (!size) throw ja::Error("invalid Unicode argument");
            std::string converted(static_cast<std::size_t>(size), '\0');
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1, converted.data(),
                                size, nullptr, nullptr);
            converted.pop_back();
            args.push_back(std::move(converted));
        }
        return args;
    });
}
#else
int main(int argc, char** argv) {
    return entry([&] { return std::vector<std::string>(argv + 1, argv + argc); });
}
#endif
