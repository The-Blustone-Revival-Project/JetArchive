/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef JETARCHIVE_ARCHIVE_H
#define JETARCHIVE_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ja_archive ja_archive;

typedef struct ja_entry {
    uint64_t id;
    uint32_t size;
    size_t blocks;
    char filename[256];
} ja_entry;

/* Functions return 0 on success and -1 on error. Paths and names are UTF-8.
 * The error message stays valid until the next call on the current thread.
 * Callers own each handle and must synchronize access to a shared handle. */
const char *ja_last_error(void);
int ja_create(ja_archive **result);
int ja_open(const char *path, ja_archive **result);
void ja_close(ja_archive *archive);
int ja_count(const ja_archive *archive, size_t *count);
int ja_get_entry(const ja_archive *archive, size_t index, ja_entry *result);
int ja_resolve(const ja_archive *archive, const char *selector, size_t *index);
int ja_extract(const ja_archive *archive, size_t index, uint8_t *output, size_t capacity);
int ja_native_id(const char *name, uint64_t *id);
int ja_add(ja_archive *archive, uint64_t id, const uint8_t *bytes, size_t size, const char *filename);
int ja_replace(ja_archive *archive, size_t index, const uint8_t *bytes, size_t size);
int ja_erase(ja_archive *archive, size_t index);
int ja_set_filename(ja_archive *archive, size_t index, const char *filename);
int ja_set_catalog(ja_archive *archive, int enabled);
int ja_has_catalog(const ja_archive *archive, int *enabled);
int ja_verify(const ja_archive *archive);
int ja_save(const ja_archive *archive, const char *path, int overwrite);

#ifdef __cplusplus
}
#endif
#endif
