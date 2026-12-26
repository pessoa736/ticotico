#include "recent.h"
#include "paths.h"
#include "tools.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__TIC_LINUX__) || defined(__TIC_MACOSX__)
#include <limits.h>
#endif

static const char RecentPath[] = TIC_LOCAL "recent.txt";

void recent_init(Recent* recent, tic_fs* fs)
{
    *recent = (Recent){.fs = fs};

    lines_load(&recent->carts, fs, RecentPath);
}

void recent_free(Recent* recent)
{
    lines_free(&recent->carts);
}

bool recent_outside(const char* path)
{
    return path[0] == '/' || path[0] == '\\' || (path[0] && path[1] == ':');
}

// A launch may have named the file from the folder the program started in,
// which is another one the next time.
bool recent_whole_path(const char* path, char* out, s32 size)
{
    if(recent_outside(path))
        return snprintf(out, size, "%s", path) < size;

#if defined(__TIC_LINUX__) || defined(__TIC_MACOSX__)
    char full[PATH_MAX];

    return realpath(path, full) && snprintf(out, size, "%s", full) < size;
#else
    return false;
#endif
}

static bool cartPath(const Recent* recent, const CartName* cart, char* out, s32 size)
{
    if(cart->launched)
        return recent_whole_path(cart->path, out, size);

    if(!fs_exists(tic_fs_path(recent->fs, cart->name)))
        return false;

    if(*cart->name == '/')
        return snprintf(out, size, "%s", cart->name + 1) < size;

    char dir[TICNAME_MAX];
    tic_fs_dir(recent->fs, dir);

    return snprintf(out, size, "%s%s%s", dir, *dir ? "/" : "", cart->name) < size;
}

void recent_update(Recent* recent, const CartName* cart)
{
    // The studio's own carts, the config one, live in its folder of settings.
    if(!*cart->name || strcmp(recent->seen, cart->path) == 0 || strstr(cart->name, TIC_LOCAL))
        return;

    snprintf(recent->seen, sizeof recent->seen, "%s", cart->path);

    char path[TICNAME_MAX];

    if(!cartPath(recent, cart, path, sizeof path))
        return;

    Lines* carts = &recent->carts;

    for(s32 i = carts->count - 1; i >= 0; i--)
        if(strcmp(carts->items[i], path) == 0)
            lines_remove(carts, i);

    lines_add(carts, path, RECENT_MAX);
    lines_save(carts, recent->fs, RecentPath, NULL);
}

static s32 lineIndex(const Recent* recent, s32 index)
{
    return recent->carts.count - 1 - index;
}

const char* recent_path(const Recent* recent, s32 index)
{
    const s32 line = lineIndex(recent, index);

    return index >= 0 && line >= 0 ? recent->carts.items[line] : NULL;
}

void recent_remove(Recent* recent, s32 index)
{
    lines_remove(&recent->carts, lineIndex(recent, index));
    lines_save(&recent->carts, recent->fs, RecentPath, NULL);
}

// The last `parts` parts of the path: 1 is the file's name.
static const char* pathEnd(const char* path, s32 parts)
{
    const char* ptr = path + strlen(path);

    while(ptr > path)
    {
        if((ptr[-1] == '/' || ptr[-1] == '\\') && --parts == 0)
            break;

        ptr--;
    }

    return ptr;
}

void recent_shorten(const char* name, char* out, s32 size)
{
    // The name's end tells carts apart better than its start: "snake-2.tico".
    const s32 length = (s32)strlen(name);

    if(length < size)
        snprintf(out, size, "%s", name);
    else
    {
        name += length - (size - 3);

        // not from the middle of a character
        while(((u8)*name & 0xc0) == 0x80)
            name++;

        snprintf(out, size, "..%s", name);
    }
}

void recent_label(const Recent* recent, s32 index, char* out, s32 size)
{
    const char* path = recent_path(recent, index);

    if(!path)
    {
        *out = '\0';
        return;
    }

    const char* name = pathEnd(path, 1);

    for(s32 i = 0; i < recent->carts.count; i++)
        if(i != index && strcmp(pathEnd(recent_path(recent, i), 1), name) == 0)
        {
            name = pathEnd(path, 2);
            break;
        }

    recent_shorten(name, out, size);
}

const char* recent_file_name(const char* path)
{
    return pathEnd(path, 1);
}
