#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "ami_url.h"

static int valid_host_char(unsigned char c)
{
    return isalnum(c) || c == '-' || c == '.';
}

static int valid_url_text(const char *text, size_t length)
{
    size_t i;
    if (length == 0 || length >= AMI_URL_MAX) return 0;
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c <= 32U || c == 127U || c == '#' || c == '\\') return 0;
    }
    return 1;
}

int au_parse(const char *text, ami_url *out)
{
    ami_url parsed;
    const char *host;
    const char *end;
    const char *port = NULL;
    const char *path;
    size_t host_size;
    size_t path_size;
    unsigned long number;
    size_t i;

    if (!text || !out) return 0;
    if (!valid_url_text(text, strlen(text))) return 0;
    memset(&parsed, 0, sizeof(parsed));
    if (strncmp(text, "https://", 8) == 0) {
        host = text + 8;
        parsed.tls = 1;
        parsed.port = 443;
    } else if (strncmp(text, "http://", 7) == 0) {
        host = text + 7;
        parsed.port = 80;
    } else {
        return 0;
    }
    end = host;
    while (*end && *end != '/' && *end != '?' && *end != ':') ++end;
    host_size = (size_t)(end - host);
    if (!host_size || host_size >= sizeof(parsed.host)) return 0;
    for (i = 0; i < host_size; ++i) {
        unsigned char c = (unsigned char)host[i];
        if (!valid_host_char(c)) return 0;
        parsed.host[i] = (char)tolower(c);
    }
    if (parsed.host[0] == '.' || parsed.host[host_size - 1] == '.' ||
        parsed.host[0] == '-' || parsed.host[host_size - 1] == '-') return 0;
    for (i = 1; i < host_size; ++i) {
        if (parsed.host[i] == '.' && parsed.host[i - 1] == '.') return 0;
    }
    if (*end == ':') {
        port = ++end;
        number = 0;
        if (!isdigit((unsigned char)*end)) return 0;
        while (isdigit((unsigned char)*end)) {
            number = number * 10UL + (unsigned long)(*end - '0');
            if (number > 65535UL) return 0;
            ++end;
        }
        if (!number || (*end && *end != '/' && *end != '?')) return 0;
        parsed.port = (unsigned short)number;
    }
    (void)port;
    path = end;
    if (!*path) {
        strcpy(parsed.path, "/");
    } else if (*path == '?') {
        parsed.path[0] = '/';
        path_size = strlen(path);
        if (path_size + 1U >= sizeof(parsed.path)) return 0;
        memcpy(parsed.path + 1, path, path_size + 1U);
    } else {
        path_size = strlen(path);
        if (path_size >= sizeof(parsed.path)) return 0;
        memcpy(parsed.path, path, path_size + 1U);
    }
    *out = parsed;
    return 1;
}

static int normalize_path(const char *input, const char *query, char *out, size_t capacity)
{
    char work[AMI_URL_MAX];
    char *segments[AMI_URL_MAX / 2];
    size_t count = 0;
    size_t used = 1;
    char *cursor;
    size_t input_size = strlen(input);
    size_t query_size = query ? strlen(query) : 0;
    if (input_size >= sizeof(work) || input[0] != '/') return 0;
    memcpy(work, input, input_size + 1U);
    cursor = work;
    while (*cursor) {
        char *start;
        while (*cursor == '/') ++cursor;
        if (!*cursor) break;
        start = cursor;
        while (*cursor && *cursor != '/') ++cursor;
        if (*cursor) *cursor++ = 0;
        if (strcmp(start, ".") == 0) continue;
        if (strcmp(start, "..") == 0) {
            if (count) --count;
            continue;
        }
        segments[count++] = start;
    }
    if (capacity < 2U || query_size >= capacity) return 0;
    out[0] = '/';
    out[1] = 0;
    {
        size_t i;
        for (i = 0; i < count; ++i) {
            size_t length = strlen(segments[i]);
            if (used + length + 1U + query_size >= capacity) return 0;
            if (i) out[used++] = '/';
            memcpy(out + used, segments[i], length);
            used += length;
        }
    }
    out[used] = 0;
    if (query && *query) {
        if (used + query_size + 1U >= capacity) return 0;
        memcpy(out + used, query, query_size + 1U);
    }
    return 1;
}

int au_redirect(const ami_url *base, const char *location, ami_url *out)
{
    ami_url result;
    char combined[AMI_URL_MAX];
    const char *query;
    const char *path_end;
    size_t path_size;

    if (!base || !location || !out || !valid_url_text(location, strlen(location))) return 0;
    if (!strncmp(location, "http://", 7) || !strncmp(location, "https://", 8)) {
        return au_parse(location, out);
    }
    result = *base;
    query = strchr(location, '?');
    path_end = query ? query : location + strlen(location);
    path_size = (size_t)(path_end - location);
    if (path_size && location[0] == '/') {
        if (path_size >= sizeof(combined)) return 0;
        memcpy(combined, location, path_size);
        combined[path_size] = 0;
    } else if (path_size) {
        const char *base_query = strchr(base->path, '?');
        size_t base_size = base_query ? (size_t)(base_query - base->path) : strlen(base->path);
        const char *slash = base->path + base_size;
        size_t directory;
        while (slash > base->path && slash[-1] != '/') --slash;
        directory = (size_t)(slash - base->path);
        if (directory + path_size >= sizeof(combined)) return 0;
        memcpy(combined, base->path, directory);
        memcpy(combined + directory, location, path_size);
        combined[directory + path_size] = 0;
    } else if (query) {
        const char *base_query = strchr(base->path, '?');
        size_t base_size = base_query ? (size_t)(base_query - base->path) : strlen(base->path);
        if (base_size >= sizeof(combined)) return 0;
        memcpy(combined, base->path, base_size);
        combined[base_size] = 0;
    } else {
        return 0;
    }
    if (!normalize_path(combined, query, result.path, sizeof(result.path))) return 0;
    *out = result;
    return 1;
}
