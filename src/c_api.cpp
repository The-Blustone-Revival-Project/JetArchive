// SPDX-License-Identifier: GPL-3.0-only
#include "jetarchive/archive.h"
#include "jetarchive/archive.hpp"

#include <algorithm>
#include <array>
#include <cstring>

struct ja_archive {
    jetarchive::Archive value;
};

namespace {
thread_local std::array<char, 1024> message;

void set_error(const char* text) noexcept {
    const auto length = std::min(std::strlen(text), message.size() - 1);
    std::memcpy(message.data(), text, length);
    message[length] = '\0';
}

int protect(const auto& action) noexcept {
    message[0] = '\0';
    try {
        action();
        return 0;
    } catch (const std::exception& error) {
        set_error(error.what());
    } catch (...) {
        set_error("unknown C++ error");
    }
    return -1;
}

template<class T> T& required(T* pointer) {
    if (!pointer) throw jetarchive::Error("missing API argument");
    return *pointer;
}

const char* text(const char* value) {
    (void)required(value);
    return value;
}

std::filesystem::path path(const char* value) {
    const std::string_view source(text(value));
    return std::filesystem::path(std::u8string(source.begin(), source.end()));
}
} // namespace

extern "C" {
const char* ja_last_error() { return message.data(); }

int ja_create(ja_archive** result) {
    return protect([&] {
        auto& output = required(result);
        output = new ja_archive;
    });
}

int ja_open(const char* input, ja_archive** result) {
    return protect([&] {
        auto& output = required(result);
        output = new ja_archive{jetarchive::Archive::open(path(input))};
    });
}

void ja_close(ja_archive* archive) { delete archive; }

int ja_count(const ja_archive* archive, std::size_t* count) {
    return protect([&] { required(count) = required(archive).value.entry_count(); });
}

int ja_get_entry(const ja_archive* archive, std::size_t index, ja_entry* result) {
    return protect([&] {
        const auto entry = required(archive).value.entry(index);
        auto& record = required(result);
        record = {entry.id, entry.size, entry.blocks, {}};
        std::copy(entry.filename.begin(), entry.filename.end(), record.filename);
    });
}

int ja_resolve(const ja_archive* archive, const char* selector, std::size_t* index) {
    return protect([&] { required(index) = required(archive).value.resolve(text(selector)); });
}

int ja_extract(const ja_archive* archive, std::size_t index, std::uint8_t* output, std::size_t capacity) {
    return protect([&] {
        if (!output) throw jetarchive::Error("missing output buffer");
        const auto& value = required(archive).value;
        if (value.entry(index).size > capacity) throw jetarchive::Error("output buffer is too small");
        const auto bytes = value.extract(index);
        std::copy(bytes.begin(), bytes.end(), output);
    });
}

int ja_native_id(const char* name, std::uint64_t* id) {
    return protect([&] { required(id) = jetarchive::native_id(text(name)); });
}

int ja_add(ja_archive* archive, std::uint64_t id, const std::uint8_t* bytes, std::size_t size,
           const char* filename) {
    return protect([&] { required(archive).value.add(id, {&required(bytes), size}, filename ? filename : ""); });
}

int ja_replace(ja_archive* archive, std::size_t index, const std::uint8_t* bytes, std::size_t size) {
    return protect([&] { required(archive).value.replace(index, {&required(bytes), size}); });
}

int ja_erase(ja_archive* archive, std::size_t index) {
    return protect([&] { required(archive).value.erase(index); });
}

int ja_set_filename(ja_archive* archive, std::size_t index, const char* filename) {
    return protect([&] { required(archive).value.set_filename(index, text(filename)); });
}

int ja_set_catalog(ja_archive* archive, int enabled) {
    return protect([&] {
        auto& value = required(archive).value;
        if (enabled) value.enable_catalog();
        else value.remove_catalog();
    });
}

int ja_has_catalog(const ja_archive* archive, int* enabled) {
    return protect([&] { required(enabled) = required(archive).value.has_catalog(); });
}

int ja_verify(const ja_archive* archive) {
    return protect([&] { required(archive).value.verify(); });
}

int ja_save(const ja_archive* archive, const char* target, int overwrite) {
    return protect([&] { required(archive).value.save(path(target), overwrite != 0); });
}
}
