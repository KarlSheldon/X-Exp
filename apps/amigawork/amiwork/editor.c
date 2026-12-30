#include "editor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __amigaos__
#include <proto/dos.h>
#endif

static int editor_reserve(Editor *editor, size_t needed)
{
    size_t capacity;
    char *data;

    if (needed > EDITOR_LIMIT + 1U)
        return 0;
    if (needed <= editor->capacity)
        return 1;
    capacity = editor->capacity ? editor->capacity : 256U;
    while (capacity < needed) {
        if (capacity >= EDITOR_LIMIT + 1U)
            return 0;
        if (capacity > (EDITOR_LIMIT + 1U) / 2U)
            capacity = EDITOR_LIMIT + 1U;
        else
            capacity *= 2U;
    }
    data = (char *)realloc(editor->data, capacity);
    if (!data)
        return 0;
    editor->data = data;
    editor->capacity = capacity;
    return 1;
}

void ed_init(Editor *editor)
{
    memset(editor, 0, sizeof(*editor));
}

void ed_free(Editor *editor)
{
    free(editor->data);
    ed_init(editor);
}

int ed_set_text(Editor *editor, const char *text, size_t length)
{
    if (length > EDITOR_LIMIT || !editor_reserve(editor, length + 1U))
        return 0;
    if (length)
        memcpy(editor->data, text, length);
    editor->data[length] = '\0';
    editor->length = length;
    if (editor->cursor > length)
        editor->cursor = length;
    editor->modified = 1;
    return 1;
}

int ed_insert(Editor *editor, unsigned char ch)
{
    if (editor->length >= EDITOR_LIMIT)
        return 0;
    if (editor->cursor > editor->length)
        editor->cursor = editor->length;
    if (!editor_reserve(editor, editor->length + 2U))
        return 0;
    memmove(editor->data + editor->cursor + 1U,
            editor->data + editor->cursor,
            editor->length - editor->cursor + 1U);
    editor->data[editor->cursor++] = (char)ch;
    editor->length++;
    editor->modified = 1;
    return 1;
}

int ed_delete(Editor *editor, size_t position, size_t count)
{
    if (position > editor->length || count > editor->length - position)
        return 0;
    if (!count)
        return 1;
    memmove(editor->data + position, editor->data + position + count,
            editor->length - position - count + 1U);
    editor->length -= count;
    if (editor->cursor > position + count)
        editor->cursor -= count;
    else if (editor->cursor > position)
        editor->cursor = position;
    editor->modified = 1;
    return 1;
}

size_t ed_offset(const Editor *editor, size_t line, size_t column)
{
    size_t offset = 0;

    while (line && offset < editor->length) {
        if (editor->data[offset++] == '\n')
            line--;
    }
    if (line)
        return editor->length;
    while (column && offset < editor->length && editor->data[offset] != '\n') {
        offset++;
        column--;
    }
    return offset;
}

void ed_position(const Editor *editor, size_t offset, size_t *line, size_t *column)
{
    size_t i;
    size_t start = 0;

    if (offset > editor->length)
        offset = editor->length;
    *line = 0;
    for (i = 0; i < offset; ++i) {
        if (editor->data[i] == '\n') {
            (*line)++;
            start = i + 1U;
        }
    }
    *column = offset - start;
}

static int editor_error(char *error, size_t size, const char *message, const char *path)
{
    if (error && size)
        snprintf(error, size, "%s: %s", message, path);
    return 0;
}

int ed_load(Editor *editor, const char *path, char *error, size_t error_size)
{
    unsigned char buffer[16384];
    long count;
    Editor loaded;
    int previous_cr = 0;
    int ok = 0;

#ifdef __amigaos__
    BPTR file = Open((CONST_STRPTR)path, MODE_OLDFILE);
    if (!file)
        return editor_error(error, error_size, "Cannot open", path);
#else
    FILE *file = fopen(path, "rb");
    if (!file)
        return editor_error(error, error_size, "Cannot open", path);
#endif
    ed_init(&loaded);
#ifdef __amigaos__
    while ((count = Read(file, buffer, sizeof(buffer))) > 0) {
#else
    while ((count = (long)fread(buffer, 1, sizeof(buffer), file)) > 0) {
#endif
        long i;
        for (i = 0; i < count; ++i) {
            unsigned char ch = buffer[i];
            if (previous_cr && ch == '\n') {
                previous_cr = 0;
                continue;
            }
            previous_cr = 0;
            if (!ch || !ed_insert(&loaded, ch == '\r' ? '\n' : ch)) {
                editor_error(error, error_size, "Invalid or oversized document in", path);
                goto done;
            }
            previous_cr = (ch == '\r');
        }
    }
#ifdef __amigaos__
    if (count < 0) {
#else
    if (ferror(file)) {
#endif
        editor_error(error, error_size, "Cannot read", path);
        goto done;
    }
    loaded.modified = 0;
    ed_free(editor);
    *editor = loaded;
    ok = 1;

done:
#ifdef __amigaos__
    Close(file);
#else
    fclose(file);
#endif
    if (!ok)
        ed_free(&loaded);
    return ok;
}

int ed_save(Editor *editor, const char *path, char *error, size_t error_size)
{
    size_t offset = 0;

#ifdef __amigaos__
    BPTR file = Open((CONST_STRPTR)path, MODE_NEWFILE);
    if (!file)
        return editor_error(error, error_size, "Cannot create", path);
    while (offset < editor->length) {
        size_t remaining = editor->length - offset;
        LONG chunk = remaining > 32768U ? 32768L : (LONG)remaining;
        LONG written = Write(file, (CONST APTR)(editor->data + offset), chunk);
        if (written != chunk) {
            Close(file);
            return editor_error(error, error_size, "Cannot write", path);
        }
        offset += (size_t)written;
    }
    (void)Close(file);
#else
    FILE *file = fopen(path, "wb");
    if (!file)
        return editor_error(error, error_size, "Cannot create", path);
    while (offset < editor->length) {
        size_t remaining = editor->length - offset;
        size_t chunk = remaining > 32768U ? 32768U : remaining;
        size_t written = fwrite(editor->data + offset, 1, chunk, file);
        if (written != chunk) {
            fclose(file);
            return editor_error(error, error_size, "Cannot write", path);
        }
        offset += written;
    }
    if (fclose(file) != 0)
        return editor_error(error, error_size, "Cannot write", path);
#endif
    editor->modified = 0;
    if (error && error_size)
        error[0] = '\0';
    return 1;
}
