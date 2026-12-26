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

#include "ext/md5.h"
#include "fs.h"
#include "paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__TIC_LINUX__) || defined(__TIC_MACOSX__)
#include <limits.h>
#endif

// Room for the folder of the copies and for a file in it.
enum
{
    PATH_SIZE = TICNAME_MAX * 2,
};

typedef struct
{
    BackupCopy items[BACKUP_COPIES + 1];
    s32 count;
} Copies;

// Keeps the newest ones, in order. The files past them are for dropOld().
static bool onCopy(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    Copies* copies = data;
    char* end = NULL;
    BackupCopy copy = {.number = (s32)strtol(name, &end, 10)};

    if(dir || copy.number <= 0 || *end != '.' || strlen(end) >= sizeof copy.ext)
        return true;

    strcpy(copy.ext, end);

    s32 at = copies->count;

    while(at > 0 && copies->items[at - 1].number < copy.number)
        at--;

    if(at == COUNT_OF(copies->items))
        return true;

    if(copies->count < COUNT_OF(copies->items))
        copies->count++;

    memmove(copies->items + at + 1, copies->items + at, sizeof copy * (size_t)(copies->count - at - 1));
    copies->items[at] = copy;
    return true;
}

// The folder of a cart's copies, with a slash at its end. False when it is too
// long to be one.
static bool copiesPath(const char* folder, const char* cart, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s" TIC_LOCAL "backup/%s/", folder, cart) < size;
}

static bool copyPath(const char* copies, const BackupCopy* copy, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s%06d%s", copies, copy->number, copy->ext) < size;
}

static Copies listCopies(const char* path)
{
    Copies copies = {0};
    fs_enum(path, onCopy, &copies);
    return copies;
}

static const char* fileName(const char* path)
{
    const char* ptr = path + strlen(path);

    while(ptr > path && ptr[-1] != '/' && ptr[-1] != '\\')
        ptr--;

    return ptr;
}

static const char* fileExt(const char* path)
{
    const char* dot = strrchr(fileName(path), '.');

    return dot && strlen(dot) < sizeof((BackupCopy*)0)->ext ? dot : CART_EXT;
}

bool backup_name(const char* folder, const char* file, char* out, size_t size)
{
    const size_t length = strlen(folder);

    if(strncmp(file, folder, length) == 0 && file[length])
    {
        if((size_t)snprintf(out, size, "%s", file + length) >= size)
            return false;

        for(char* ptr = out; *ptr; ptr++)
            if(*ptr == '\\')
                *ptr = '/';

        return true;
    }

    const char* whole = file;

#if defined(__TIC_LINUX__) || defined(__TIC_MACOSX__)
    // a launch may have named it from the folder the program started in
    char full[PATH_MAX];

    if(realpath(file, full))
        whole = full;
#endif

    u8 hash[16];
    MD5_CTX md5;

    MD5_Init(&md5);
    MD5_Update(&md5, whole, (unsigned long)strlen(whole));
    MD5_Final(hash, &md5);

    return (size_t)snprintf(out, size, "outside/%02x%02x%02x%02x-%s", hash[0], hash[1], hash[2], hash[3], fileName(file)) < size;
}

bool backup_add(const char* folder, const char* cart, const char* ext, const void* data, s32 size)
{
    char path[PATH_SIZE], file[PATH_SIZE];

    if(!copiesPath(folder, cart, path, sizeof path))
        return false;

    fs_mkdirs(path, strlen(folder));

    const Copies copies = listCopies(path);
    BackupCopy copy = {.number = copies.count ? copies.items[0].number + 1 : 1};

    snprintf(copy.ext, sizeof copy.ext, "%s", ext);

    if(!copyPath(path, &copy, file, sizeof file) || !fs_replace(file, data, size))
        return false;

    for(s32 i = BACKUP_COPIES - 1; i < copies.count; i++)
        if(copyPath(path, &copies.items[i], file, sizeof file))
            fs_remove(file);

    return true;
}

bool backup_keep(const char* folder, const char* cart, const char* file, const void* data, s32 size)
{
    if(!fs_exists(file))
        return true;

    s32 oldSize = 0;
    void* old = fs_read(file, &oldSize);

    if(!old)
        return false;

    const bool same = oldSize == size && memcmp(old, data, (size_t)size) == 0;
    const bool kept = same || backup_add(folder, cart, fileExt(file), old, oldSize);

    free(old);
    return kept;
}

s32 backup_list(const char* folder, const char* cart, BackupCopy out[BACKUP_COPIES])
{
    char path[PATH_SIZE], file[PATH_SIZE];

    if(!copiesPath(folder, cart, path, sizeof path))
        return 0;

    const Copies copies = listCopies(path);
    const s32 count = copies.count < BACKUP_COPIES ? copies.count : BACKUP_COPIES;

    for(s32 i = 0; i < count; i++)
    {
        out[i] = copies.items[i];
        out[i].date = copyPath(path, &out[i], file, sizeof file) ? fs_date(file) : 0;
    }

    return count;
}

void* backup_read(const char* folder, const char* cart, const BackupCopy* copy, s32* size)
{
    char path[PATH_SIZE], file[PATH_SIZE];

    return copiesPath(folder, cart, path, sizeof path) && copyPath(path, copy, file, sizeof file) && fs_exists(file)
               ? fs_read(file, size)
               : NULL;
}

bool backup_restore(const char* folder, const char* cart)
{
    char file[PATH_SIZE], path[PATH_SIZE], copy[PATH_SIZE];
    BackupCopy copies[BACKUP_COPIES] = {0};

    if(!backup_list(folder, cart, copies) || (size_t)snprintf(file, sizeof file, "%s%s", folder, cart) >= sizeof file)
        return false;

    s32 size = 0;
    void* data = backup_read(folder, cart, copies, &size);
    const bool restored = data && size > 0 && fs_replace(file, data, size);

    free(data);

    return restored && copiesPath(folder, cart, path, sizeof path) && copyPath(path, copies, copy, sizeof copy) && fs_remove(copy);
}
