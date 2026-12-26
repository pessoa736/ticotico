// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#include "backup.h"
#include "fs.h"
#include "paths.h"
#include "tools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct
{
    s32 count;
    s32 first;
    s32 last;
} Copies;

static bool onCopy(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    Copies* copies = data;
    char* end = NULL;
    const s32 number = (s32)strtol(name, &end, 10);

    if(dir || number <= 0 || strcmp(end, CART_EXT) != 0)
        return true;

    copies->first = copies->count == 0 || number < copies->first ? number : copies->first;
    copies->last = number > copies->last ? number : copies->last;
    copies->count++;
    return true;
}

// The folder of a cart's copies, with a slash at its end. False when it is too
// long to be one.
static bool copiesPath(const char* folder, const char* cart, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s" TIC_LOCAL "backup/%s/", folder, cart) < size;
}

static bool copyPath(const char* copies, s32 number, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s%06d" CART_EXT, copies, number) < size;
}

static Copies listCopies(const char* path)
{
    Copies copies = {0};
    fs_enum(path, onCopy, &copies);
    return copies;
}

bool backup_keep(const char* folder, const char* cart)
{
    char file[TICNAME_MAX], path[TICNAME_MAX], copy[TICNAME_MAX];

    if((size_t)snprintf(file, sizeof file, "%s%s", folder, cart) >= sizeof file)
        return false;

    if(!fs_exists(file))
        return true;

    if(!copiesPath(folder, cart, path, sizeof path))
        return false;

    fs_mkdirs(path, strlen(folder));

    Copies copies = listCopies(path);
    s32 size = 0;
    void* data = fs_read(file, &size);
    const bool kept = data && copyPath(path, copies.last + 1, copy, sizeof copy) && fs_write(copy, data, size);

    free(data);

    for(s32 number = copies.first; kept && copies.count >= BACKUP_COPIES && number <= copies.last; number++)
        if(copyPath(path, number, copy, sizeof copy) && fs_remove(copy))
            copies.count--;

    return kept;
}

s32 backup_count(const char* folder, const char* cart)
{
    char path[TICNAME_MAX];

    return copiesPath(folder, cart, path, sizeof path) ? listCopies(path).count : 0;
}

bool backup_restore(const char* folder, const char* cart)
{
    char file[TICNAME_MAX], path[TICNAME_MAX], copy[TICNAME_MAX];

    if((size_t)snprintf(file, sizeof file, "%s%s", folder, cart) >= sizeof file || !copiesPath(folder, cart, path, sizeof path))
        return false;

    const Copies copies = listCopies(path);

    if(!copies.count || !copyPath(path, copies.last, copy, sizeof copy))
        return false;

    s32 size = 0;
    void* data = fs_read(copy, &size);
    const bool restored = data && size > 0 && fs_replace(file, data, size);

    free(data);

    return restored && fs_remove(copy);
}
