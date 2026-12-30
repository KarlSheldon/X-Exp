#ifndef AMIWORK_GITHUB_H
#define AMIWORK_GITHUB_H

#include <stddef.h>

int github_snapshot_url(const char *repository, char *url, size_t size);
int github_repo_info_url(const char *repository, char *url, size_t size);

#endif
