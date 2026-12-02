/* SPDX-License-Identifier: GPL-3.0-only */
#include "jetarchive/archive.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    ja_archive *archive = NULL;
    const uint8_t source[] = {'I', '2', 'x'};
    uint8_t result[sizeof(source)];
    size_t count, index;
    ja_entry entry;
    int enabled;
    int failed = !ja_create(NULL)
        || !strlen(ja_last_error())
        || ja_create(&archive)
        || ja_add(archive, 0xa1, source, sizeof(source), "image")
        || ja_has_catalog(archive, &enabled) || !enabled
        || ja_count(archive, &count) || count != 1
        || ja_resolve(archive, "name:image", &index) || index != 0
        || ja_get_entry(archive, index, &entry) || entry.id != 0xa1
        || strcmp(entry.name, "image") || entry.size != sizeof(source)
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
