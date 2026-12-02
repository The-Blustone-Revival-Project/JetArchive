// SPDX-License-Identifier: GPL-3.0-only
#include "jetarchive/archive.hpp"

#include <iostream>
#include <string>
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
    "  jetarc list ARCHIVE [--json]\n"
    "  jetarc verify ARCHIVE\n"
    "  jetarc extract ARCHIVE SELECTOR OUTPUT\n"
    "  jetarc extract-all ARCHIVE NEW_DIRECTORY\n"
    "  jetarc create ARCHIVE [--catalog]\n"
    "  jetarc add ARCHIVE ID INPUT [--name NAME]\n"
    "  jetarc replace ARCHIVE SELECTOR INPUT\n"
    "  jetarc delete ARCHIVE SELECTOR\n"
    "  jetarc name ARCHIVE SELECTOR NAME\n"
    "  jetarc catalog ARCHIVE enable|remove\n"
    "  jetarc repack ARCHIVE OUTPUT\n"
    "Selectors: hexadecimal ID, #0-based-index, or name:NAME.\n";

fs::path path(const std::string& value) {
    return fs::path(std::u8string(value.begin(), value.end()));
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
                << ",\"name\":" << quote(entry.name) << '}';
        } else {
            std::cout << '#' << index << '\t' << ja::format_id(entry.id) << '\t'
                << entry.size << '\t' << entry.blocks << '\t' << entry.name << '\n';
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

void extract_all(const ja::Archive& archive, const fs::path& output) {
    archive.verify();
    std::vector<fs::path> written;
    written.reserve(archive.entry_count());
    if (!fs::create_directory(output)) throw ja::Error("extract-all requires a new directory");
    try {
        for (std::size_t index = 0; index < archive.entry_count(); ++index) {
            auto bytes = archive.extract(index);
            auto filename = std::to_string(index) + "_" + ja::format_id(archive.entry(index).id) + extension(bytes);
            auto target = output / filename;
            ja::write_file(target, bytes);
            written.push_back(std::move(target));
        }
    } catch (...) {
        std::error_code ignored;
        for (const auto& target : written) fs::remove(target, ignored);
        fs::remove(output, ignored);
        throw;
    }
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
    } else if (cmd == "extract" && count == 4) {
        const auto archive = ja::Archive::open(file);
        ja::write_file(path(args[3]), archive.extract(archive.resolve(args[2])));
    } else if (cmd == "extract-all" && count == 3) {
        extract_all(ja::Archive::open(file), path(args[2]));
    } else if ((cmd == "add" && (count == 4 || (count == 6 && args[4] == "--name")))
               || ((cmd == "replace" || cmd == "name") && count == 4) || (cmd == "delete" && count == 3)
               || (cmd == "catalog" && count == 3 && (args[2] == "enable" || args[2] == "remove"))) {
        const auto target = fs::canonical(file);
        const WriteLock lock(target);
        auto archive = ja::Archive::open(target);
        archive.verify();
        if (cmd == "add") archive.add(ja::parse_id(args[2]), ja::read_file(path(args[3])),
                                      count == 6 ? args[5] : "");
        else if (cmd == "replace") archive.replace(archive.resolve(args[2]), ja::read_file(path(args[3])));
        else if (cmd == "name") archive.set_name(archive.resolve(args[2]), args[3]);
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
