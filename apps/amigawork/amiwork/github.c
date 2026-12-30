#include "github.h"

#include <stdio.h>
#include <string.h>

static int github_repository(const char *repository, char *clean, size_t size)
{
    size_t length;
    size_t i;
    const char *slash;

    if (!repository || !*repository)
        return 0;
    length = strlen(repository);
    if (length >= 256U || length >= size)
        return 0;
    if (length >= 4U && strcmp(repository + length - 4U, ".git") == 0)
        length -= 4U;
    if (!length)
        return 0;
    memcpy(clean, repository, length);
    clean[length] = '\0';
    slash = strchr(clean, '/');
    if (!slash || slash == clean || !slash[1] || strchr(slash + 1, '/'))
        return 0;
    if ((slash - clean == 1 && clean[0] == '.') ||
        (slash - clean == 2 && clean[0] == '.' && clean[1] == '.') ||
        strcmp(slash + 1, ".") == 0 || strcmp(slash + 1, "..") == 0)
        return 0;
    for (i = 0; clean[i]; ++i) {
        unsigned char ch = (unsigned char)clean[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
              ch == '.' || ch == '/'))
            return 0;
    }
    return 1;
}

static int github_url(const char *repository, const char *suffix, char *url, size_t size)
{
    char clean[256];
    int result;

    if (!url || !size || !github_repository(repository, clean, sizeof(clean)))
        return 0;
    result = snprintf(url, size, "https://api.github.com/repos/%s%s", clean, suffix);
    return result >= 0 && (size_t)result < size;
}

int github_snapshot_url(const char *repository, char *url, size_t size)
{
    return github_url(repository, "/zipball", url, size);
}

int github_repo_info_url(const char *repository, char *url, size_t size)
{
    return github_url(repository, "", url, size);
}
