// Lines of text the studio remembers between runs, in a small file of its own
// folder: the console's commands and the carts opened last. The newest is the
// last one.
#pragma once

#include "fs.h"

typedef struct
{
    char** items;
    s32 count;
} Lines;

void lines_load(Lines* lines, tic_fs* fs, const char* file);

// Writes the lines `keep` agrees with, or all of them when it is NULL.
bool lines_save(const Lines* lines, tic_fs* fs, const char* file, bool (*keep)(const char* line));

// Puts a line at the end; past `max` the oldest ones go.
void lines_add(Lines* lines, const char* line, s32 max);
void lines_remove(Lines* lines, s32 index);
void lines_free(Lines* lines);
