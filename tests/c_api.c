/* SPDX-License-Identifier: GPL-3.0-only */
#include "jetarchive/archive.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    ja_archive *archive = NULL;
    const uint8_t source[] = {'I', '2', 'x'};
    uint8_t result[sizeof(source)];
    size_t count, index;
    uint64_t id;
    ja_entry entry;
    int enabled;
    int failed = !ja_create(NULL)
        || !strlen(ja_last_error())
        || ja_create(&archive)
        || ja_native_id("ANVILHEATED", &id) || id != UINT64_C(0x00ed08926c1781a5)
        || ja_add(archive, id, source, sizeof(source), "image.i2")
        || ja_has_catalog(archive, &enabled) || !enabled
        || ja_count(archive, &count) || count != 1
        || ja_resolve(archive, "filename:image.i2", &index) || index != 0
        || ja_resolve(archive, "native:Anvilheated", &index) || index != 0
        || ja_get_entry(archive, index, &entry) || entry.id != id
        || strcmp(entry.filename, "image.i2") || entry.size != sizeof(source)
        || !ja_extract(archive, index, result, sizeof(result) - 1)
        || !strlen(ja_last_error())
        || ja_extract(archive, index, result, sizeof(result))
        || memcmp(result, source, sizeof(result))
        || ja_erase(archive, index)
        || ja_verify(archive);
    if (failed) fprintf(stderr, "C API test failed: %s\n", ja_last_error());
    ja_close(archive);
    return failed ? 1 : 0;
}
