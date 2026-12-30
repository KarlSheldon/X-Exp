#ifndef AMIWORK_ARCHIVE_H
#define AMIWORK_ARCHIVE_H

#include <stddef.h>

#define ARCHIVE_MAX_ENTRIES 10000UL
#define ARCHIVE_MAX_EXPANDED (512ULL * 1024ULL * 1024ULL)

typedef struct {
    unsigned long files;
    char root[256];
} ArchiveResult;

int archive_safe_name(const char *name);
int archive_extract(const char *zip_path, const char *destination,
                    ArchiveResult *result, char *error, size_t error_size);

#endif
