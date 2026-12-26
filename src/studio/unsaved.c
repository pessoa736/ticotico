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

#include "unsaved.h"

#include "fs.h"
#include "paths.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// The file is this line, one with the cart's path after it, and the cart.
static const char Mark[] = "ticotico unsaved 1\n";

static bool filePath(const char* folder, u32 number, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s" TIC_LOCAL "unsaved/%08x", folder, number) < size;
}

static bool lockPath(const char* file, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s.lock", file) < size;
}

void unsaved_init(Unsaved* unsaved, const char* folder)
{
    *unsaved = (Unsaved){0};

    if((size_t)snprintf(unsaved->folder, sizeof unsaved->folder, "%s", folder) >= sizeof unsaved->folder)
        return;

    u32 number = (u32)time(NULL);

    while(filePath(folder, number, unsaved->file, sizeof unsaved->file) && fs_exists(unsaved->file))
        number++;
}

bool unsaved_keep(Unsaved* unsaved, const char* cart, bool launched, const u8 hash[16], const tic_cartridge* data)
{
    if(unsaved->kept && memcmp(unsaved->hash, hash, sizeof unsaved->hash) == 0)
        return true;

    char head[TICNAME_MAX + 32], lock[TICNAME_MAX];
    const s32 headSize = snprintf(head, sizeof head, "%s%c %s\n", Mark, launched ? '1' : '0', cart);

    if(headSize >= (s32)sizeof head || strchr(cart, '\n') || !*unsaved->file || !lockPath(unsaved->file, lock, sizeof lock))
        return false;

    u8* bytes = malloc((size_t)headSize + TIC_CART_SAVE_SIZE);

    if(!bytes)
        return false;

    memcpy(bytes, head, (size_t)headSize);

    const s32 size = tic_cart_save(data, bytes + headSize);

    fs_mkdirs(unsaved->file, strlen(unsaved->folder));

    if(!unsaved->lock)
        unsaved->lock = fs_lock(lock);

    const bool written = size > 0 && fs_replace(unsaved->file, bytes, headSize + size);

    free(bytes);

    if(written)
    {
        memcpy(unsaved->hash, hash, sizeof unsaved->hash);
        unsaved->kept = true;
    }

    return written;
}

void unsaved_drop(Unsaved* unsaved)
{
    char lock[TICNAME_MAX];

    if(unsaved->kept)
        fs_remove(unsaved->file);

    if(unsaved->lock && lockPath(unsaved->file, lock, sizeof lock))
        fs_unlock(unsaved->lock, lock);

    unsaved->kept = false;
    unsaved->lock = 0;
}

typedef struct
{
    const Unsaved* unsaved;
    u32 number;
    char file[TICNAME_MAX];
} Search;

// Whether the studio that writes the file is still open.
static bool isOpen(const char* file)
{
    char path[TICNAME_MAX];

    if(!lockPath(file, path, sizeof path) || !fs_exists(path))
        return false;

    const intptr_t lock = fs_lock(path);

    if(lock)
        fs_unlock(lock, path);

    return !lock;
}

static bool onFile(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    Search* search = data;
    char file[TICNAME_MAX];
    char* end = NULL;
    const u32 number = (u32)strtoul(name, &end, 16);

    if(dir || *end || number <= search->number)
        return true;

    if(!filePath(search->unsaved->folder, number, file, sizeof file) || strcmp(file, search->unsaved->file) == 0 || isOpen(file))
        return true;

    search->number = number;
    snprintf(search->file, sizeof search->file, "%s", file);
    return true;
}

// Takes the lines off the bytes that were read.
static bool readHead(UnsavedCart* cart, s32 size)
{
    const s32 mark = (s32)strlen(Mark);

    if(size < mark + 3 || memcmp(cart->data, Mark, (size_t)mark) != 0)
        return false;

    const char* path = (const char*)cart->data + mark + 2;
    const char* end = memchr(path, '\n', (size_t)(size - mark - 2));

    if(!end || end - path >= (s32)sizeof cart->cart)
        return false;

    cart->launched = path[-2] == '1';
    snprintf(cart->cart, sizeof cart->cart, "%.*s", (s32)(end - path), path);

    const s32 head = (s32)((const u8*)end + 1 - cart->data);

    cart->size = size - head;
    memmove(cart->data, cart->data + head, (size_t)cart->size);
    return cart->size > 0;
}

bool unsaved_find(const Unsaved* unsaved, UnsavedCart* cart)
{
    char path[TICNAME_MAX];

    if((size_t)snprintf(path, sizeof path, "%s" TIC_LOCAL "unsaved/", unsaved->folder) >= sizeof path)
        return false;

    Search search = {.unsaved = unsaved};

    fs_enum(path, onFile, &search);

    if(!search.number)
        return false;

    *cart = (UnsavedCart){0};
    snprintf(cart->file, sizeof cart->file, "%s", search.file);

    s32 size = 0;
    cart->data = fs_read(cart->file, &size);

    if(cart->data && readHead(cart, size))
        return true;

    // not one of these files, so it would come up at every start
    fs_remove(cart->file);
    free(cart->data);
    cart->data = NULL;
    return false;
}

void unsaved_remove(const UnsavedCart* cart)
{
    fs_remove(cart->file);
}
