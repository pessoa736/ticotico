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

#include "cartdir.h"

#include "fs.h"
#include "tools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char Assets[] = "assets";
static const char Module[] = "assets/module.wasm";

static bool filePath(char* out, const char* folder, const char* name)
{
    return snprintf(out, TICNAME_MAX, "%s/%s", folder, name) < TICNAME_MAX;
}

static bool sameName(const char* a, const char* b)
{
#define LOWER(c) ((c) >= 'A' && (c) <= 'Z' ? (c) - 'A' + 'a' : (c))
    while(*a && LOWER(*a) == LOWER(*b))
    {
        a++;
        b++;
    }

    return LOWER(*a) == LOWER(*b);
#undef LOWER
}

// Whether one of the files is this one, or takes its place where the letters'
// case makes no difference.
static bool has(const CartDir* dir, const char* name)
{
    for(s32 i = 0; i < dir->count; i++)
        if(sameName(dir->names[i], name))
            return true;

    return false;
}

typedef struct
{
    CartDir* dir;
    const char* under; // "assets", or NULL in the folder itself
    bool full;
} Listing;

static bool onFile(const char* name, const char* title, const char* hash, s32 id, void* data, bool isDir)
{
    (void)title;
    (void)hash;
    (void)id;

    Listing* list = data;
    char path[TIC_TREE_PATH];

    if(isDir || (size_t)snprintf(path, sizeof path, "%s%s%s", list->under ? list->under : "", list->under ? "/" : "", name) >= sizeof path)
        return true;

    if(!tic_cart_tree_owns(path) && strcmp(path, Module) != 0)
        return true;

    if(list->dir->count == CARTDIR_FILES)
    {
        list->full = true;
        return false;
    }

    strcpy(list->dir->names[list->dir->count++], path);
    return true;
}

// False when there are more files than a cart has.
static bool listFiles(CartDir* dir, const char* path)
{
    Listing list = {.dir = dir};
    char folder[TICNAME_MAX];

    dir->count = 0;

    if(!fs_isdir(path))
        return true;

    // fs_enum() puts the names right after the path, so it ends with a slash
    if(filePath(folder, path, ""))
        fs_enum(folder, onFile, &list);

    if(!list.full && filePath(folder, path, Assets) && fs_isdir(folder))
    {
        list.under = Assets;
        filePath(folder, path, "assets/");
        fs_enum(folder, onFile, &list);
    }

    return !list.full;
}

void cartdir_look(CartDir* dir, const char* path)
{
    listFiles(dir, path);
}

static bool isMain(const char* name)
{
    return strncmp(name, "main.", 5) == 0 && !tic_script_data_file(name, (s32)strlen(name));
}

static bool hasMain(const CartDir* dir)
{
    for(s32 i = 0; i < dir->count; i++)
        if(isMain(dir->names[i]))
            return true;

    return false;
}

bool cartdir_is(const char* path)
{
    CartDir* dir = malloc(sizeof *dir);
    bool found = false;

    if(dir)
    {
        listFiles(dir, path);
        found = hasMain(dir);
        free(dir);
    }

    return found;
}

u64 cartdir_stamp(const char* path)
{
    CartDir* dir = malloc(sizeof *dir);
    u64 stamp = 0;

    if(!dir)
        return 0;

    listFiles(dir, path);

    // a sum: the system lists the files in any order
    for(s32 i = 0; i < dir->count; i++)
    {
        char file[TICNAME_MAX];
        u64 hash = 14695981039346656037ull;

        if(!filePath(file, path, dir->names[i]))
            continue;

        for(const char* c = dir->names[i]; *c; c++)
            hash = (hash ^ (u8)*c) * 1099511628211ull;

        hash ^= fs_stamp(file);
        hash = (hash ^ (hash >> 31)) * 0xbf58476d1ce4e5b9ull;
        stamp += hash ^ (hash >> 29);
    }

    free(dir);
    return stamp;
}

// The files of a folder in memory, their text as the cart has it: another
// editor may end its lines as Windows does, or begin the file with a mark.
typedef struct
{
    const CartDir* dir;
    char* text[CARTDIR_FILES];
    s32 size[CARTDIR_FILES];
} Texts;

static s32 plainText(char* text, s32 size)
{
    s32 out = 0;

    for(s32 i = size >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0 ? 3 : 0; i < size; i++)
        if(text[i] != '\r' || i + 1 == size || text[i + 1] != '\n')
            text[out++] = text[i];

    text[out] = '\0';
    return out;
}

// NULL when it can't be read; the text ends with a zero.
static char* readText(const char* folder, const char* name, s32* size)
{
    char path[TICNAME_MAX];
    s32 length = 0;
    void* bytes = filePath(path, folder, name) ? fs_read(path, &length) : NULL;
    char* text = bytes ? malloc((size_t)length + 1) : NULL;

    if(text)
    {
        memcpy(text, bytes, length);
        *size = plainText(text, length);
    }

    free(bytes);
    return text;
}

static const char* getText(void* data, const char* path, s32* size)
{
    const Texts* texts = data;

    for(s32 i = 0; i < texts->dir->count; i++)
        if(texts->text[i] && strcmp(texts->dir->names[i], path) == 0)
        {
            *size = texts->size[i];
            return texts->text[i];
        }

    *size = 0;
    return NULL;
}

static void freeTexts(Texts* texts)
{
    if(texts && texts->dir)
        for(s32 i = 0; i < texts->dir->count; i++)
            free(texts->text[i]);

    free(texts);
}

static void loadModule(const char* path, tic_cartridge* cart)
{
    char file[TICNAME_MAX];
    s32 size = 0;
    void* bytes = filePath(file, path, Module) ? fs_read(file, &size) : NULL;

    if(bytes && size > 0 && size <= (s32)sizeof cart->binary.data)
    {
        memcpy(cart->binary.data, bytes, size);
        cart->binary.size = size;
    }

    free(bytes);
}

bool cartdir_load(CartDir* dir, const char* path, const tic_script* script, tic_cartridge* cart, char error[CARTDIR_ERROR])
{
    CartDir* found = malloc(sizeof *found);
    Texts* texts = calloc(1, sizeof *texts);
    tic_cartridge* next = malloc(sizeof *next);
    bool done = false;

    snprintf(error, CARTDIR_ERROR, "out of memory");

    if(!found || !texts || !next)
        goto end;

    texts->dir = found;

    if(!listFiles(found, path))
    {
        snprintf(error, CARTDIR_ERROR, "the folder has too many files");
        goto end;
    }

    if(!hasMain(found))
    {
        snprintf(error, CARTDIR_ERROR, "the folder has no main file, like main.lua");
        goto end;
    }

    const char* paths[CARTDIR_FILES];
    s32 count = 0;

    for(s32 i = 0; i < found->count; i++)
    {
        if(strcmp(found->names[i], Module) == 0)
            continue;

        texts->text[i] = readText(path, found->names[i], &texts->size[i]);

        if(!texts->text[i])
        {
            snprintf(error, CARTDIR_ERROR, "can't read %s", found->names[i]);
            goto end;
        }

        paths[count++] = found->names[i];
    }

    char file[TIC_TREE_PATH];
    const tic_script* main = tic_cart_tree_main(script, paths, count, getText, texts);

    done = tic_cart_tree_load(next, main, paths, count, getText, texts, file);

    if(!done)
    {
        s32 size = 0;
        const char* text = getText(texts, file, &size);

        if(*file)
            snprintf(error, CARTDIR_ERROR, text && tic_cart_tree_conflicted(text, size) ? "finish the merge in %s" : "%s doesn't fit in the cart", file);

        goto end;
    }

    loadModule(path, next);
    memcpy(cart, next, sizeof *cart);
    memcpy(dir, found, sizeof *dir);

end:
    freeTexts(texts);
    free(found);
    free(next);
    return done;
}

// The files a save writes.
typedef struct
{
    CartDir dir;
    char* text[CARTDIR_FILES];
    s32 size[CARTDIR_FILES];
    const char* failed;
    char name[TIC_TREE_PATH];
} Writing;

static void addFile(void* data, const char* path, const char* text, s32 size)
{
    Writing* writing = data;
    CartDir* dir = &writing->dir;

    if(writing->failed)
        return;

    snprintf(writing->name, sizeof writing->name, "%s", path);

    // the name comes from the cart, and a cart may come from anyone: "../"
    // and the like are no file of it
    if(!tic_cart_tree_owns(path))
        writing->failed = "a file can't be called %s here";
    else if(dir->count == CARTDIR_FILES)
        writing->failed = "too many files, at %s";

    // one file on Windows and on the Mac
    for(s32 i = 0; i < dir->count && !writing->failed; i++)
        if(sameName(dir->names[i], path))
            writing->failed = "two files are called %s";

    char* copy = writing->failed ? NULL : malloc((size_t)size + 1);

    if(!writing->failed && !copy)
        writing->failed = "out of memory, at %s";

    if(writing->failed)
        return;

    memcpy(copy, text, size);
    copy[size] = '\0';

    writing->text[dir->count] = copy;
    writing->size[dir->count] = size;
    snprintf(dir->names[dir->count++], TIC_TREE_PATH, "%s", path);
}

static void freeWriting(Writing* writing)
{
    if(writing)
        for(s32 i = 0; i < writing->dir.count; i++)
            free(writing->text[i]);

    free(writing);
}

static void removeFile(const char* folder, const char* name)
{
    char path[TICNAME_MAX];

    if(filePath(path, folder, name))
        fs_remove(path);
}

static bool saveModule(CartDir* dir, const char* path, const tic_cartridge* cart)
{
    char file[TICNAME_MAX];

    if(!cart->binary.size)
        return true;

    if(!filePath(file, path, Module) || dir->count == CARTDIR_FILES)
        return false;

    s32 size = 0;
    void* bytes = fs_read(file, &size);
    const bool same = bytes && size == (s32)cart->binary.size && memcmp(bytes, cart->binary.data, size) == 0;
    free(bytes);

    if(!same && !fs_replace(file, cart->binary.data, (s32)cart->binary.size))
        return false;

    snprintf(dir->names[dir->count++], TIC_TREE_PATH, "%s", Module);
    return true;
}

bool cartdir_save(CartDir* dir, const char* path, const tic_script* script, const tic_cartridge* cart, char error[CARTDIR_ERROR])
{
    Writing* writing = calloc(1, sizeof *writing);
    bool* same = calloc(CARTDIR_FILES, sizeof *same);
    char file[TICNAME_MAX];
    bool done = false;

    if(!writing || !same || !tic_cart_tree_save(cart, script, addFile, writing))
    {
        snprintf(error, CARTDIR_ERROR, "out of memory");
        goto end;
    }

    if(writing->failed)
    {
        snprintf(error, CARTDIR_ERROR, writing->failed, writing->name);
        goto end;
    }

    if(!fs_isdir(path))
    {
        snprintf(error, CARTDIR_ERROR, "the cart's folder is not there");
        goto end;
    }

    const CartDir* next = &writing->dir;

    for(s32 i = 0; i < next->count; i++)
    {
        s32 size = 0;
        char* text = readText(path, next->names[i], &size);

        if(!text)
            continue;

        const bool merging = tic_cart_tree_conflicted(text, size);
        same[i] = size == writing->size[i] && memcmp(text, writing->text[i], size) == 0;
        free(text);

        if(merging)
        {
            snprintf(error, CARTDIR_ERROR, "finish the merge in %s", next->names[i]);
            goto end;
        }
    }

    // "Enemy.lua" that became "enemy.lua" is one file where the letters' case
    // makes no difference, so the old name goes before the new one comes
    for(s32 i = 0; i < dir->count; i++)
        for(s32 n = 0; n < next->count; n++)
            if(strcmp(dir->names[i], next->names[n]) != 0 && sameName(dir->names[i], next->names[n]))
            {
                removeFile(path, dir->names[i]);
                same[n] = false;
            }

    bool assets = cart->binary.size > 0;

    for(s32 i = 0; i < next->count; i++)
        assets |= strncmp(next->names[i], "assets/", 7) == 0;

    if(assets && filePath(file, path, Assets) && !fs_isdir(file))
        fs_mkdir(file);

    for(s32 i = 0; i < next->count; i++)
        if(!same[i] && !(filePath(file, path, next->names[i]) && fs_replace(file, writing->text[i], writing->size[i])))
        {
            snprintf(error, CARTDIR_ERROR, "can't write %s", next->names[i]);
            goto end;
        }

    // the names of the texts are the first ones: freeWriting() counts on it
    const s32 texts = writing->dir.count;
    const bool module = saveModule(&writing->dir, path, cart);

    if(!module)
    {
        snprintf(error, CARTDIR_ERROR, "can't write %s", Module);
        goto end;
    }

    for(s32 i = 0; i < dir->count; i++)
        if(!has(next, dir->names[i]))
            removeFile(path, dir->names[i]);

    memcpy(dir, next, sizeof *dir);
    writing->dir.count = texts;
    done = true;

end:
    freeWriting(writing);
    free(same);
    return done;
}

static bool writeNew(const char* folder, const char* name, const char* text)
{
    char path[TICNAME_MAX];

    return filePath(path, folder, name) && (fs_exists(path) || fs_write(path, text, (s32)strlen(text)));
}

bool cartdir_create(CartDir* dir, const char* path, const tic_script* script, const tic_cartridge* cart, char error[CARTDIR_ERROR])
{
    cartdir_look(dir, path);

    if(dir->count)
    {
        snprintf(error, CARTDIR_ERROR, "the folder has a %s already", dir->names[0]);
        return false;
    }

    const bool made = !fs_isdir(path);

    if(made && !fs_mkdir(path))
    {
        snprintf(error, CARTDIR_ERROR, "can't make the folder");
        return false;
    }

    if(!cartdir_save(dir, path, script, cart, error))
    {
        // only when nothing went in it: a folder with a file stays
        if(made)
            fs_rmdir(path);

        return false;
    }

    // a module without a source has to go with the cart
    const bool source = strcmp(script->name, "wasm") != 0;

    if(!writeNew(path, ".gitattributes", "* text=auto eol=lf\n*.wasm binary\n") || (source && !writeNew(path, ".gitignore", "*.wasm\n")))
    {
        snprintf(error, CARTDIR_ERROR, "can't write the folder's .gitattributes");
        return false;
    }

    return true;
}
