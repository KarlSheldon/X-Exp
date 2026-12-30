#ifndef AMIWORK_EDITOR_H
#define AMIWORK_EDITOR_H

#include <stddef.h>

#define EDITOR_LIMIT (1024U * 1024U)

typedef struct {
    char *data;
    size_t length;
    size_t capacity;
    size_t cursor;
    size_t scroll;
    int modified;
} Editor;

void ed_init(Editor *editor);
void ed_free(Editor *editor);
int ed_set_text(Editor *editor, const char *text, size_t length);
int ed_insert(Editor *editor, unsigned char ch);
int ed_delete(Editor *editor, size_t position, size_t count);
size_t ed_offset(const Editor *editor, size_t line, size_t column);
void ed_position(const Editor *editor, size_t offset, size_t *line, size_t *column);
int ed_load(Editor *editor, const char *path, char *error, size_t error_size);
int ed_save(Editor *editor, const char *path, char *error, size_t error_size);

#endif
