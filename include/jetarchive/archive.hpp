// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace jetarchive {

using Bytes = std::vector<std::uint8_t>;
inline constexpr std::uint64_t catalog_id = 0xffffffff;
inline constexpr std::uint64_t max_resource_bytes = 256ull * 1024 * 1024;

class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

struct Entry {
    std::uint64_t id;
    std::uint32_t size;
    std::size_t blocks;
    std::string filename;
};

class Archive {
public:
    static Archive open(const std::filesystem::path& path);
    static Archive parse(std::span<const std::uint8_t> bytes);

    [[nodiscard]] std::vector<Entry> entries() const;
    [[nodiscard]] std::size_t entry_count() const noexcept { return resources_.size(); }
    [[nodiscard]] Entry entry(std::size_t index) const;
    [[nodiscard]] std::size_t resolve(std::string_view selector) const;
    [[nodiscard]] Bytes extract(std::size_t index) const;
    [[nodiscard]] bool has_catalog() const noexcept { return catalog_; }
    void verify() const;

    void add(std::uint64_t id, std::span<const std::uint8_t> data, std::string filename = {});
    void replace(std::size_t index, std::span<const std::uint8_t> data);
    void set_filename(std::size_t index, std::string filename);
    void erase(std::size_t index);
    void enable_catalog() noexcept { catalog_ = true; }
    void remove_catalog() noexcept;
    void save(const std::filesystem::path& path, bool overwrite = false) const;

private:
    struct Block { Bytes encoded; };
    struct Resource {
        std::uint64_t id{};
        std::uint32_t size{};
        std::vector<Block> blocks;
        std::string filename, digest;
    };
    static Resource encode(std::uint64_t id, std::span<const std::uint8_t> data, std::uint32_t flags);
    static Bytes decode(const Resource& entry);
    Bytes catalog_payload() const;
    void read_catalog();
    std::vector<Resource> resources_;
    bool catalog_{};
};

std::string format_id(std::uint64_t id);
std::uint64_t native_id(std::string_view name);
std::string native_name(std::uint64_t id);
bool valid_filename(std::string_view filename);
Bytes read_file(const std::filesystem::path& path, std::uint64_t limit = max_resource_bytes);
void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> data,
                bool overwrite = false);

} // namespace jetarchive
