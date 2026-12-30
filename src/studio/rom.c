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

// Loading a cart into the running machine and writing it back out: the console
// and the browser both work on the loaded cart, so neither owns it.

#include "rom.h"
#include "backup.h"
#include "recent.h"
#include "studio/paths.h"
#include "cart.h"
#include "tools.h"
#include "fs.h"
#include "config.h"
#include "defines.h"
#include "script.h"
#include "ext/png.h"

#include <stdio.h>

#if defined(BUILD_RENDER_CACHE)
#include "core/core.h"

// The cover is drawn inside the studio's frame: keep studio.h's redirects for
// the two calls it uses, so the draw cache sees them.
#define tic_api_cls(tic, ...)   (((tic_core*)(tic))->api.cls(tic, __VA_ARGS__))
#define tic_api_print(tic, ...) (((tic_core*)(tic))->api.print(tic, __VA_ARGS__))
#endif

#if defined(TIC80_PRO)
#include "project.h"
#endif

void rom_set_cart_name(const RomDeps* deps, const char* name, const char* path)
{
    CartName* rom = deps->cart;

    if(rom->name != name) snprintf(rom->name, sizeof rom->name, "%s", name);
    if(rom->path != path) snprintf(rom->path, sizeof rom->path, "%s", path);

    rom->launched = false;
    rom->folder = false;
}

// A launch or a drop names its own file; the name is the path's last part.
static const char* pathName(const char* path)
{
    const char* ptr = path + strlen(path);

    while(ptr > path && ptr[-1] != '/' && ptr[-1] != '\\')
        --ptr;

    return ptr;
}

// The bytes into the machine's cart, by what the name says they are.
static bool parseCart(tic_mem* tic, const char* name, const void* bytes, s32 size)
{
    bool loaded = false;

    if(tic_tool_has_ext(name, PNG_EXT))
    {
        tic_cartridge* cart = loadPngCart((png_buffer){(u8*)bytes, size});

        if(cart)
        {
            memcpy(&tic->cart, cart, sizeof(tic_cartridge));
            free(cart);
            loaded = true;
        }
    }
    else if(tic_tool_is_cart(name))
    {
        tic_cart_load(&tic->cart, bytes, size);
        loaded = true;
    }
#if defined(TIC80_PRO)
    else if(tic_tool_is_project(name))
    {
        tic_cartridge* cart = malloc(sizeof(tic_cartridge));

        if(cart)
        {
            loaded = tic_project_load(name, bytes, size, cart);

            if(loaded)
                memcpy(&tic->cart, cart, sizeof(tic_cartridge));

            free(cart);
        }
    }
#endif

    if(loaded)
        tic_api_reset(tic);

    return loaded;
}

// The one cart loader; a name that is not a cart or fails to parse loads nothing.
bool rom_load_bytes(const RomDeps* deps, const char* name, const void* bytes, s32 size)
{
    if(!parseCart(deps->tic, name, bytes, size))
        return false;

    rom_set_cart_name(deps, name, tic_fs_path(deps->fs, name));

    deps->loaded(deps->host);

    return true;
}

#if defined(BUILD_EDITORS)
bool rom_replace_bytes(const RomDeps* deps, const char* ext, const void* bytes, s32 size)
{
    if(!parseCart(deps->tic, ext, bytes, size))
        return false;

    deps->loaded(deps->host);
    return true;
}

bool rom_backup_name(const RomDeps* deps, char* out, size_t size)
{
    const CartName* cart = deps->cart;

    if(!*cart->name)
        return (size_t)snprintf(out, size, "%s", BACKUP_UNTITLED) < size;

    char folder[TICNAME_MAX];
    snprintf(folder, sizeof folder, "%s", tic_fs_pathroot(deps->fs, ""));

    return backup_name(folder, cart->path, out, size);
}

// A save goes on without its copy: a disk that cannot take one more file may
// still take the cart in the place of the old one.
static void keepBackup(const RomDeps* deps, const char* file, const void* bytes, s32 size)
{
    char folder[TICNAME_MAX], name[TICNAME_MAX], path[TICNAME_MAX * 2];

    // both come in the file system's one buffer
    snprintf(path, sizeof path, "%s", file);
    snprintf(folder, sizeof folder, "%s", tic_fs_pathroot(deps->fs, ""));

    if(backup_name(folder, path, name, sizeof name))
        backup_keep(folder, name, path, bytes, size);
}
#endif

#if defined(BUILD_EDITORS)
// A folder's cart as it is on the disk, kept before a save goes over it.
static void keepFolder(const RomDeps* deps)
{
    char folder[TICNAME_MAX], name[TICNAME_MAX], error[CARTDIR_ERROR];
    CartDir* dir = malloc(sizeof(CartDir));
    tic_cartridge* cart = malloc(sizeof(tic_cartridge));
    u8* bytes = malloc(TIC_CART_SAVE_SIZE);

    snprintf(folder, sizeof folder, "%s", tic_fs_pathroot(deps->fs, ""));

    // nothing to keep when the save changes nothing
    if(dir && cart && bytes && backup_name(folder, deps->cart->path, name, sizeof name) &&
       cartdir_load(dir, deps->cart->path, tic_get_script(deps->tic), cart, error))
    {
        const s32 size = tic_cart_save(cart, bytes);
        u8* next = malloc(TIC_CART_SAVE_SIZE);

        if(next && (tic_cart_save(&deps->tic->cart, next) != size || memcmp(next, bytes, size) != 0))
            backup_add(folder, name, CART_EXT, bytes, size);

        free(next);
    }

    free(dir);
    free(cart);
    free(bytes);
}

static bool saveFolder(const RomDeps* deps, char error[CARTDIR_ERROR])
{
    keepFolder(deps);

    if(!cartdir_save(deps->dir, deps->cart->path, tic_get_script(deps->tic), &deps->tic->cart, error))
        return false;

    deps->saved(deps->host);
    return true;
}

static bool openFolder(const RomDeps* deps, const char* name, const char* path, char error[CARTDIR_ERROR])
{
    if(strlen(name) >= sizeof deps->cart->name || strlen(path) >= sizeof deps->cart->path)
    {
        snprintf(error, CARTDIR_ERROR, "the folder's name is too long");
        return false;
    }

    if(!cartdir_load(deps->dir, path, tic_get_script(deps->tic), &deps->tic->cart, error))
        return false;

    tic_api_reset(deps->tic);
    rom_set_cart_name(deps, name, path);
    deps->cart->folder = true;
    deps->loaded(deps->host);

    return true;
}

// The name of a folder without what may end it, "game/" or "./game/".
static void folderName(const char* name, char* out, size_t size)
{
    snprintf(out, size, "%s", name);

    for(size_t end = strlen(out); end > 1 && (out[end - 1] == '/' || out[end - 1] == '\\'); end--)
        out[end - 1] = '\0';
}

bool rom_open_folder(const RomDeps* deps, const char* name, char error[CARTDIR_ERROR])
{
    char plain[TICNAME_MAX], path[TICNAME_MAX * 2];

    folderName(name, plain, sizeof plain);
    snprintf(path, sizeof path, "%s", tic_fs_path(deps->fs, plain));

    return openFolder(deps, plain, path, error);
}

bool rom_make_folder(const RomDeps* deps, const char* name, char error[CARTDIR_ERROR])
{
    char plain[TICNAME_MAX], path[TICNAME_MAX * 2];

    folderName(name, plain, sizeof plain);
    snprintf(path, sizeof path, "%s", tic_fs_path(deps->fs, plain));

    if(strlen(path) >= sizeof deps->cart->path)
    {
        snprintf(error, CARTDIR_ERROR, "the folder's name is too long");
        return false;
    }

    if(!cartdir_create(deps->dir, path, tic_get_script(deps->tic), &deps->tic->cart, error))
        return false;

    rom_set_cart_name(deps, plain, path);
    deps->cart->folder = true;
    deps->saved(deps->host);

    return true;
}
#endif

u64 rom_stamp(const RomDeps* deps)
{
#if defined(BUILD_EDITORS)
    if(deps->cart->folder)
        return cartdir_stamp(deps->cart->path);
#endif

    return fs_date(deps->cart->path);
}

typedef struct
{
    const RomDeps* deps;
    fs_done_cb done;
    void* data;
} LoadCartData;

static void asyncLoadDone(const char* name, const u8* bytes, s32 size, fs_result result, void* data)
{
    LoadCartData* load = data;

    if(result.code == FS_OK && !rom_load_bytes(load->deps, name, bytes, size))
        result = (fs_result){FS_UNSUPPORTED, "not a cart"};

    if(load->done)
        load->done(result, load->data);

    free(load);
}

void rom_load_cart_async(const RomDeps* deps, const char* path, s32 token, fs_done_cb done, void* data)
{
#if defined(BUILD_EDITORS)
    if(deps->dir && !token && cartdir_is(tic_fs_path(deps->fs, path)))
    {
        char error[CARTDIR_ERROR];
        const bool opened = rom_open_folder(deps, path, error);

        if(done)
            done(opened ? (fs_result){FS_OK, NULL} : (fs_result){FS_IO, error}, data);
        return;
    }
#endif

    LoadCartData* load = malloc(sizeof(LoadCartData));

    if(!load)
    {
        if(done)
            done((fs_result){FS_IO, "out of memory"}, data);
        return;
    }

    *load = (LoadCartData){deps, done, data};

    tic_fs_load_token(deps->fs, path, token, asyncLoadDone, load);
}

// The launch and a drop load a local path; a remote answer would come later.
typedef struct
{
    const RomDeps* deps;
    char path[TICNAME_MAX];
    bool loaded;
    bool finished;
    bool waited;
    bool cancelled;
} SyncLoadData;

static void syncLoadDone(const char* name, const u8* bytes, s32 size, fs_result result, void* data)
{
    SyncLoadData* load = data;

    load->finished = true;

    if(result.code == FS_OK && !load->cancelled && rom_load_bytes(load->deps, name, bytes, size))
    {
        // A launch named the file itself; its path stays the cart's.
        rom_set_cart_name(load->deps, name, load->path);

        load->loaded = true;
    }

    if(load->waited)
        free(load);
}

bool rom_load_cart(const RomDeps* deps, const char* path)
{
#if defined(BUILD_EDITORS)
    if(deps->dir)
    {
        char error[CARTDIR_ERROR], plain[TICNAME_MAX];

        if(cartdir_is(tic_fs_path(deps->fs, path)))
            return rom_open_folder(deps, path, error);

        folderName(path, plain, sizeof plain);

        if(cartdir_is(plain))
        {
            // "." is this folder, whatever it is called
            char whole[TICNAME_MAX];

            if(recent_whole_path(plain, whole, sizeof whole))
                snprintf(plain, sizeof plain, "%s", whole);

            const bool opened = openFolder(deps, pathName(plain), plain, error);

            if(opened)
                deps->cart->launched = true;
            else
                fprintf(stderr, "error: %s\n", error);

            return opened;
        }
    }
#endif

    SyncLoadData* load = calloc(1, sizeof(SyncLoadData));

    if(!load)
        return false;

    load->deps = deps;
    snprintf(load->path, sizeof load->path, "%s", path);

    tic_fs_load(deps->fs, path, syncLoadDone, load);

    bool loaded = load->loaded;

    if(!loaded)
    {
        // The process's own path, as a launch or a drop names it.
        s32 size = 0;
        void* data = fs_read(path, &size);

        if(data)
        {
            load->cancelled = true;

            const char* name = pathName(path);

            if(rom_load_bytes(deps, name, data, size))
            {
                rom_set_cart_name(deps, name, path);

                // A path the identity cannot hold keeps the mount's save.
                deps->cart->launched = strlen(name) < sizeof deps->cart->name &&
                                       strlen(path) < sizeof deps->cart->path;
                loaded = true;
            }

            free(data);
        }
    }

    load->waited = true;

    if(load->finished)
        free(load);

    return loaded;
}

// The cart's file changed under the studio — another editor, a build — and the
// machine takes it again: the reload the console used to do for the host.
bool rom_reload_cart(const RomDeps* deps, char error[CARTDIR_ERROR])
{
    tic_mem* tic = deps->tic;
    const char* path = deps->cart->path;

    *error = '\0';

#if defined(BUILD_EDITORS)
    if(deps->cart->folder)
    {
        tic_cartridge* next = malloc(sizeof(tic_cartridge));
        const bool loaded = next && cartdir_load(deps->dir, path, tic_get_script(tic), next, error);

        if(loaded)
        {
            // a clone has no module: the one of this cart is good while the
            // source is the same, and the next run looks at that
            if(!next->binary.size)
                memcpy(&next->binary, &tic->cart.binary, sizeof next->binary);

            memcpy(&tic->cart, next, sizeof(tic_cartridge));
            deps->loaded(deps->host);
        }

        free(next);
        return loaded;
    }
#endif

    if(*path)
    {
        s32 size = 0;
        void* data = fs_read(path, &size);

        if(data) SCOPE(free(data))
            {
#if defined(TIC80_PRO)
                if(tic_tool_is_project(path))
                    tic_project_load(deps->cart->name, data, size, &tic->cart);
                else
#endif
                    tic_cart_load(&tic->cart, data, size);

                deps->loaded(deps->host);
            }
    }

    return true;
}

static void drawShadowText(tic_mem* tic, const char* text, s32 x, s32 y, tic_color color, s32 scale)
{
    tic_api_print(tic, text, x, y + scale, tic_color_black, false, scale, false);
    tic_api_print(tic, text, x, y, color, false, scale, false);
}

// The bytes a save writes and the path they go to; NULL when they cannot be built.
static u8* serializeCart(const RomDeps* deps, const char* name, char* path, s32* size)
{
    tic_mem* tic = deps->tic;

    u8* buffer = NULL;

    snprintf(path, TICNAME_MAX, "%s", name);

    if(tic_tool_has_ext(name, PNG_EXT))
    {
        png_buffer cover;

        {
            enum
            {
                CoverWidth = 256
            };

            static const u8 Cartridge[] =
                {
#include "../build/assets/cart.png.dat"
                };

            png_buffer template = {(u8*)Cartridge, sizeof Cartridge};
            png_img img = png_read(template, NULL);

            // draw screen
            {
                enum
                {
                    PaddingLeft = 8,
                    PaddingTop = 8
                };

                const tic_bank* bank = &tic->cart.bank0;
                const tic_rgb* pal = bank->palette.vbank0.colors;
                const u8* screen = bank->screen.data;
                u32* ptr = img.values + PaddingTop * CoverWidth + PaddingLeft;

                for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
                    ptr[i / TIC80_WIDTH * CoverWidth + i % TIC80_WIDTH] = tic_rgba(pal + tic_tool_peek4(screen, i));
            }

            // draw title/author/desc
            {
                enum
                {
                    Width = 224,
                    Height = 40,
                    PaddingTop = 162,
                    PaddingLeft = 16,
                    Scale = 2,
                    Row = TIC_FONT_HEIGHT * 2 * Scale
                };

                tic_api_cls(tic, tic_color_dark_grey);

                const char* comment = tic_get_script(tic)->singleComment;

                const char* title = tic_tool_metatag(tic->cart.code.data, "title", comment);
                if(*title)
                {
                    drawShadowText(tic, title, 0, 0, tic_color_white, Scale);
                }

                const char* author = tic_tool_metatag(tic->cart.code.data, "author", comment);
                if(*author)
                {
                    char buf[TICNAME_MAX];
                    snprintf(buf, sizeof buf, "by %s", author);
                    drawShadowText(tic, buf, 0, Row, tic_color_grey, Scale);
                }

                u32* ptr = img.values + PaddingTop * CoverWidth + PaddingLeft;
                const u8* screen = tic->ram->vram.screen.data;
                // The palette of the cartridge, whatever the cart's own is: TICOTICO.
                const tic_rgb Label[] = {
                    {0x0b, 0x07, 0x09}, {0x5a, 0x0c, 0x1f}, {0xd6, 0x14, 0x1f}, {0xf7, 0x96, 0x1a}, {0xef, 0xd4, 0x8a}, {0xbc, 0xbd, 0x4e}, {0x6f, 0x7d, 0x2e}, {0x15, 0x32, 0x3c}, {0x8b, 0x32, 0x16}, {0x1f, 0x74, 0x80}, {0xff, 0x6f, 0x4e}, {0x48, 0xb3, 0xc5}, {0xfd, 0xf9, 0xef}, {0xc9, 0xb8, 0xa3}, {0x8b, 0x74, 0x66}, {0x36, 0x25, 0x28}};
                const tic_rgb* pal = Label;

                for(s32 y = 0; y < Height; y++)
                    for(s32 x = 0; x < Width; x++)
                        ptr[CoverWidth * y + x] = tic_rgba(pal + tic_tool_peek4(screen, y * TIC80_WIDTH + x));
            }

            cover = png_write(img, (png_buffer){NULL, 0});

            free(img.data);
        }

        png_buffer zip = png_create(TIC_CART_ZIP_SIZE);

        {
            png_buffer cart = png_create(TIC_CART_SAVE_SIZE);
            cart.size = tic_cart_save(&tic->cart, cart.data);
            zip.size = tic_tool_zip(zip.data, zip.size, cart.data, cart.size);
            free(cart.data);
        }

        png_buffer result = png_encode(cover, zip);
        free(zip.data);
        free(cover.data);

        buffer = result.data;
        *size = result.size;
    }
#if defined(TIC80_PRO)
    else if(tic_tool_is_project(name))
    {
        buffer = malloc(TIC_CART_SAVE_SIZE * 3);

        if(buffer)
            *size = tic_project_save(name, buffer, &tic->cart);
    }
#endif
    else
    {
        buffer = malloc(TIC_CART_SAVE_SIZE);

        if(buffer)
        {
            snprintf(path, TICNAME_MAX, "%s", tic_tool_cart_name(name));
            *size = tic_cart_save(&tic->cart, buffer);
        }
    }

    if(!*size)
    {
        free(buffer);
        buffer = NULL;
    }

    return buffer;
}

typedef struct
{
    const RomDeps* deps;
    rom_save_done done;
    void* data;
    u8* bytes;
    char dir[TICNAME_MAX]; // the requested path's directory, with its slash
} SaveRequest;

static void onCartWritten(const char* name, fs_result result, void* data)
{
    SaveRequest* save = data;
    const RomDeps* deps = save->deps;

    if(result.code == FS_OK && name && *name)
    {
        // The mount chose the stored name; the directory was the caller's.
        char stored[TICNAME_MAX];
        snprintf(stored, sizeof stored, "%s%s", save->dir, name);

        rom_set_cart_name(deps, stored, tic_fs_path(deps->fs, stored));
        deps->saved(deps->host);
    }

    if(save->done)
        save->done(name, result, save->data);

    free(save->bytes);
    free(save);
}

void rom_save_cart(const RomDeps* deps, const char* name, rom_save_done done, void* data)
{
    // A bare save writes over the cart the session loaded.
    const bool bare = !name || !*name;

    if(bare)
        name = deps->cart->name;

    if(!*name)
    {
        if(done)
            done(NULL, (fs_result){FS_IO, "cart name is missing"}, data);
        return;
    }

    if(strcmp(name, CONFIG_TIC_PATH) == 0)
    {
        Config* config = deps->config;
        config->saveConfigCart(config);
        deps->saved(deps->host);

        if(done)
            done(name, (fs_result){FS_OK, NULL}, data);
        return;
    }

#if defined(BUILD_EDITORS)
    if(bare && deps->cart->folder)
    {
        char error[CARTDIR_ERROR];
        const bool written = saveFolder(deps, error);

        if(done)
            done(deps->cart->name, written ? (fs_result){FS_OK, NULL} : (fs_result){FS_IO, error}, data);
        return;
    }
#endif

    char path[TICNAME_MAX];
    s32 size = 0;
    u8* bytes = serializeCart(deps, name, path, &size);

    if(!bytes)
    {
        if(done)
            done(path, (fs_result){FS_IO, "the cart could not be written"}, data);
        return;
    }

    // A launch or a drop outside the mount: the bare save goes back to that
    // file, not the mount's folder.
    if(bare && deps->cart->launched)
    {
#if defined(BUILD_EDITORS)
        keepBackup(deps, deps->cart->path, bytes, size);
#endif

        const bool written = fs_write(deps->cart->path, bytes, size);
        free(bytes);

        if(written)
            deps->saved(deps->host);

        if(done)
        {
            fs_result result = written
                                   ? (fs_result){FS_OK, NULL}
                                   : (fs_result){FS_IO, "the cart could not be written"};
            done(deps->cart->name, result, data);
        }
        return;
    }

    SaveRequest* save = calloc(1, sizeof(SaveRequest));

    if(!save)
    {
        free(bytes);

        if(done)
            done(path, (fs_result){FS_IO, "out of memory"}, data);
        return;
    }

    *save = (SaveRequest){.deps = deps, .done = done, .data = data, .bytes = bytes};

    const char* slash = strrchr(path, '/');

    if(slash)
        snprintf(save->dir, sizeof save->dir, "%.*s", (s32)(slash - path + 1), path);

#if defined(BUILD_EDITORS)
    keepBackup(deps, tic_fs_path(deps->fs, path), bytes, size);
#endif

    tic_fs_save(deps->fs, path, bytes, size, onCartWritten, save);
}

// The .tic's name with the new extension; false when it does not fit.
static bool newCartName(const char* old, char* out, s32 size)
{
    const s32 stem = (s32)(strlen(old) - strlen(OLD_CART_EXT));
    return snprintf(out, size, "%.*s" CART_EXT, stem, old) < size;
}

static const fs_result ConvertExists = {FS_EXISTS, "the .tico is already there"};
static const fs_result ConvertFailed = {FS_IO, "the cart could not be written"};

// The open cart's file: the one a bare save writes over, or where it was loaded
// from when the folder changed since.
static const char* openCartPath(const RomDeps* deps)
{
    if(deps->cart->launched)
        return deps->cart->path;

    const char* path = tic_fs_path(deps->fs, deps->cart->name);
    return fs_exists(path) ? path : deps->cart->path;
}

// The open cart is written from the machine, so what was not saved goes along.
static fs_result convertOpenCart(const RomDeps* deps)
{
    char name[TICNAME_MAX], path[TICNAME_MAX];
    const char* old = openCartPath(deps);

    if(!fs_exists(old))
        return (fs_result){FS_NOT_FOUND, "the .tic is not in a folder here, SAVE it first"};

    if(!newCartName(deps->cart->name, name, sizeof name) || !newCartName(old, path, sizeof path))
        return (fs_result){FS_IO, "the cart's name is too long"};

    if(fs_exists(path))
        return ConvertExists;

    char unused[TICNAME_MAX];
    s32 size = 0;
    u8* bytes = serializeCart(deps, name, unused, &size);

    if(!bytes)
        return ConvertFailed;

    const bool written = fs_write(path, bytes, size);
    free(bytes);

    if(!written)
        return ConvertFailed;

    const bool launched = deps->cart->launched;
    rom_set_cart_name(deps, name, path);
    deps->cart->launched = launched;
    deps->saved(deps->host);

    return (fs_result){FS_OK, NULL};
}

typedef struct
{
    const RomDeps* deps;
    rom_save_done done;
    void* data;
    char old[TICNAME_MAX];
    char name[TICNAME_MAX];
} ConvertRequest;

static void convertEnd(ConvertRequest* convert, fs_result result)
{
    convert->done(convert->name, result, convert->data);
    free(convert);
}

static void onConvertSaved(const char* name, fs_result result, void* data)
{
    (void)name;
    convertEnd(data, result);
}

static void onConvertLoaded(const char* name, const u8* bytes, s32 size, fs_result result, void* data)
{
    (void)name;
    ConvertRequest* convert = data;

    if(result.code == FS_OK)
        tic_fs_save(convert->deps->fs, convert->name, bytes, size, onConvertSaved, convert);
    else
        convertEnd(convert, result);
}

static void onConvertChecked(const fs_item* item, fs_result result, void* data)
{
    (void)item;
    ConvertRequest* convert = data;

    if(result.code == FS_NOT_FOUND)
        tic_fs_load(convert->deps->fs, convert->old, onConvertLoaded, convert);
    else
        convertEnd(convert, result.code == FS_OK ? ConvertExists : result);
}

void rom_convert_cart(const RomDeps* deps, const char* name, rom_save_done done, void* data)
{
    bool open = !name || !*name;

    if(!open && *deps->cart->name)
    {
        char path[TICNAME_MAX];
        snprintf(path, sizeof path, "%s", tic_fs_path(deps->fs, name));
        open = strcmp(path, openCartPath(deps)) == 0;
    }

    if(open)
        name = deps->cart->name;

    if(!tic_fs_is_old_cart(name))
    {
        const char* why = !*name                                 ? "no .tic is open, name one"
                          : tic_tool_has_ext(name, OLD_CART_EXT) ? "the program needs this one as a .tic"
                                                                 : "only a .tic is converted";

        done(name, (fs_result){FS_UNSUPPORTED, why}, data);
        return;
    }

    if(open)
    {
        const fs_result result = convertOpenCart(deps);
        done(deps->cart->name, result, data);
        return;
    }

    ConvertRequest* convert = calloc(1, sizeof(ConvertRequest));

    if(!convert)
    {
        done(name, (fs_result){FS_IO, "out of memory"}, data);
        return;
    }

    *convert = (ConvertRequest){.deps = deps, .done = done, .data = data};
    snprintf(convert->old, sizeof convert->old, "%s", name);

    if(newCartName(name, convert->name, sizeof convert->name))
        tic_fs_stat(deps->fs, convert->name, onConvertChecked, convert);
    else
        convertEnd(convert, (fs_result){FS_IO, "the cart's name is too long"});
}

void rom_autosave(const RomDeps* deps, rom_save_done done, void* data)
{
    char namepath[TICNAME_MAX + 16];
    snprintf(namepath, sizeof namepath, "/downloads/%s", deps->cart->name);

    rom_save_cart(deps, namepath, done, data);
}
