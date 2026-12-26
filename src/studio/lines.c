#include "lines.h"

#include <stdlib.h>
#include <string.h>

static void append(Lines* lines, const char* text, size_t size)
{
    char** items = realloc(lines->items, sizeof(char*) * (lines->count + 1));

    if(!items)
        return;

    lines->items = items;

    char* line = malloc(size + 1);

    if(!line)
        return;

    memcpy(line, text, size);
    line[size] = '\0';

    lines->items[lines->count++] = line;
}

void lines_load(Lines* lines, tic_fs* fs, const char* file)
{
    s32 size = 0;
    char* text = tic_fs_loadroot(fs, file, &size);

    if(!text)
        return;

    for(const char *ptr = text, *end = text + size; ptr < end;)
    {
        const char* stop = ptr;

        while(stop < end && *stop && *stop != '\n' && *stop != '\r')
            stop++;

        if(stop > ptr)
            append(lines, ptr, stop - ptr);

        ptr = stop + 1;
    }

    free(text);
}

bool lines_save(const Lines* lines, tic_fs* fs, const char* file, bool (*keep)(const char* line))
{
    size_t size = 0;

    for(s32 i = 0; i < lines->count; i++)
        size += strlen(lines->items[i]) + 1;

    char* text = malloc(size + 1);

    if(!text)
        return false;

    char* ptr = text;

    for(s32 i = 0; i < lines->count; i++)
    {
        const char* line = lines->items[i];

        if(keep && !keep(line))
            continue;

        const size_t length = strlen(line);

        memcpy(ptr, line, length);
        ptr += length;
        *ptr++ = '\n';
    }

    const bool saved = tic_fs_saveroot(fs, file, text, (s32)(ptr - text), true);

    free(text);

    return saved;
}

void lines_add(Lines* lines, const char* line, s32 max)
{
    append(lines, line, strlen(line));

    while(lines->count > max)
        lines_remove(lines, 0);
}

void lines_remove(Lines* lines, s32 index)
{
    if(index < 0 || index >= lines->count)
        return;

    free(lines->items[index]);
    lines->count--;

    memmove(lines->items + index, lines->items + index + 1, sizeof(char*) * (lines->count - index));
}

void lines_free(Lines* lines)
{
    for(s32 i = 0; i < lines->count; i++)
        free(lines->items[i]);

    free(lines->items);
    *lines = (Lines){0};
}
