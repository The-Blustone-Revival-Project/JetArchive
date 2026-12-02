// SPDX-License-Identifier: GPL-3.0-only
#include "jetarchive/archive.hpp"

#include <algorithm>
#include <iostream>
#include <random>

namespace {
namespace ja = jetarchive;
namespace fs = std::filesystem;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void rejects(const auto& action, const char* message) {
    try {
        action();
    } catch (const std::exception&) {
        return;
    }
    throw std::runtime_error(message);
}

void block(ja::Bytes& result, std::uint32_t declared, std::uint32_t unpacked,
           std::uint64_t id, std::uint32_t flags, const ja::Bytes& stored) {
    for (auto value : {declared, unpacked, static_cast<std::uint32_t>(stored.size()),
                       static_cast<std::uint32_t>(id), static_cast<std::uint32_t>(id >> 32), flags}) {
        for (int n = 0; n < 4; ++n) {
            result.push_back(static_cast<std::uint8_t>(value & 255));
            value >>= 8;
        }
    }
    result.insert(result.end(), stored.begin(), stored.end());
}

void run(const fs::path& directory) {
    const ja::Bytes abc{'a', 'b', 'c'};
    const auto anvil = ja::native_id("anvilheated");
    check(anvil == 0x00ed08926c1781a5 && ja::native_name(anvil) == "ANVILHEATED", "full native ID");
    check(ja::native_id("A[B") == ja::native_id("A.B"), "native period alias");
    ja::Bytes wide_fixture;
    block(wide_fixture, 3, 3, anvil, 0, abc);
    block(wide_fixture, 3, 3, static_cast<std::uint32_t>(anvil), 0, abc);
    const auto wide = ja::Archive::parse(wide_fixture);
    check(wide.resolve("native:ANVILHEATED") == 0 && wide.resolve(ja::native_name(
        static_cast<std::uint32_t>(anvil))) == 1, "equal low words stayed distinct");
    ja::Bytes legacy;
    block(legacy, 3, 3, anvil, 0, abc);
    const std::string catalog = "JetArchive-Catalog/1\n6c1781a5\t3\t"
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\tentry.txt\n";
    ja::Bytes wrapper{'R', 'W', static_cast<std::uint8_t>(catalog.size()), 0, 0, 0};
    wrapper.insert(wrapper.end(), catalog.begin(), catalog.end());
    block(legacy, static_cast<std::uint32_t>(wrapper.size()), static_cast<std::uint32_t>(wrapper.size()),
          ja::catalog_id, 0x57520000, wrapper);
    const auto legacy_path = directory / "legacy.jet";
    auto legacy_archive = ja::Archive::parse(legacy);
    check(legacy_archive.resolve("filename:entry.txt") == 0 && legacy_archive.entry(0).id == anvil,
          "legacy catalog resolves with full header ID");
    legacy_archive.save(legacy_path);
    const auto upgraded = ja::read_file(legacy_path);
    check(std::string(upgraded.begin(), upgraded.end()).find("JetArchive-Catalog/2\n00ed08926c1781a5")
          != std::string::npos, "legacy catalog upgraded to full ID");
    ja::Bytes fixture;
    block(fixture, 3, 1, 7, 0x22220000, {'a'});
    block(fixture, 3, 2, 7, 0x22220001, {'b', 'c'});
    block(fixture, 3, 3, 7, 0, abc);
    const auto archive = ja::Archive::parse(fixture);
    check(archive.entries().size() == 2 && archive.entries()[0].blocks == 2,
          "multipart assembly");
    check(archive.extract(0) == abc && archive.extract(1) == abc, "extract");
    check(archive.resolve("#1") == 1, "index selector");
    rejects([&] { (void)archive.resolve("07"); }, "ambiguous ID accepted");
    rejects([&] { (void)archive.resolve("#2"); }, "out-of-range index accepted");
    rejects([&] { (void)archive.resolve("bad:name"); }, "invalid native name accepted");
    const auto output = directory / "output.jt2";
    archive.save(output);
    check(ja::read_file(output) == fixture, "byte-exact no-op round trip");
    rejects([&] { archive.save(output); }, "overwrite without permission");
    check(ja::read_file(output) == fixture, "refusal modified destination");
#ifndef _WIN32
    fs::permissions(output, fs::perms::owner_read | fs::perms::owner_write);
#endif

    auto edited = archive;
    edited.add(anvil, abc, "three bytes.txt");
    rejects([&] { edited.add(anvil, abc); }, "duplicate ID accepted");
    rejects([&] { edited.add(9, abc, "three bytes.txt"); }, "duplicate filename accepted");
    rejects([&] { edited.add(9, abc, "../outside"); }, "unsafe filename accepted");
    rejects([&] { edited.add(9, abc, "NUL.png"); }, "reserved filename accepted");
    rejects([&] { edited.add(ja::catalog_id, abc); }, "catalog ID accepted");
    rejects([&] { edited.add(9, abc, "bad\nname"); }, "bad name accepted");
    rejects([&] { edited.add(9, abc, "\xc0\xaf"); }, "invalid UTF-8 accepted");
    edited.save(output, true);
#ifndef _WIN32
    check(fs::status(output).permissions() == (fs::perms::owner_read | fs::perms::owner_write),
          "replacement changed original file permissions");
#endif
    auto stored = ja::read_file(output);
    check(std::ranges::equal(fixture, std::span(stored).first(fixture.size())),
          "adding preserved original blocks");
    auto reopened = ja::Archive::open(output);
    check(reopened.has_catalog() && reopened.resolve("filename:three bytes.txt") == 2
          && reopened.resolve("ANVILHEATED") == 2, "catalog filename and native selector");
    reopened.verify();
    const std::string content(stored.begin(), stored.end());
    check(content.find("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != std::string::npos,
          "SHA-256 known answer");
    auto misplaced = stored;
    block(misplaced, 3, 3, 9, 0, abc);
    rejects([&] { (void)ja::Archive::parse(misplaced); }, "catalog accepted before final resource");
    stored[24] ^= 1;
    rejects([&] { ja::Archive::parse(stored).verify(); }, "tampered entry passed integrity");
    rejects([&] { (void)ja::Archive::parse(stored).extract(0); }, "tampered entry was extracted");

    reopened.replace(0, ja::Bytes{'x', 'y'});
    reopened.erase(1);
    reopened.set_filename(0, "replacement.bin");
    reopened.save(output, true);
    reopened = ja::Archive::open(output);
    check(reopened.extract(0) == ja::Bytes{'x', 'y'} && reopened.entries().size() == 2, "replace/delete");
    check(reopened.resolve("filename:replacement.bin") == 0, "existing entry naming");
    check(reopened.resolve("ANVILHEATED") == 1, "native selector survives index changes");
    reopened.verify();
    reopened.remove_catalog();
    reopened.save(output, true);
    check(!ja::Archive::open(output).has_catalog(), "catalog removal");

    auto broken = fixture;
    broken[45] = 3;
    rejects([&] { (void)ja::Archive::parse(broken); }, "invalid fragment sequence accepted");
    rejects([&] { (void)ja::Archive::parse(std::span(fixture).first(23)); }, "short header accepted");
    rejects([&] { (void)ja::Archive::parse(std::span(fixture).first(fixture.size() - 1)); }, "short block accepted");
    ja::Bytes zipped;
    block(zipped, 32, 32, 40, 0, {0x78,0x9c,0x73,0x74,0xc4,0x0f,0x00,0x86,0x30,0x08,0x21});
    check(ja::Archive::parse(zipped).extract(0) == ja::Bytes(32, 'A'), "zlib payload");
    zipped.back() ^= 1;
    rejects([&] { ja::Archive::parse(zipped).verify(); }, "bad zlib checksum accepted");
    ja::Bytes trailing;
    block(trailing, 32, 32, 40, 0, {0x78,0x9c,0x73,0x74,0xc4,0x0f,0x00,0x86,0x30,0x08,0x21,0});
    rejects([&] { ja::Archive::parse(trailing).verify(); }, "zlib trailing payload accepted");
}
} // namespace

int main() {
    const auto folder = fs::temp_directory_path() / ("jetarchive-test-" + std::to_string(std::random_device{}()));
    if (!fs::create_directory(folder)) return 1;
    int status = 0;
    try {
        run(folder);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        status = 1;
    }
    fs::remove_all(folder);
    return status;
}
