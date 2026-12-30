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

#include "mcptools.h"

#include "mcpplay.h"

#include "cart.h"
#include "core/core.h"
#include "studio/backup.h"
#include "studio/cartfiles.h"
#include "studio/ccompile.h"
#include "studio/fs.h"
#include "studio/helptext.h"
#include "studio/lsp.h"
#include "studio/paths.h"
#include "studio/threads.h"
#include "studio/typecheck.h"
#include "studio/typeckfiles.h"
#include "tools.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(TIC80_PRO)
#define CODE_LIMIT (sizeof(tic_code) - 1)
#else
#define CODE_LIMIT TIC_BANK_SIZE
#endif

enum
{
    // The carts one answer lists, and how deep the folders go.
    LIST_CARTS = 300,
    LIST_DEPTH = 4,

    // The lines of a file one answer has, when nobody says how many.
    READ_LINES = 400,

    // How long a check may take: the first one loads the compiler.
    CHECK_MS = 60000,
    // LuaLS says nothing of a cart it finds right: how long until its silence,
    // and the time after its last word, are an answer.
    LUALS_SILENCE_MS = 20000,
    LUALS_SETTLE_MS = 1500,
};

struct Tools
{
    char folder[TICNAME_MAX];
    char app[TICNAME_MAX];

    // the cart a tool works on, read from its file each time
    tic_mem* tic;
    char cart[TICNAME_MAX];

    Typeck* typeck;
    Lsp* luals;

    // a cart that would not stop: no other can run beside it
    Play* stuck;
};

Tools* tools_new(const char* folder, const char* app)
{
    Tools* tools = calloc(1, sizeof *tools);

    if(!tools)
        return NULL;

    tools->tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);

    if(!tools->tic)
    {
        free(tools);
        return NULL;
    }

    snprintf(tools->folder, sizeof tools->folder, "%s", folder);
    snprintf(tools->app, sizeof tools->app, "%s", app);
    return tools;
}

void tools_free(Tools* tools)
{
    if(!tools)
        return;

    typeck_free(tools->typeck);
    lsp_free(tools->luals);

    if(tools->stuck && play_over(tools->stuck))
        play_free(tools->stuck);

    tic_core_close(tools->tic);
    free(tools);
}

// --- What came in -------------------------------------------------------------

typedef struct
{
    Tools* tools;
    const JDoc* json;
    s32 args;
    MText* out;
    MText* pictures;
} Call;

static bool fail(Call* call, const char* why)
{
    mtext_add(call->out, why);
    return false;
}

static s32 argument(const Call* call, const char* name)
{
    return jdoc_member(call->json, call->args, name);
}

static s32 number(const Call* call, const char* name, s32 fallback)
{
    return jdoc_int(call->json, argument(call, name), fallback);
}

static bool given(const Call* call, const char* name)
{
    const JDocKind kind = jdoc_kind(call->json, argument(call, name));
    return kind != JDocNone && kind != JDocNull;
}

// The text of an argument, for the caller to free, with the line breaks of the
// carts; NULL without it.
static char* textArgument(const Call* call, const char* name)
{
    char* text = jdoc_string(call->json, argument(call, name));

    if(!text)
        return NULL;

    char* out = text;

    for(const char* c = text; *c; c++)
        if(*c != '\r' || c[1] != '\n')
            *out++ = *c;

    *out = '\0';
    return text;
}

// --- The cart -----------------------------------------------------------------

static char* codeOf(Tools* tools)
{
    return tools->tic->cart.code.data;
}

// A path of the folder and nothing out of it: no "..", no folder that starts
// with a dot, which are the studio's own, and no drive.
static bool pathOk(const char* path)
{
    if(!*path || strlen(path) >= TICNAME_MAX / 2 || strpbrk(path, "\\:*?\"<>|"))
        return false;

    for(const char* part = path; part; part = strchr(part, '/'), part = part ? part + 1 : NULL)
        if(*part == '\0' || *part == '/' || *part == '.')
            return false;

    for(const char* c = path; *c; c++)
        if((u8)*c < 0x20)
            return false;

    return tic_tool_is_cart(path);
}

static bool inFolder(const char* folder, const char* path, char* out, size_t size)
{
    return (size_t)snprintf(out, size, "%s%s", folder, path) < size;
}

static bool cartArgument(Call* call, char* file, size_t size)
{
    Tools* tools = call->tools;
    char* name = jdoc_string(call->json, argument(call, "cart"));
    const bool ok = name && pathOk(name) && inFolder(tools->folder, name, file, size);

    if(ok)
        snprintf(tools->cart, sizeof tools->cart, "%s", name);

    free(name);
    return ok || fail(call, "`cart` has to be the path of a .tico (or .tic) in the folder, like \"game.tico\" or \"games/pong.tico\".");
}

static bool openCart(Call* call)
{
    char file[TICNAME_MAX];

    if(!cartArgument(call, file, sizeof file))
        return false;

    s32 size = 0;
    void* data = fs_exists(file) ? fs_read(file, &size) : NULL;

    if(!data || size <= 0)
    {
        free(data);
        mtext_format(call->out, "There is no cart %s in the folder. cart_list shows the ones there are, and cart_new makes one.", call->tools->cart);
        return false;
    }

    tic_cart_load(&call->tools->tic->cart, data, size);
    free(data);
    return true;
}

typedef enum
{
    CartWritten,
    CartNotWritten,
    CartNotKept, // the copy of the one before could not be made
} CartWrite;

static CartWrite writeCart(Tools* tools, bool keep)
{
    char file[TICNAME_MAX];
    u8* data = malloc(TIC_CART_SAVE_SIZE);
    const s32 size = data ? tic_cart_save(&tools->tic->cart, data) : 0;
    CartWrite result = CartNotWritten;

    if(size > 0 && inFolder(tools->folder, tools->cart, file, sizeof file))
    {
        if(keep && !backup_keep(tools->folder, tools->cart, file, data, size))
            result = CartNotKept;
        else if(fs_replace(file, data, size))
            result = CartWritten;
    }

    free(data);
    return result;
}

static bool saveCart(Call* call)
{
    switch(writeCart(call->tools, true))
    {
        case CartWritten: return true;
        case CartNotKept: return fail(call, "Not saved: the copy of the cart from before could not be written. Is the disk full?");
        default: return fail(call, "The cart could not be written. Is the disk full, or the file read-only?");
    }
}

static const tic_script* scriptOf(Tools* tools)
{
    return tic_get_script(tools->tic);
}

static s32 countLines(const char* text, s32 size)
{
    s32 lines = 0;

    for(s32 i = 0; i < size; i++)
        lines += text[i] == '\n';

    return lines + (size > 0 && text[size - 1] != '\n');
}

static void tellRoom(Call* call)
{
    mtext_format(call->out, " The code of the cart takes %d of %d bytes.", (s32)strlen(codeOf(call->tools)), (s32)CODE_LIMIT);
}

// --- Carts --------------------------------------------------------------------

typedef struct
{
    Call* call;
    const char* path;
    s32 depth;
    s32* count;
} Listing;

static void listFolder(Call* call, const char* path, s32 depth, s32* count);

static bool onListed(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    const Listing* listing = data;
    char path[TICNAME_MAX];

    if((size_t)snprintf(path, sizeof path, "%s%s", listing->path, name) >= sizeof path - 1)
        return true;

    if(dir)
    {
        strcat(path, "/");

        if(listing->depth < LIST_DEPTH)
            listFolder(listing->call, path, listing->depth + 1, listing->count);
    }
    else if(tic_tool_is_cart(name))
    {
        if(*listing->count < LIST_CARTS)
            mtext_format(listing->call->out, "%s\n", path);

        (*listing->count)++;
    }

    return true;
}

static void listFolder(Call* call, const char* path, s32 depth, s32* count)
{
    char full[TICNAME_MAX];
    Listing listing = {call, path, depth, count};

    if(inFolder(call->tools->folder, path, full, sizeof full))
        fs_enum(full, onListed, &listing);
}

static bool cartList(Call* call)
{
    s32 count = 0;
    listFolder(call, "", 0, &count);

    if(!count)
        mtext_add(call->out, "The folder has no carts yet. cart_new makes one.");
    else if(count > LIST_CARTS)
        mtext_format(call->out, "... and %d more", count - LIST_CARTS);

    return true;
}

// The value of a header line, "-- title: x", when the code has that line.
static void setHeader(char* code, const tic_script* script, const char* tag, const char* value)
{
    char start[64];
    snprintf(start, sizeof start, "%s %s:", script->singleComment, tag);

    char* line = strstr(code, start);

    if(!line)
        return;

    line += strlen(start);

    while(*line == ' ')
        line++;

    const size_t old = strcspn(line, "\n"), size = strcspn(value, "\n");

    if(strlen(code) - old + size > CODE_LIMIT)
        return;

    memmove(line + size, line + old, strlen(line + old) + 1);
    memcpy(line, value, size);
}

// Only the lines at the top that are comments.
static void keepHeader(char* code, const tic_script* script)
{
    char* line = code;

    while(strncmp(line, script->singleComment, strlen(script->singleComment)) == 0)
    {
        char* next = strchr(line, '\n');

        if(!next)
            return;

        line = next + 1;
    }

    memset(line, 0, strlen(line));
}

static const tic_script* languageNamed(const char* name)
{
    // Lua starts on 5.5, as `new lua` does
    FOREACH_LANG(script)
    if(strcmp(name, "lua") == 0 && strcmp(script->name, "lua55") == 0)
        return script;

    FOREACH_LANG(script)
    if(strcmp(script->name, name) == 0)
        return script;

    return NULL;
}

static bool cartNew(Call* call)
{
    Tools* tools = call->tools;
    char file[TICNAME_MAX];

    if(!cartArgument(call, file, sizeof file))
        return false;

    if(fs_exists(file))
    {
        mtext_format(call->out, "%s is there already. Take another name, or change that one with file_write.", tools->cart);
        return false;
    }

    char* language = jdoc_string(call->json, argument(call, "language"));
    const tic_script* script = languageNamed(language ? language : "lua");
    free(language);

    if(!script || !script->demo.data)
    {
        mtext_add(call->out, "`language` has to be one of:");

        FOREACH_LANG(known)
        mtext_format(call->out, " %s", known->name);

        return false;
    }

    // the cart `new` starts from, which a person can have made their own
    char own[TICNAME_MAX];
    const bool named = (size_t)snprintf(own, sizeof own, "%s" TIC_LOCAL_VERSION "default_%s" OLD_CART_EXT, tools->app, script->name) < sizeof own;
    s32 size = 0;
    u8* data = named && fs_exists(own) ? fs_read(own, &size) : NULL;

    if(!data || size <= 0)
    {
        free(data);
        data = calloc(1, TIC_CART_SAVE_SIZE);
        size = data ? (s32)tic_tool_unzip(data, TIC_CART_SAVE_SIZE, script->demo.data, script->demo.size) : 0;
    }

    if(size > 0)
        tic_cart_load(&tools->tic->cart, data, size);

    free(data);

    if(size <= 0)
        return fail(call, "The cart could not be made: no memory.");

    tic_cartridge* cart = &tools->tic->cart;
    char* code = cart->code.data;

    if(jdoc_true(call->json, argument(call, "empty")))
    {
        keepHeader(code, script);
        memset(&cart->bank0.tiles, 0, sizeof cart->bank0.tiles);
        memset(&cart->bank0.sprites, 0, sizeof cart->bank0.sprites);
        memset(&cart->bank0.flags, 0, sizeof cart->bank0.flags);
        memset(&cart->bank0.map, 0, sizeof cart->bank0.map);
        memset(&cart->bank0.sfx.samples, 0, sizeof cart->bank0.sfx.samples);
        memset(&cart->bank0.music, 0, sizeof cart->bank0.music);
        memset(&cart->bank0.screen, 0, sizeof cart->bank0.screen);
    }

    char* title = textArgument(call, "title");
    char* author = textArgument(call, "author");
    char* about = textArgument(call, "description");

    if(title)
        setHeader(code, script, "title", title);

    if(author)
        setHeader(code, script, "author", author);

    if(about)
        setHeader(code, script, "desc", about);

    free(title);
    free(author);
    free(about);

    tic_core_add_clock_line(code, CODE_LIMIT, script);
    fs_mkdirs(file, strlen(tools->folder));

    if(!saveCart(call))
        return false;

    mtext_format(call->out, "Made %s. Its main file is main%s:\n\n%s", tools->cart, script->fileExtension, code);
    return true;
}

static void tellHeader(Call* call, const tic_script* script)
{
    static const char* const Tags[] = {"title", "author", "desc", "clock", "check", "input", "saveid", "repo"};
    const char* comment = script->singleComment ? script->singleComment : "--";

    for(s32 i = 0; i < COUNT_OF(Tags); i++)
    {
        const char* value = tic_tool_metatag(codeOf(call->tools), Tags[i], comment);

        if(*value)
            mtext_format(call->out, "%s: %s\n", Tags[i], value);
    }
}

// The numbers of the parts that have something, as "1-4 7 256".
static void tellUsed(Call* call, const char* name, const void* data, s32 size, s32 count, s32 first)
{
    const u8* parts = data;
    bool any = false;

    for(s32 i = 0; i < count; i++)
    {
        if(tic_tool_empty(parts + i * size, size))
            continue;

        s32 last = i;

        while(last + 1 < count && !tic_tool_empty(parts + (last + 1) * size, size))
            last++;

        mtext_format(call->out, any ? " " : "%s: ", name);
        any = true;
        mtext_format(call->out, last > i ? "%d-%d" : "%d", i + first, last + first);
        i = last;
    }

    if(any)
        mtext_add(call->out, "\n");
}

static bool cartInfo(Call* call)
{
    if(!openCart(call))
        return false;

    Tools* tools = call->tools;
    const tic_cartridge* cart = &tools->tic->cart;
    const tic_script* script = scriptOf(tools);

    mtext_format(call->out, "%s, in %s\n", tools->cart, script->name);
    tellHeader(call, script);

    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(cart->code.data, script, files, CARTFILES_MAX);

    mtext_add(call->out, "\nfiles:\n");

    for(s32 i = 0; i < count; i++)
        mtext_format(call->out, "  %s: %d lines, %d bytes%s\n", files[i].name, countLines(cart->code.data + files[i].start, files[i].end - files[i].start), files[i].end - files[i].start, i == 0 ? ", the main one" : "");

    mtext_format(call->out, "  in all, %d of %d bytes\n\npalette:", (s32)strlen(cart->code.data), (s32)CODE_LIMIT);

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
    {
        const tic_rgb* color = &cart->bank0.palette.vbank0.colors[i];
        mtext_format(call->out, " %d=#%02x%02x%02x", i, color->r, color->g, color->b);
    }

    mtext_add(call->out, "\n");

    // background tiles and sprites are one sheet for spr(), 0 to 511
    tellUsed(call, "tiles with a drawing", &cart->bank0.tiles, sizeof(tic_tile), TIC_BANK_SPRITES, 0);
    tellUsed(call, "sprites with a drawing", &cart->bank0.sprites, sizeof(tic_tile), TIC_BANK_SPRITES, TIC_BANK_SPRITES);

    s32 left = TIC_MAP_WIDTH, top = TIC_MAP_HEIGHT, right = -1, bottom = -1;

    for(s32 y = 0; y < TIC_MAP_HEIGHT; y++)
        for(s32 x = 0; x < TIC_MAP_WIDTH; x++)
            if(cart->bank0.map.data[y * TIC_MAP_WIDTH + x])
            {
                left = MIN(left, x);
                top = MIN(top, y);
                right = MAX(right, x);
                bottom = MAX(bottom, y);
            }

    if(right >= 0)
        mtext_format(call->out, "map: used from %d,%d to %d,%d\n", left, top, right, bottom);

    tellUsed(call, "sfx", &cart->bank0.sfx.samples, sizeof(tic_sample), SFX_COUNT, 0);
    tellUsed(call, "music patterns", &cart->bank0.music.patterns, sizeof(tic_track_pattern), MUSIC_PATTERNS, PATTERN_START);
    tellUsed(call, "music tracks", &cart->bank0.music.tracks, sizeof(tic_track), MUSIC_TRACKS, 0);

    BackupCopy list[BACKUP_COPIES];
    const s32 copies = backup_list(tools->folder, tools->cart, list);

    if(copies)
        mtext_format(call->out, "copies from before a save: %d\n", copies);

    return true;
}

static bool cartUndo(Call* call)
{
    char file[TICNAME_MAX];

    if(!cartArgument(call, file, sizeof file))
        return false;

    Tools* tools = call->tools;

    if(!backup_restore(tools->folder, tools->cart))
    {
        mtext_format(call->out, "There is no copy of %s to go back to.", tools->cart);
        return false;
    }

    BackupCopy left[BACKUP_COPIES];

    mtext_format(call->out, "%s is as it was before the last save. Copies left: %d.", tools->cart, backup_list(tools->folder, tools->cart, left));
    return true;
}

// --- Files --------------------------------------------------------------------

typedef struct
{
    CartFile list[CARTFILES_MAX];
    s32 count;
    s32 index; // -1 when the cart has no such file
    char name[CARTFILES_NAME];
} Files;

// The files of the open cart and the one the call names, the main one without
// a name.
static bool fileArgument(Call* call, Files* files)
{
    files->count = cartfiles_list(codeOf(call->tools), scriptOf(call->tools), files->list, CARTFILES_MAX);
    files->index = -1;

    char* name = jdoc_string(call->json, argument(call, "file"));
    const bool fits = (size_t)snprintf(files->name, sizeof files->name, "%s", name ? name : files->list[0].name) < sizeof files->name;
    free(name);

    for(s32 i = 0; i < files->count; i++)
        if(strcmp(files->list[i].name, files->name) == 0)
            files->index = i;

    return fits || fail(call, "The name of the file is too long.");
}

static bool noFile(Call* call, const Files* files)
{
    mtext_format(call->out, "The cart has no file %s. It has:", files->name);

    for(s32 i = 0; i < files->count; i++)
        mtext_format(call->out, " %s", files->list[i].name);

    return false;
}

static bool fileRead(Call* call)
{
    Files files;

    if(!openCart(call) || !fileArgument(call, &files))
        return false;

    if(files.index < 0)
        return noFile(call, &files);

    const char* code = codeOf(call->tools);
    const char* start = code + files.list[files.index].start;
    const char* end = code + files.list[files.index].end;
    const s32 total = countLines(start, (s32)(end - start));
    const s32 from = MAX(number(call, "from", 1), 1);
    const s32 lines = MAX(number(call, "lines", READ_LINES), 1);
    const s32 to = lines > total - from ? total : from + lines - 1;

    if(from > total && total)
    {
        mtext_format(call->out, "%s has %d lines.", files.name, total);
        return false;
    }

    for(s32 line = 1; line < from; line++)
        start = (const char*)memchr(start, '\n', (size_t)(end - start)) + 1;

    const char* stop = start;

    for(s32 line = from; line <= to && stop < end; line++)
    {
        const char* next = memchr(stop, '\n', (size_t)(end - stop));
        stop = next ? next + 1 : end;
    }

    mtext_format(call->out, "%s, lines %d to %d of %d:\n", files.name, from, to, total);
    mtext_put(call->out, start, (size_t)(stop - start));
    return true;
}

// A line that starts another file cannot be in the text of one.
static bool hasFileLine(const char* text)
{
    for(const char* line = text; line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
    {
        s32 size = 0;

        if(tic_script_file_line(line, &size))
            return true;
    }

    return false;
}

static bool tellSaved(Call* call, const char* name, const tic_script* before)
{
    Tools* tools = call->tools;

    if(!saveCart(call))
        return false;

    const tic_script* now = scriptOf(tools);

    mtext_format(call->out, "%s saved.", name);
    tellRoom(call);

    // the language is a comment line of the main file, easy to leave out
    if(now != before)
        mtext_format(call->out, "\nCareful: the cart was in %s and is in %s now, because of the \"script:\" line in the first comments of its main file, or for the lack of it. For %s it is \"%s script: %s\".",
                     before->name, now->name, before->name, before->singleComment, strcmp(before->name, "lua55") == 0 ? "lua\" and \"-- lua: 5.5" : before->name);

    return true;
}

static bool replaceText(Call* call, const Files* files, const char* text)
{
    Tools* tools = call->tools;
    const tic_script* script = scriptOf(tools);

    if(hasFileLine(text))
        return fail(call, "The text has a \"@@@ file:\" line, which starts another file of the cart. Write each file with a call of its own.");

    if(files->index >= 0 ? cartfiles_replace(codeOf(tools), CODE_LIMIT, script, files->index, text)
                         : cartfiles_add(codeOf(tools), CODE_LIMIT, script, files->name, text))
        return tellSaved(call, files->name, script);

    if(files->index < 0 && !cartfiles_name_ok(codeOf(tools), script, files->name, -1))
        return fail(call, "That name does not fit a file of a cart: letters, digits, \"_\" and \"-\", and one extension, like \"enemy.lua\" or \"levels.txt\".");

    mtext_add(call->out, "Not saved, it does not fit.");
    tellRoom(call);
    return false;
}

static bool fileWrite(Call* call)
{
    Files files;

    if(!openCart(call) || !fileArgument(call, &files))
        return false;

    char* text = textArgument(call, "text");
    const bool done = text ? replaceText(call, &files, text) : fail(call, "`text` is missing: what the whole file is to have.");

    free(text);
    return done;
}

static bool editText(Call* call, const Files* files, const char* old, const char* new)
{
    const char* code = codeOf(call->tools);
    const CartFile* file = &files->list[files->index];
    char* text = calloc(1, (size_t)(file->end - file->start) + 1);

    if(!text)
        return fail(call, "No memory.");

    memcpy(text, code + file->start, (size_t)(file->end - file->start));

    s32 found = 0;

    for(const char* at = text; (at = strstr(at, old)); at += strlen(old))
        found++;

    bool done = false;

    if(!found)
        mtext_format(call->out, "%s does not have that `old` text. It has to be as file_read shows it, spaces and all.", files->name);
    else if(found > 1 && !jdoc_true(call->json, argument(call, "all")))
        mtext_format(call->out, "%s has that `old` text %d times. Put more of the lines around it, or set `all`.", files->name, found);
    else
    {
        MText changed = {0};
        const char* from = text;

        for(const char* at; (at = strstr(from, old)); from = at + strlen(old))
        {
            mtext_put(&changed, from, (size_t)(at - from));
            mtext_add(&changed, new);
        }

        mtext_add(&changed, from);
        done = changed.failed ? fail(call, "No memory.") : replaceText(call, files, mtext_string(&changed));
        mtext_free(&changed);
    }

    free(text);
    return done;
}

static bool fileEdit(Call* call)
{
    Files files;

    if(!openCart(call) || !fileArgument(call, &files))
        return false;

    if(files.index < 0)
        return noFile(call, &files);

    char* old = textArgument(call, "old");
    char* new = textArgument(call, "new");
    const bool done = old && *old && new ? editText(call, &files, old, new) : fail(call, "`old` and `new` are the text to find and what goes in its place.");

    free(old);
    free(new);
    return done;
}

static bool fileDelete(Call* call)
{
    Files files;

    if(!openCart(call) || !fileArgument(call, &files))
        return false;

    if(files.index < 0)
        return noFile(call, &files);

    if(files.index == 0)
        return fail(call, "The main file stays: a cart is not one without it. file_write changes it.");

    const tic_script* script = scriptOf(call->tools);

    if(!cartfiles_remove(codeOf(call->tools), script, files.index) || !saveCart(call))
        return fail(call, call->out->size ? "" : "It could not be taken out.");

    mtext_format(call->out, "%s is out of the cart.", files.name);
    tellRoom(call);
    return true;
}

// --- Drawings -----------------------------------------------------------------

static void addPicture(Call* call, u8* png, s32 size)
{
    if(!png)
        return;

    mtext_add(call->pictures, ",{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"");
    mtext_base64(call->pictures, png, (size_t)size);
    mtext_add(call->pictures, "\"}");
    free(png);
}

static tic_tile* tileOf(Tools* tools, s32 id)
{
    tic_bank* bank = &tools->tic->cart.bank0;
    return id < TIC_BANK_SPRITES ? &bank->tiles.data[id] : &bank->sprites.data[id - TIC_BANK_SPRITES];
}

// Whether a block of tiles from `id` on is inside its half of the sheet, 16
// tiles by 16.
static bool blockOk(s32 id, s32 w, s32 h)
{
    return id >= 0 && id < TIC_SPRITES && w > 0 && h > 0 && id % TIC_SPRITESHEET_COLS + w <= TIC_SPRITESHEET_COLS && id % TIC_BANK_SPRITES / TIC_SPRITESHEET_COLS + h <= TIC_SPRITESHEET_COLS;
}

static const char BlockHelp[] = "The block has to be inside the sheet: `id` is its first tile, 0 to 255 for the background and 256 to 511 for the sprites, each a sheet of 16 by 16 tiles.";

static bool spriteRead(Call* call)
{
    if(!openCart(call))
        return false;

    Tools* tools = call->tools;
    const s32 id = number(call, "id", -1), w = number(call, "w", 1), h = number(call, "h", 1);

    if(!blockOk(id, w, h))
        return fail(call, BlockHelp);

    const s32 width = w * TIC_SPRITESIZE, height = h * TIC_SPRITESIZE;
    const tic_palette* palette = &tools->tic->cart.bank0.palette.vbank0;
    u32* pixels = malloc(sizeof(u32) * (size_t)width * (size_t)height);

    mtext_format(call->out, "%d by %d pixels from %d on, a digit a colour:\n", width, height, id);

    for(s32 y = 0; y < height; y++)
    {
        for(s32 x = 0; x < width; x++)
        {
            const tic_tile* tile = tileOf(tools, id + y / TIC_SPRITESIZE * TIC_SPRITESHEET_COLS + x / TIC_SPRITESIZE);
            const u8 color = tic_tool_peek4(tile, (u32)(y % TIC_SPRITESIZE * TIC_SPRITESIZE + x % TIC_SPRITESIZE));

            mtext_format(call->out, "%x", color);

            if(pixels)
                pixels[y * width + x] = tic_rgba(&palette->colors[color]);
        }

        mtext_add(call->out, "\n");
    }

    mtext_add(call->out, "flags:");

    for(s32 y = 0; y < h; y++)
        for(s32 x = 0; x < w; x++)
            mtext_format(call->out, " %d", tools->tic->cart.bank0.flags.data[id + y * TIC_SPRITESHEET_COLS + x]);

    if(pixels)
    {
        s32 size = 0;
        const s32 scale = MAX(256 / MAX(width, height), 2);
        u8* png = play_png(pixels, width, width, height, scale, &size);

        addPicture(call, png, size);
        free(pixels);
    }

    return true;
}

static bool drawRows(Call* call, s32 id, s32 rows, s32 height, s32 width)
{
    for(s32 y = 0; y < height; y++)
    {
        s32 size = 0;
        const char* row = jdoc_raw(call->json, jdoc_item(call->json, rows, y), &size);

        for(s32 x = 0; x < width; x++)
        {
            if(row[x] == '.')
                continue;

            if(!isxdigit((u8)row[x]))
            {
                mtext_format(call->out, "Row %d has a \"%c\": a pixel is a digit of the colour, 0 to f, or \".\" to leave it.", y, row[x]);
                return false;
            }

            const u8 color = (u8)(isdigit((u8)row[x]) ? row[x] - '0' : tolower((u8)row[x]) - 'a' + 10);
            tic_tile* tile = tileOf(call->tools, id + y / TIC_SPRITESIZE * TIC_SPRITESHEET_COLS + x / TIC_SPRITESIZE);
            tic_tool_poke4(tile, (u32)(y % TIC_SPRITESIZE * TIC_SPRITESIZE + x % TIC_SPRITESIZE), color);
        }
    }

    return true;
}

static bool spriteWrite(Call* call)
{
    if(!openCart(call))
        return false;

    const s32 id = number(call, "id", -1), rows = argument(call, "rows");
    const s32 height = jdoc_size(call->json, rows);
    s32 width = 0;

    if(jdoc_kind(call->json, rows) == JDocArray)
        for(s32 y = 0; y < height; y++)
        {
            s32 size = 0;
            const s32 row = jdoc_item(call->json, rows, y);
            jdoc_raw(call->json, row, &size);

            if(jdoc_kind(call->json, row) != JDocString || (y && size != width))
                return fail(call, "`rows` are texts of the same length, one for each line of pixels.");

            width = size;
        }

    s32 w = width / TIC_SPRITESIZE, h = height / TIC_SPRITESIZE;

    if(height && (width % TIC_SPRITESIZE || height % TIC_SPRITESIZE || !width))
    {
        mtext_format(call->out, "The drawing is %d by %d pixels, and tiles are 8 by 8: both have to be multiples of 8.", width, height);
        return false;
    }

    if(!height)
    {
        if(!given(call, "flags"))
            return fail(call, "`rows` is missing: the lines of pixels, a digit a colour.");

        w = h = 1;
    }

    if(!blockOk(id, w, h))
        return fail(call, BlockHelp);

    if(height && !drawRows(call, id, rows, height, width))
        return false;

    if(given(call, "flags"))
        for(s32 y = 0; y < h; y++)
            for(s32 x = 0; x < w; x++)
                call->tools->tic->cart.bank0.flags.data[id + y * TIC_SPRITESHEET_COLS + x] = (u8)number(call, "flags", 0);

    if(!saveCart(call))
        return false;

    mtext_format(call->out, "Saved, %d by %d tiles from %d on.", w, h, id);

    if(w > 1 || h > 1)
        mtext_format(call->out, " spr(%d,x,y,0,1,0,0,%d,%d) draws it whole, with 0 as the clear colour.", id, w, h);

    return true;
}

static bool mapRead(Call* call)
{
    if(!openCart(call))
        return false;

    const s32 x = number(call, "x", 0), y = number(call, "y", 0);
    const s32 w = number(call, "w", TIC_MAP_SCREEN_WIDTH), h = number(call, "h", TIC_MAP_SCREEN_HEIGHT);

    if(x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > TIC_MAP_WIDTH || y + h > TIC_MAP_HEIGHT)
        return fail(call, "The map is 240 by 136 cells, and the part has to be inside it.");

    mtext_format(call->out, "%d by %d cells from %d,%d on:\n", w, h, x, y);

    for(s32 row = y; row < y + h; row++)
    {
        for(s32 column = x; column < x + w; column++)
            mtext_format(call->out, column > x ? " %d" : "%d", call->tools->tic->cart.bank0.map.data[row * TIC_MAP_WIDTH + column]);

        mtext_add(call->out, "\n");
    }

    return true;
}

// The cells of a line, "1 2 . 4": how many, -1 when one is not a tile. A
// "." is -1, the cell as it is.
static s32 cellsOf(const char* line, s32 size, s32* cells)
{
    s32 count = 0;

    for(s32 i = 0; i < size;)
    {
        if(line[i] == ' ' || line[i] == ',')
        {
            i++;
            continue;
        }

        if(count == TIC_MAP_WIDTH)
            return -1;

        s32 value = -1;

        if(line[i] == '.')
            i++;
        else
        {
            if(!isdigit((u8)line[i]))
                return -1;

            for(value = 0; i < size && isdigit((u8)line[i]) && value < 1000; i++)
                value = value * 10 + line[i] - '0';

            if(value >= TIC_BANK_SPRITES)
                return -1;
        }

        cells[count++] = value;
    }

    return count;
}

static bool mapWrite(Call* call)
{
    if(!openCart(call))
        return false;

    const s32 x = number(call, "x", -1), y = number(call, "y", -1), rows = argument(call, "rows");
    const s32 lines = jdoc_kind(call->json, rows) == JDocArray ? jdoc_size(call->json, rows) : 0;
    const s32 height = number(call, "h", lines);
    s32 width = number(call, "w", 0);

    if(!lines)
        return fail(call, "`rows` is missing: the lines of the map, each with its tiles as \"1 2 3\".");

    if(x < 0 || y < 0 || height <= 0 || y + height > TIC_MAP_HEIGHT)
        return fail(call, "The map is 240 by 136 cells, and what is written has to be inside it.");

    for(s32 row = 0; row < height; row++)
    {
        s32 cells[TIC_MAP_WIDTH], size = 0;
        const char* line = jdoc_raw(call->json, jdoc_item(call->json, rows, row % lines), &size);
        const s32 count = cellsOf(line, size, cells);
        const s32 wide = width ? width : count;

        if(count <= 0)
        {
            mtext_format(call->out, "Line %d is not one of tiles: numbers from 0 to 255 with spaces between them, and \".\" for a cell to leave.", row % lines);
            return false;
        }

        if(x + wide > TIC_MAP_WIDTH)
            return fail(call, "The map is 240 by 136 cells, and what is written has to be inside it.");

        for(s32 column = 0; column < wide; column++)
            if(cells[column % count] >= 0)
                call->tools->tic->cart.bank0.map.data[(y + row) * TIC_MAP_WIDTH + x + column] = (u8)cells[column % count];
    }

    if(!saveCart(call))
        return false;

    mtext_format(call->out, "Saved, %d lines from %d,%d on.", height, x, y);
    return true;
}

static bool paletteWrite(Call* call)
{
    if(!openCart(call))
        return false;

    tic_palettes* palettes = &call->tools->tic->cart.bank0.palette;
    tic_palette* palette = jdoc_true(call->json, argument(call, "overlay")) ? &palettes->vbank1 : &palettes->vbank0;
    const s32 colors = argument(call, "colors"), first = number(call, "first", 0);
    const s32 count = jdoc_kind(call->json, colors) == JDocArray ? jdoc_size(call->json, colors) : 0;

    if(!count || first < 0 || first + count > TIC_PALETTE_SIZE)
        return fail(call, "`colors` are 1 to 16 texts like \"#ff8800\", for the colours from `first` on.");

    for(s32 i = 0; i < count; i++)
    {
        char* color = jdoc_string(call->json, jdoc_item(call->json, colors, i));
        const char* digits = color && *color == '#' ? color + 1 : color;
        char* end = NULL;
        const u32 rgb = digits ? (u32)strtoul(digits, &end, 16) : 0;
        const bool ok = digits && strlen(digits) == 6 && isxdigit((u8)*digits) && !*end;

        free(color);

        if(!ok)
        {
            mtext_format(call->out, "Colour %d is not one: write it as \"#ff8800\".", first + i);
            return false;
        }

        palette->colors[first + i] = (tic_rgb){(u8)(rgb >> 16), (u8)(rgb >> 8), (u8)rgb};
    }

    if(!saveCart(call))
        return false;

    mtext_format(call->out, "Saved, %d colours from %d on.", count, first);
    return true;
}

// --- Sounds -------------------------------------------------------------------

static const char* const Notes[] = SFX_NOTES;

// "C-4" or "F#3": the note, 0 to 11, and the octave as the carts keep it, from
// 0 for the 1 of the editors.
static bool noteOf(const char* text, s32* note, s32* octave)
{
    for(s32 i = 0; i < NOTES; i++)
        if(toupper((u8)text[0]) == Notes[i][0] && text[1] == Notes[i][1] && text[2] >= '1' && text[2] <= '8')
        {
            *note = i;
            *octave = text[2] - '1';
            return true;
        }

    return false;
}

static void sampleCurve(MText* out, const char* name, const tic_sample* sample, s32 (*value)(const tic_sample*, s32))
{
    // the last value goes on to the end, so the ones equal to it are not said
    s32 count = SFX_TICKS;

    while(count > 1 && value(sample, count - 2) == value(sample, count - 1))
        count--;

    mtext_format(out, ",\"%s\":[", name);

    for(s32 i = 0; i < count; i++)
        mtext_format(out, i ? ",%d" : "%d", value(sample, i));

    mtext_add(out, "]");
}

static s32 volumeAt(const tic_sample* sample, s32 i)
{
    return MAX_VOLUME - sample->data[i].volume;
}
static s32 waveAt(const tic_sample* sample, s32 i)
{
    return sample->data[i].wave;
}
static s32 arpeggioAt(const tic_sample* sample, s32 i)
{
    return sample->data[i].chord;
}
static s32 pitchAt(const tic_sample* sample, s32 i)
{
    return sample->data[i].pitch;
}

static const struct Curve
{
    const char* name;
    s32 min;
    s32 max;
    s32 (*at)(const tic_sample*, s32);
} Curves[] = {
    {"volume", 0, MAX_VOLUME, volumeAt},
    {"wave", 0, WAVES_COUNT - 1, waveAt},
    {"arpeggio", 0, 15, arpeggioAt},
    {"pitch", -8, 7, pitchAt},
};

// In the order of tic_sample.loops.
static const char* const LoopNames[] = {"wave", "volume", "arpeggio", "pitch"};

static void tellSample(MText* out, const tic_sample* sample, s32 id)
{
    mtext_format(out, "{\"id\":%d,\"note\":\"%s%d\",\"speed\":%d", id, Notes[sample->note % NOTES], sample->octave + 1, sample->speed);

    for(s32 i = 0; i < COUNT_OF(Curves); i++)
        sampleCurve(out, Curves[i].name, sample, Curves[i].at);

    if(sample->pitch16x)
        mtext_add(out, ",\"pitch16x\":true");

    if(sample->reverse)
        mtext_add(out, ",\"down\":true");

    bool any = false;

    for(s32 i = 0; i < COUNT_OF(LoopNames); i++)
        if(sample->loops[i].size)
        {
            mtext_format(out, "%s\"%s\":[%d,%d]", any ? "," : ",\"loops\":{", LoopNames[i], sample->loops[i].start, sample->loops[i].size);
            any = true;
        }

    mtext_add(out, any ? "}}" : "}");
}

static const char* const Commands[] = {
#define COMMAND_DEF(name, letter, ...) #letter,
    MUSIC_CMD_LIST(COMMAND_DEF)
#undef COMMAND_DEF
};

static void tellRow(MText* out, const tic_track_row* row)
{
    char text[24] = "";

    if(row->note == NoteStop)
        snprintf(text, sizeof text, "stop");
    else if(row->note >= NoteStart)
        snprintf(text, sizeof text, "%s%d %02d", Notes[row->note - NoteStart], row->octave + 1, tic_tool_get_track_row_sfx(row));

    if(row->command)
    {
        const size_t size = strlen(text);
        snprintf(text + size, sizeof text - size, "%s%c%X%X", size ? " " : "", Commands[row->command][0], row->param1, row->param2);
    }

    mtext_json(out, text);
}

static void tellPattern(MText* out, const tic_track_pattern* pattern, s32 id)
{
    s32 count = MUSIC_PATTERN_ROWS;

    while(count > 1 && tic_tool_empty(&pattern->rows[count - 1], sizeof(tic_track_row)))
        count--;

    mtext_format(out, "{\"id\":%d,\"rows\":[", id);

    for(s32 i = 0; i < count; i++)
    {
        mtext_add(out, i ? "," : "");
        tellRow(out, &pattern->rows[i]);
    }

    mtext_add(out, "]}");
}

static void tellTrack(MText* out, const tic_track* track, s32 id)
{
    s32 count = MUSIC_FRAMES;

    while(count > 1 && tic_tool_empty(track->data + (count - 1) * TRACK_PATTERNS_SIZE, TRACK_PATTERNS_SIZE))
        count--;

    mtext_format(out, "{\"id\":%d,\"tempo\":%d,\"speed\":%d,\"rows\":%d,\"frames\":[", id, track->tempo + DEFAULT_TEMPO, track->speed + DEFAULT_SPEED, MUSIC_PATTERN_ROWS - track->rows);

    for(s32 frame = 0; frame < count; frame++)
        mtext_format(out, "%s[%d,%d,%d,%d]", frame ? "," : "", tic_tool_get_pattern_id(track, frame, 0), tic_tool_get_pattern_id(track, frame, 1), tic_tool_get_pattern_id(track, frame, 2), tic_tool_get_pattern_id(track, frame, 3));

    mtext_add(out, "]}");
}

static bool soundRead(Call* call)
{
    if(!openCart(call))
        return false;

    const tic_bank* bank = &call->tools->tic->cart.bank0;
    MText* out = call->out;
    bool any = false;

    mtext_add(out, "{\"waves\":[");

    for(s32 i = 0; i < WAVES_COUNT; i++)
    {
        if(tic_tool_empty(&bank->sfx.waveforms.items[i], sizeof(tic_waveform)))
            continue;

        mtext_format(out, "%s\n{\"id\":%d,\"values\":\"", any ? "," : "", i);
        any = true;

        for(s32 v = 0; v < WAVE_VALUES; v++)
            mtext_format(out, "%x", tic_tool_peek4(bank->sfx.waveforms.items[i].data, (u32)v));

        mtext_add(out, "\"}");
    }

    mtext_add(out, "],\n\"sfx\":[");
    any = false;

    for(s32 i = 0; i < SFX_COUNT; i++)
        if(!tic_tool_empty(&bank->sfx.samples.data[i], sizeof(tic_sample)))
        {
            mtext_add(out, any ? ",\n" : "\n");
            tellSample(out, &bank->sfx.samples.data[i], i);
            any = true;
        }

    mtext_add(out, "],\n\"patterns\":[");
    any = false;

    for(s32 i = 0; i < MUSIC_PATTERNS; i++)
        if(!tic_tool_empty(&bank->music.patterns.data[i], sizeof(tic_track_pattern)))
        {
            mtext_add(out, any ? ",\n" : "\n");
            tellPattern(out, &bank->music.patterns.data[i], i + PATTERN_START);
            any = true;
        }

    mtext_add(out, "],\n\"tracks\":[");
    any = false;

    for(s32 i = 0; i < MUSIC_TRACKS; i++)
        if(!tic_tool_empty(&bank->music.tracks.data[i], sizeof(tic_track)))
        {
            mtext_add(out, any ? ",\n" : "\n");
            tellTrack(out, &bank->music.tracks.data[i], i);
            any = true;
        }

    mtext_add(out, "]}");
    return true;
}

static bool writeWave(Call* call, s32 item)
{
    const s32 id = jdoc_int(call->json, jdoc_member(call->json, item, "id"), -1);
    s32 size = 0;
    const char* values = jdoc_raw(call->json, jdoc_member(call->json, item, "values"), &size);

    if(id < 0 || id >= WAVES_COUNT || size != WAVE_VALUES)
        return fail(call, "A wave is {\"id\": 0 to 15, \"values\": 32 digits from 0 to f}.");

    for(s32 i = 0; i < WAVE_VALUES; i++)
    {
        if(!isxdigit((u8)values[i]))
            return fail(call, "The values of a wave are 32 digits from 0 to f.");

        const u8 value = (u8)(isdigit((u8)values[i]) ? values[i] - '0' : tolower((u8)values[i]) - 'a' + 10);
        tic_tool_poke4(call->tools->tic->cart.bank0.sfx.waveforms.items[id].data, (u32)i, value);
    }

    return true;
}

static void setCurve(tic_sample* sample, s32 curve, s32 i, s32 value)
{
    switch(curve)
    {
        case 0: sample->data[i].volume = (u8)((MAX_VOLUME - value) & 15); break;
        case 1: sample->data[i].wave = (u8)(value & 15); break;
        case 2: sample->data[i].chord = (u8)(value & 15); break;
        // as four bits: -8 to 7
        default: sample->data[i].pitch = (s8)(((value + 8) & 15) - 8); break;
    }
}

static bool writeCurve(Call* call, s32 item, tic_sample* sample, s32 curve)
{
    const s32 values = jdoc_member(call->json, item, Curves[curve].name);
    const s32 count = jdoc_size(call->json, values);

    if(values < 0)
        return true;

    if(jdoc_kind(call->json, values) != JDocArray || !count || count > SFX_TICKS)
    {
        mtext_format(call->out, "`%s` of a sfx is a list of 1 to 30 numbers, one a tick.", Curves[curve].name);
        return false;
    }

    s32 value = 0;

    for(s32 i = 0; i < SFX_TICKS; i++)
    {
        if(i < count)
            value = jdoc_int(call->json, jdoc_item(call->json, values, i), Curves[curve].max + 1);

        if(value < Curves[curve].min || value > Curves[curve].max)
        {
            mtext_format(call->out, "`%s` of a sfx takes numbers from %d to %d.", Curves[curve].name, Curves[curve].min, Curves[curve].max);
            return false;
        }

        setCurve(sample, curve, i, value);
    }

    return true;
}

static bool writeSample(Call* call, s32 item)
{
    const JDoc* json = call->json;
    const s32 id = jdoc_int(json, jdoc_member(json, item, "id"), -1);

    if(id < 0 || id >= SFX_COUNT)
        return fail(call, "The `id` of a sfx is 0 to 63.");

    // what is not said is as in a sound nobody made: C-4, wave 0, full volume
    tic_sample* sample = &call->tools->tic->cart.bank0.sfx.samples.data[id];
    memset(sample, 0, sizeof *sample);
    sample->octave = 3;

    for(s32 i = 0; i < COUNT_OF(Curves); i++)
        if(!writeCurve(call, item, sample, i))
            return false;

    char* note = jdoc_string(json, jdoc_member(json, item, "note"));
    s32 at = 0, octave = 3;
    const bool named = !note || noteOf(note, &at, &octave);
    free(note);

    if(!named)
        return fail(call, "The `note` of a sfx is like \"C-4\" or \"F#3\", in the octaves 1 to 8.");

    const s32 speed = jdoc_int(json, jdoc_member(json, item, "speed"), 0);

    if(speed < -4 || speed > 3)
        return fail(call, "The `speed` of a sfx is -4 (slow) to 3 (fast), and 0 a value a tick.");

    sample->note = (u8)(at & 15);
    sample->octave = (u8)(octave & 7);
    sample->speed = (s8)(((speed + 4) & 7) - 4);
    sample->pitch16x = jdoc_true(json, jdoc_member(json, item, "pitch16x"));
    sample->reverse = jdoc_true(json, jdoc_member(json, item, "down"));

    for(s32 i = 0; i < COUNT_OF(LoopNames); i++)
    {
        const s32 loop = jdoc_member(json, jdoc_member(json, item, "loops"), LoopNames[i]);

        if(loop < 0)
            continue;

        const s32 start = jdoc_int(json, jdoc_item(json, loop, 0), -1), size = jdoc_int(json, jdoc_item(json, loop, 1), -1);

        if(start < 0 || start > 15 || size < 0 || size > 15)
            return fail(call, "A loop of a sfx is [start, size], both 0 to 15.");

        sample->loops[i].start = (u8)(start & 15);
        sample->loops[i].size = (u8)(size & 15);
    }

    return true;
}

// "C-4 05", "stop", "C-4 05 M88", "V42" or nothing.
static bool writeRow(const char* text, tic_track_row* row)
{
    memset(row, 0, sizeof *row);

    char words[3][8] = {{0}};
    s32 count = 0, read = 0;

    for(const char* c = text; *c; c += read)
        if(count == 3 || sscanf(c, " %7s%n", words[count], &read) != 1)
        {
            // only spaces are left
            if(strspn(c, " ") == strlen(c))
                break;

            return false;
        }
        else
            count++;

    s32 next = 0, note = 0, octave = 0;

    if(count && strcmp(words[0], "stop") == 0)
    {
        row->note = NoteStop;
        next = 1;
    }
    else if(count && strlen(words[0]) == 3 && noteOf(words[0], &note, &octave))
    {
        char* end = NULL;
        const long sfx = strtol(words[1], &end, 10);

        if(!*words[1] || *end || sfx < 0 || sfx >= SFX_COUNT)
            return false;

        row->note = (u8)((note + NoteStart) & 15);
        row->octave = (u8)(octave & 7);
        tic_tool_set_track_row_sfx(row, (s32)sfx);
        next = 2;
    }

    if(next == count)
        return true;

    const char* command = words[next];

    if(next + 1 != count || strlen(command) != 3 || !isxdigit((u8)command[1]) || !isxdigit((u8)command[2]))
        return false;

    for(s32 i = 1; i < COUNT_OF(Commands); i++)
        if(toupper((u8)command[0]) == Commands[i][0])
        {
            const s32 params = (s32)strtol(command + 1, NULL, 16);
            row->command = (u8)(i & 7);
            row->param1 = (u8)((params >> 4) & 15);
            row->param2 = (u8)(params & 15);
            return true;
        }

    return false;
}

static bool writePattern(Call* call, s32 item)
{
    const JDoc* json = call->json;
    const s32 id = jdoc_int(json, jdoc_member(json, item, "id"), -1), rows = jdoc_member(json, item, "rows");
    const s32 count = jdoc_size(json, rows);

    if(id < PATTERN_START || id > MUSIC_PATTERNS || jdoc_kind(json, rows) != JDocArray || count > MUSIC_PATTERN_ROWS)
        return fail(call, "A pattern is {\"id\": 1 to 60, \"rows\": up to 64 texts}.");

    tic_track_pattern* pattern = &call->tools->tic->cart.bank0.music.patterns.data[id - PATTERN_START];
    memset(pattern, 0, sizeof *pattern);

    for(s32 i = 0; i < count; i++)
    {
        char* text = jdoc_string(json, jdoc_item(json, rows, i));
        const bool ok = text && writeRow(text, &pattern->rows[i]);

        if(!ok)
            mtext_format(call->out, "Row %d of pattern %d, \"%s\", is not one: a note and a sfx (\"C-4 05\"), \"stop\", a command (\"V42\"), both (\"C-4 05 V42\"), or \"\".", i, id, text ? text : "");

        free(text);

        if(!ok)
            return false;
    }

    return true;
}

static bool writeTrack(Call* call, s32 item)
{
    const JDoc* json = call->json;
    const s32 id = jdoc_int(json, jdoc_member(json, item, "id"), -1), frames = jdoc_member(json, item, "frames");
    const s32 tempo = jdoc_int(json, jdoc_member(json, item, "tempo"), DEFAULT_TEMPO);
    const s32 speed = jdoc_int(json, jdoc_member(json, item, "speed"), DEFAULT_SPEED);
    const s32 rows = jdoc_int(json, jdoc_member(json, item, "rows"), MUSIC_PATTERN_ROWS);
    const s32 count = jdoc_size(json, frames);

    if(id < 0 || id >= MUSIC_TRACKS || jdoc_kind(json, frames) != JDocArray || count > MUSIC_FRAMES || tempo < 32 || tempo > 255 || speed < 1 || speed > 31 || rows < 1 || rows > MUSIC_PATTERN_ROWS)
        return fail(call, "A track is {\"id\": 0 to 7, \"tempo\": 32 to 255, \"speed\": 1 to 31, \"rows\": 1 to 64, \"frames\": up to 16 lists of the 4 patterns that play together}.");

    tic_track* track = &call->tools->tic->cart.bank0.music.tracks.data[id];
    memset(track, 0, sizeof *track);
    track->tempo = (s8)(tempo - DEFAULT_TEMPO);
    track->speed = (s8)(speed - DEFAULT_SPEED);
    track->rows = (u8)(MUSIC_PATTERN_ROWS - rows);

    for(s32 frame = 0; frame < count; frame++)
        for(s32 channel = 0; channel < TIC_SOUND_CHANNELS; channel++)
        {
            const s32 pattern = jdoc_int(json, jdoc_item(json, jdoc_item(json, frames, frame), channel), 0);

            if(pattern < 0 || pattern > MUSIC_PATTERNS)
                return fail(call, "The patterns of a frame are 1 to 60, and 0 for a channel with none.");

            tic_tool_set_pattern_id(track, frame, channel, pattern);
        }

    return true;
}

static bool soundWrite(Call* call)
{
    static const struct
    {
        const char* name;
        bool (*write)(Call*, s32);
    } Kinds[] = {
        {"waves", writeWave},
        {"sfx", writeSample},
        {"patterns", writePattern},
        {"tracks", writeTrack},
    };

    if(!openCart(call))
        return false;

    s32 written = 0;

    for(s32 k = 0; k < COUNT_OF(Kinds); k++)
    {
        const s32 list = argument(call, Kinds[k].name);

        for(s32 i = 0; i < jdoc_size(call->json, list); i++, written++)
            if(!Kinds[k].write(call, jdoc_item(call->json, list, i)))
                return false;
    }

    if(!written)
        return fail(call, "Nothing to write: give `waves`, `sfx`, `patterns` or `tracks`, as sound_read shows them.");

    if(!saveCart(call))
        return false;

    mtext_add(call->out, "Saved. run plays no sound to you: a person has to hear it.");
    return true;
}

// --- Running ------------------------------------------------------------------

static s32 keyNamed(const char* name)
{
    static const struct
    {
        const char* name;
        const char* key;
    } Others[] = {{"ENTER", "RETURN"}, {"ESCAPE", "ESC"}, {"CONTROL", "CTRL"}, {"DEL", "DELETE"}};

    char upper[16];
    s32 size = 0;

    for(; name[size] && size < (s32)sizeof upper - 1; size++)
        upper[size] = (char)toupper((u8)name[size]);

    upper[size] = '\0';

    const char* key = upper;

    for(s32 i = 0; i < COUNT_OF(Others); i++)
        if(strcmp(upper, Others[i].name) == 0)
            key = Others[i].key;

    for(s32 i = 0; i < HELP_KEYS; i++)
        if(strcmp(HelpKeys[i].key, key) == 0)
            return HelpKeys[i].code;

    return 0;
}

static s32 buttonNamed(const char* name)
{
    static const char* const Buttons[] = {"up", "down", "left", "right", "a", "b", "x", "y"};

    for(s32 i = 0; i < COUNT_OF(Buttons); i++)
        if(strcmp(name, Buttons[i]) == 0)
            return i;

    return -1;
}

static bool readHeld(Call* call, s32 item, PlayInput* input)
{
    const JDoc* json = call->json;
    const s32 player = jdoc_int(json, jdoc_member(json, item, "player"), 1);
    const s32 buttons = jdoc_member(json, item, "buttons"), keys = jdoc_member(json, item, "keys"), mouse = jdoc_member(json, item, "mouse");

    input->from = jdoc_int(json, jdoc_member(json, item, "from"), 1);
    input->to = jdoc_int(json, jdoc_member(json, item, "to"), input->from);

    if(player < 1 || player > (s32)TIC_GAMEPADS)
        return fail(call, "`player` is 1 to 4.");

    for(s32 i = 0; i < jdoc_size(json, buttons); i++)
    {
        char* name = jdoc_string(json, jdoc_item(json, buttons, i));
        const s32 button = name ? buttonNamed(name) : -1;
        free(name);

        if(button < 0)
            return fail(call, "The buttons are up, down, left, right, a, b, x and y.");

        input->gamepads |= 1u << (button + (player - 1) * TIC_BUTTONS);
    }

    if(jdoc_size(json, keys) > PLAY_KEYS)
        return fail(call, "A cart sees four keys at a time.");

    for(s32 i = 0; i < jdoc_size(json, keys); i++)
    {
        char* name = jdoc_string(json, jdoc_item(json, keys, i));
        const s32 key = name ? keyNamed(name) : 0;

        if(!key)
            mtext_format(call->out, "There is no key \"%s\". `help` with \"keys\" lists them.", name ? name : "");

        free(name);

        if(!key)
            return false;

        input->keys[i] = (u8)key;
    }

    if(jdoc_kind(json, mouse) == JDocObject)
    {
        const s32 x = jdoc_int(json, jdoc_member(json, mouse, "x"), TIC80_WIDTH / 2), y = jdoc_int(json, jdoc_member(json, mouse, "y"), TIC80_HEIGHT / 2);

        input->mouse = true;
        // as a window says it, with the border
        input->pointer.x = (u8)CLAMP(x + TIC80_MARGIN_LEFT, 0, TIC80_FULLWIDTH - 1);
        input->pointer.y = (u8)CLAMP(y + TIC80_MARGIN_TOP, 0, TIC80_FULLHEIGHT - 1);
        input->pointer.left = jdoc_true(json, jdoc_member(json, mouse, "left"));
        input->pointer.middle = jdoc_true(json, jdoc_member(json, mouse, "middle"));
        input->pointer.right = jdoc_true(json, jdoc_member(json, mouse, "right"));
    }

    return true;
}

static bool readRequest(Call* call, PlayRequest* request)
{
    const JDoc* json = call->json;
    const s32 shots = argument(call, "shots"), input = argument(call, "input");

    request->frames = number(call, "frames", 60);
    request->scale = number(call, "scale", 2);

    if(request->frames < 1 || request->frames > PLAY_FRAMES)
        return fail(call, "`frames` is 1 to 3600, a minute of the game.");

    if(request->scale < 1 || request->scale > 4)
        return fail(call, "`scale` is 1 to 4.");

    if(jdoc_size(json, shots) > PLAY_SHOTS)
        return fail(call, "`shots` takes 6 frames at most.");

    if(jdoc_size(json, input) > PLAY_INPUTS)
        return fail(call, "`input` takes 256 items at most.");

    if(jdoc_kind(json, shots) == JDocArray)
        for(s32 i = 0; i < jdoc_size(json, shots); i++)
            request->shots[request->shotsCount++] = jdoc_int(json, jdoc_item(json, shots, i), 0);
    else
        request->shots[request->shotsCount++] = request->frames;

    for(s32 i = 0; i < jdoc_size(json, input); i++)
        if(!readHeld(call, jdoc_item(json, input, i), &request->inputs[request->inputsCount++]))
            return false;

    return true;
}

// C or Rust becomes a module before it runs, and the cart keeps it, as in the studio.
static bool compileCart(Call* call)
{
    Tools* tools = call->tools;
    const tic_cartridge* cart = &tools->tic->cart;
    static char output[4096];

    if(!ccompile_needed(cart, scriptOf(tools), false))
        return true;

    if(!ccompile_run(&tools->tic->cart, scriptOf(tools), false, output, sizeof output))
    {
        mtext_format(call->out, "The %s did not compile. The lines count through the whole cart, \"cart:12\".\n%s", ccompile_name(ccompile_language(cart, scriptOf(tools))), output);
        return false;
    }

    return writeCart(tools, false) == CartWritten || fail(call, "The compiled cart could not be written.");
}

// The file and the line of it that a line of the cart is.
static void tellPlace(Call* call, s32 line)
{
    CartFile files[CARTFILES_MAX];
    const s32 count = cartfiles_list(codeOf(call->tools), scriptOf(call->tools), files, CARTFILES_MAX);
    s32 at = 0;

    for(s32 i = 0; i < count; i++)
        if(line - 1 >= files[i].firstLine)
            at = i;

    mtext_format(call->out, " in %s, line %d", files[at].name, line - files[at].firstLine);

    if(count > 1)
        mtext_add(call->out, " (below, the lines count through the whole cart)");
}

static void tellResult(Call* call, const PlayResult* result, const PlayRequest* request)
{
    MText* out = call->out;

    if(result->error.size)
    {
        mtext_format(out, "It stopped at frame %d of %d with an error", result->frame, request->frames);

        if(result->line > 0)
            tellPlace(call, result->line);

        mtext_format(out, ":\n%s\n", mtext_string(&result->error));
    }
    else if(result->late)
        mtext_format(out, "It was stopped at frame %d of %d: the %d seconds it had were over. It runs slower than a game does, or the machine is busy.\n", result->frame, request->frames, PLAY_SECONDS);
    else if(result->ended)
        mtext_format(out, "It called exit() at frame %d.\n", result->frame);
    else
        mtext_format(out, "It ran %d frames with no error.\n", result->frame);

    // a frame that was stopped says nothing of the clock
    if(result->clock && !result->late)
    {
        if(result->clockWorst)
            mtext_format(out, "Clock: at most %d%% of a frame, at frame %d", result->clockWorst, result->clockFrame);
        else
            mtext_add(out, "Clock: less than 1% of every frame");

        if(result->clockSkipped)
            mtext_format(out, "; %d TICs were skipped to pay for what went over", result->clockSkipped);

        mtext_add(out, ".\n");
    }

    if(result->traceLines)
        mtext_format(out, "\ntrace:\n%s", mtext_string(&result->trace));

    if(result->shotsCount)
        mtext_add(out, result->shotsCount > 1 ? "\nThe pictures are of the frames" : "\nThe picture is of the frame");

    for(s32 i = 0; i < result->shotsCount; i++)
        mtext_format(out, "%s %d", i ? "," : "", result->shots[i].frame);

    if(result->shotsCount)
        mtext_format(out, ", at %d times the 240 by 136 of the screen.", request->scale);
}

static bool run(Call* call)
{
    Tools* tools = call->tools;
    static PlayRequest request;

    memset(&request, 0, sizeof request);

    if(tools->stuck && play_over(tools->stuck))
    {
        play_free(tools->stuck);
        tools->stuck = NULL;
    }

    if(tools->stuck)
        return fail(call, "A cart that ran before is still in a loop with no end, and no other can run until this server starts again: ask the person to reconnect it. The other tools work.");

    if(!openCart(call) || !readRequest(call, &request) || !compileCart(call))
        return false;

    Play* play = play_run(&tools->tic->cart, &request, PLAY_SECONDS);

    if(!play)
        return fail(call, "The cart could not run: no memory.");

    if(!play_over(play))
    {
        tools->stuck = play;
        return fail(call, "The cart is in a loop with no end, and it cannot be stopped from outside in this language. Look for a loop whose condition never changes. To run again, this server has to start again: ask the person to reconnect it.");
    }

    const PlayResult* result = play_result(play);
    tellResult(call, result, &request);

    for(s32 i = 0; i < result->shotsCount; i++)
    {
        mtext_add(call->pictures, ",{\"type\":\"image\",\"mimeType\":\"image/png\",\"data\":\"");
        mtext_base64(call->pictures, result->shots[i].png, (size_t)result->shots[i].size);
        mtext_add(call->pictures, "\"}");
    }

    const bool ok = !result->error.size;
    play_free(play);
    return ok;
}

// --- Checking -----------------------------------------------------------------

static void pauseFor(s32 ms)
{
    Lock lock;
    Signal signal;
    lockInit(&lock, &signal);
    lockTake(&lock);
    signalWaitFor(&signal, &lock, ms);
    lockGive(&lock);
    lockFree(&lock, &signal);
}

static bool tellProblems(Call* call, const TypeckResult* result)
{
    if(result->state == TypeckFailed)
    {
        mtext_format(call->out, "The checker failed: %s", result->failure);
        return false;
    }

    for(s32 i = 0; i < result->count; i++)
    {
        const TypeckProblem* problem = &result->problems[i];
        mtext_format(call->out, "%s:%d:%d: %s: %s\n", problem->file, problem->line, problem->column, problem->error ? "error" : "warning", problem->message);
    }

    if(!result->count)
        mtext_add(call->out, "No problems found.");

    return true;
}

static bool checkTypescript(Call* call, const TypeckFile* files, s32 count, const char* levels)
{
    Tools* tools = call->tools;
    char path[TYPECK_PATH];

    if(!typeck_supported() || !typeck_find(tools->app, path, sizeof path))
        return fail(call, "The TypeScript compiler is not there to check with: the person types `install typescript` once in the console of Ticotico. Without it, run shows the errors a cart has while it runs.");

    if(!tools->typeck)
        tools->typeck = typeck_new(path);

    if(!tools->typeck)
        return fail(call, "The checker did not start.");

    TypeckResult result;
    typeck_take(tools->typeck, &result);
    const u32 before = result.generation;

    typeck_request(tools->typeck, files, count, levels);

    for(s32 waited = 0; waited < CHECK_MS; waited += 20)
    {
        typeck_take(tools->typeck, &result);

        if(result.generation != before || result.state == TypeckFailed || result.state == TypeckMissing)
            return tellProblems(call, &result);

        pauseFor(20);
    }

    return fail(call, "The checker did not answer in a minute.");
}

static bool checkLua(Call* call, const TypeckFile* files, s32 count, const char* levels, const char* version)
{
    Tools* tools = call->tools;
    char path[TYPECK_PATH];

    if(!lsp_supported() || !lsp_find(tools->app, path, sizeof path))
        return fail(call, "LuaLS is not there to check with: the person unpacks its release in the Ticotico folder, as luals/, or puts lua-language-server on the PATH. Without it, run shows the errors a cart has while it runs.");

    if(!tools->luals)
        tools->luals = lsp_new(path, NULL, "lua");

    if(!tools->luals)
        return fail(call, "LuaLS did not start.");

    TypeckResult result;

    // what it said of the cart before goes
    lsp_forget(tools->luals);
    lsp_request(tools->luals, files, count, levels, version);
    lsp_take(tools->luals, NULL, &result);

    u32 generation = result.generation;
    s32 quiet = 0;
    bool spoke = false;

    for(s32 waited = 0; waited < CHECK_MS && quiet < (spoke ? LUALS_SETTLE_MS : LUALS_SILENCE_MS); waited += 50, quiet += 50)
    {
        lsp_take(tools->luals, NULL, &result);

        if(result.state == TypeckFailed)
            break;

        if(result.generation != generation)
        {
            generation = result.generation;
            spoke = spoke || result.state == TypeckIdle;
            quiet = 0;
        }

        pauseFor(50);
    }

    return tellProblems(call, &result);
}

static bool check(Call* call)
{
    if(!openCart(call))
        return false;

    Tools* tools = call->tools;
    const tic_script* script = scriptOf(tools);

    if(strcmp(script->name, "c") == 0 || strcmp(script->name, "rust") == 0)
    {
        if(!compileCart(call))
            return false;

        mtext_format(call->out, "The %s compiles.", ccompile_name(ccompile_language(&tools->tic->cart, script)));
        return true;
    }

    const bool typescript = strcmp(script->name, "ts") == 0;
    const bool lua55 = strcmp(script->name, "lua55") == 0;

    if(!typescript && !lua55 && strcmp(script->name, "lua") != 0)
    {
        mtext_format(call->out, "There is no checker for %s: run shows the errors a cart has while it runs.", script->name);
        return false;
    }

    CartFile list[CARTFILES_MAX];
    TypeckFile files[TYPECK_FILES];
    const s32 total = cartfiles_list(codeOf(tools), script, list, CARTFILES_MAX);
    s32 count = 0;

    for(s32 i = 0; i < total && count < TYPECK_FILES; i++)
    {
        const size_t size = (size_t)(list[i].end - list[i].start);
        char* text = list[i].script == script ? calloc(1, size + 1) : NULL;

        if(!text)
            continue;

        memcpy(text, codeOf(tools) + list[i].start, size);
        files[count++] = (TypeckFile){list[i].name, text};
    }

    char levels[TYPECK_MESSAGE];
    typeck_levels(count ? files[0].text : NULL, levels, sizeof levels);

    const bool done = typescript ? checkTypescript(call, files, count, levels) : checkLua(call, files, count, levels, lua55 ? "Lua 5.5" : "Lua 5.3");

    for(s32 i = 0; i < count; i++)
        free((void*)files[i].text);

    return done;
}

// --- Help ---------------------------------------------------------------------

static const struct
{
    const char* name;
    const char* def;
    const char* help;
} Functions[] = {
#define FUNCTION_DEF(name, def, help, ...) {#name, def, help},
    TIC_CALLBACK_LIST(FUNCTION_DEF)
        TIC_API_LIST(FUNCTION_DEF)
#undef FUNCTION_DEF
};

static bool help(Call* call)
{
    char* topic = jdoc_string(call->json, argument(call, "topic"));
    const char* name = topic ? topic : "";
    bool found = false;

    for(s32 i = 0; i < COUNT_OF(Functions); i++)
        if(strcmp(Functions[i].name, name) == 0)
        {
            mtext_format(call->out, "%s\n\n%s", Functions[i].def, Functions[i].help);
            found = true;
        }

    for(s32 i = 0; i < HELP_PAGES; i++)
        if(strcmp(HelpPages[i].name, name) == 0)
        {
            mtext_add(call->out, HelpPages[i].text);
            found = true;
        }

    if(strcmp(name, "keys") == 0)
    {
        for(s32 i = 0; i < HELP_KEYS; i++)
            mtext_format(call->out, "%s%d %s", i ? ", " : "", HelpKeys[i].code, HelpKeys[i].key);

        found = true;
    }

    const bool named = *name;
    free(topic);

    if(found)
        return true;

    if(named)
        mtext_add(call->out, "There is no such topic. ");

    mtext_add(call->out, "Topics: ");

    for(s32 i = 0; i < HELP_PAGES; i++)
        mtext_format(call->out, "\"%s\" (%s), ", HelpPages[i].name, HelpPages[i].about);

    mtext_add(call->out, "\"keys\" (their numbers for key()), and each function of the API by its name:\n");

    for(s32 i = 0; i < COUNT_OF(Functions); i++)
        mtext_format(call->out, "%s\n", Functions[i].def);

    return !named;
}

// --- The list -----------------------------------------------------------------

#define CART_FIELD             "'cart':{'type':'string','description':'Path of the cart in the folder, like game.tico'}"
#define FILE_FIELD             "'file':{'type':'string','description':'Name of the file in the cart, like enemy.lua. The main file when left out.'}"
#define INT_FIELD(name, about) "'" name "':{'type':'integer','description':'" about "'}"

// The schemas are JSON with ' for ", so they can be read here.
static const struct Tool
{
    const char* name;
    const char* title;
    const char* about;
    const char* properties;
    const char* required;
    bool reads;    // changes nothing
    bool destroys; // takes away what was there
    bool (*call)(Call*);
} List[] = {
    {"cart_list", "List the carts", "The carts in the folder and in the folders inside it.", "", "", true, false, cartList},
    {"cart_new", "Make a cart",
     "Makes a cart from the starting one of its language, with a small sprite that walks, or an empty one. Languages: lua, ts, js, c, rust and others.",
     CART_FIELD ",'language':{'type':'string','description':'lua when left out'},"
                "'title':{'type':'string'},'author':{'type':'string'},'description':{'type':'string','description':'One line about the game'},"
                "'empty':{'type':'boolean','description':'Only the comment lines at the top, with no code and no drawings'}",
     "'cart'", false, false, cartNew},
    {"cart_info", "See what a cart has", "Its language, files, palette, and which tiles, sprites, sounds and part of the map are in use.", CART_FIELD, "'cart'", true, false, cartInfo},
    {"cart_undo", "Undo the last save", "Puts a cart back as it was before the last save made by these tools. Call it again to go further back.", CART_FIELD, "'cart'", false, true, cartUndo},
    {"file_read", "Read a file of a cart", "The code or text of one file of the cart.",
     CART_FIELD "," FILE_FIELD "," INT_FIELD("from", "First line, from 1") "," INT_FIELD("lines", "How many lines, 400 when left out"), "'cart'", true, false, fileRead},
    {"file_write", "Write a file of a cart",
     "Writes one whole file of the cart, a new one or in place of the one there. The main file keeps its first comment lines, title to clock: the script line tells the language.",
     CART_FIELD "," FILE_FIELD ",'text':{'type':'string'}", "'cart','text'", false, true, fileWrite},
    {"file_edit", "Change part of a file", "Finds a text in a file of the cart and puts another in its place.",
     CART_FIELD "," FILE_FIELD ",'old':{'type':'string','description':'As it is in the file, and only once in it'},'new':{'type':'string'},"
                "'all':{'type':'boolean','description':'Every place it is in'}",
     "'cart','old','new'", false, true, fileEdit},
    {"file_delete", "Take a file out of a cart", "Takes out a file of the cart that is not the main one.",
     CART_FIELD ",'file':{'type':'string'}", "'cart','file'", false, true, fileDelete},
    {"sprite_read", "See a sprite", "The pixels of a tile or a block of them, as digits and as a picture.",
     CART_FIELD "," INT_FIELD("id", "First tile, 0 to 511: 256 and on are the sprites") "," INT_FIELD("w", "Tiles across, 1 when left out") "," INT_FIELD("h", "Tiles down, 1 when left out"), "'cart','id'", true, false, spriteRead},
    {"sprite_write", "Draw a sprite",
     "Draws a tile or a block of them. Tiles 0 to 255 are for the map, 256 to 511 for sprites, and spr() takes any. A sheet has 16 tiles a line, so the tile below 256 is 272.",
     CART_FIELD "," INT_FIELD("id", "First tile, 0 to 511") ",'rows':{'type':'array','items':{'type':'string'},'description':'Lines of pixels, a digit from 0 to f for each, or . to leave it. The size is a multiple of 8 both ways.'}," INT_FIELD("flags", "A number from 0 to 255 for fget(), for each tile"),
     "'cart','id'", false, true, spriteWrite},
    {"map_read", "Read the map", "The tiles of a part of the map, which is 240 by 136 cells. A screen is 30 by 17.",
     CART_FIELD "," INT_FIELD("x", "0 when left out") "," INT_FIELD("y", "0 when left out") "," INT_FIELD("w", "30 when left out") "," INT_FIELD("h", "17 when left out"), "'cart'", true, false, mapRead},
    {"map_write", "Draw on the map", "Puts tiles on the map. With w and h, the lines repeat to fill that size, so one tile fills a floor.",
     CART_FIELD "," INT_FIELD("x", "Left cell") "," INT_FIELD("y", "Top cell") ",'rows':{'type':'array','items':{'type':'string'},'description':'Lines of tiles, as 1 2 3 with spaces, and . for a cell to leave'}," INT_FIELD("w", "Cells across to fill") "," INT_FIELD("h", "Cells down to fill"),
     "'cart','x','y','rows'", false, true, mapWrite},
    {"palette_write", "Change the palette", "Changes colours of the 16 of the cart. cart_info shows them.",
     CART_FIELD ",'colors':{'type':'array','items':{'type':'string'},'description':'Like #ff8800'}," INT_FIELD("first", "The colour the list starts at, 0 when left out") ",'overlay':{'type':'boolean','description':'The palette of vbank(1)'}", "'cart','colors'", false, true, paletteWrite},
    {"sound_read", "Read the sounds", "The waves, sound effects and music of the cart, as sound_write takes them.", CART_FIELD, "'cart'", true, false, soundRead},
    {"sound_write", "Write sounds",
     "Writes sounds, each in place of the one with its id. A sfx has lists of a value a tick, up to 30, and the last value goes on: end the volume with 0 for a sound that ends. sfx(id) and music(track) play them.",
     CART_FIELD ",'waves':{'type':'array','items':{'type':'object','properties':{" INT_FIELD("id", "0 to 15") ",'values':{'type':'string','description':'32 digits from 0 to f, the shape of the wave'}}}},"
                                                                                                              "'sfx':{'type':'array','items':{'type':'object','properties':{" INT_FIELD("id", "0 to 63") ",'note':{'type':'string','description':'C-4, F#3'}," INT_FIELD("speed", "-4 to 3, 0 for a value a tick") ","
                                                                                                                                                                                                                                                                                                                   "'volume':{'type':'array','items':{'type':'integer'},'description':'0 to 15, 15 the loudest'},'wave':{'type':'array','items':{'type':'integer'},'description':'0 to 15, a wave of the cart'},"
                                                                                                                                                                                                                                                                                                                   "'arpeggio':{'type':'array','items':{'type':'integer'},'description':'0 to 15 semitones up'},'pitch':{'type':'array','items':{'type':'integer'},'description':'-8 to 7, a slide'},"
                                                                                                                                                                                                                                                                                                                   "'pitch16x':{'type':'boolean','description':'The pitch counts 16 times more'},'down':{'type':'boolean','description':'The arpeggio goes down'},"
                                                                                                                                                                                                                                                                                                                   "'loops':{'type':'object','description':'volume, wave, arpeggio, pitch: each [start, size]'}}}},"
                                                                                                                                                                                                                                                                                                                   "'patterns':{'type':'array','items':{'type':'object','properties':{" INT_FIELD("id", "1 to 60") ",'rows':{'type':'array','items':{'type':'string'},'description':'Up to 64: C-4 05 is a note and its sfx, stop ends it, C-4 05 V42 adds a command, and an empty text goes on'}}}},"
                                                                                                                                                                                                                                                                                                                                                                                                                   "'tracks':{'type':'array','items':{'type':'object','properties':{" INT_FIELD("id", "0 to 7") "," INT_FIELD("tempo", "150 when left out") "," INT_FIELD("speed", "6 when left out") "," INT_FIELD("rows", "64 when left out") ",'frames':{'type':'array','items':{'type':'array','items':{'type':'integer'}},'description':'Up to 16, each with the patterns of the 4 channels, 0 for none'}}}}",
     "'cart'", false, true, soundWrite},
    {"run", "Run a cart and see it",
     "Runs the cart from its start, with no window, and gives pictures of the screen, what it traced, the error with its file and line, and how much of the clock it used. Nothing is kept from one run to another. The first frame is 1, and a second has 60.",
     CART_FIELD "," INT_FIELD("frames", "How many, up to 3600; 60 when left out") ",'shots':{'type':'array','items':{'type':'integer'},'description':'Frames to take a picture of, up to 6. The last one when left out, none with an empty list.'},"
                                                                                  "'input':{'type':'array','description':'What is held, and in which frames','items':{'type':'object','properties':{" INT_FIELD("from", "First frame") "," INT_FIELD("to", "Last frame, from when left out") ","
                                                                                                                                                                                                                                                                                             "'buttons':{'type':'array','items':{'type':'string'},'description':'up, down, left, right, a, b, x, y'}," INT_FIELD("player", "1 to 4, 1 when left out") ","
                                                                                                                                                                                                                                                                                                                                                                                                                                                      "'keys':{'type':'array','items':{'type':'string'},'description':'Of the keyboard: space, enter, a, f1'},"
                                                                                                                                                                                                                                                                                                                                                                                                                                                      "'mouse':{'type':'object','properties':{'x':{'type':'integer'},'y':{'type':'integer'},'left':{'type':'boolean'},'middle':{'type':'boolean'},'right':{'type':'boolean'}}}}}}," INT_FIELD("scale", "Size of the pictures, 1 to 4; 2 when left out"),
     "'cart'", false, false, run},
    {"check", "Check the code", "Looks for problems without running: types in TypeScript, LuaLS in Lua, the compiler in C and Rust.", CART_FIELD, "'cart'", false, false, check},
    {"help", "Read the help", "The functions of the API, one by its name, or a topic, such as files, c, vpu or keys. All the names when left out.", "'topic':{'type':'string'}", "", true, false, help},
};

s32 tools_count(void)
{
    return COUNT_OF(List);
}

static void addSchema(MText* out, const char* schema)
{
    for(const char* c = schema; *c; c++)
        mtext_put(out, *c == '\'' ? "\"" : c, 1);
}

void tools_describe(s32 index, MText* out)
{
    const struct Tool* tool = &List[index];

    mtext_format(out, "{\"name\":\"%s\",\"title\":\"%s\",\"description\":", tool->name, tool->title);
    mtext_json(out, tool->about);
    mtext_add(out, ",\"inputSchema\":{\"type\":\"object\",\"properties\":{");
    addSchema(out, tool->properties);
    mtext_add(out, "}");

    if(*tool->required)
    {
        mtext_add(out, ",\"required\":[");
        addSchema(out, tool->required);
        mtext_add(out, "]");
    }

    mtext_format(out, "},\"annotations\":{\"readOnlyHint\":%s,\"destructiveHint\":%s,\"openWorldHint\":false}}", tool->reads ? "true" : "false", tool->destroys ? "true" : "false");
}

s32 tools_find(const char* name)
{
    for(s32 i = 0; i < COUNT_OF(List); i++)
        if(strcmp(List[i].name, name) == 0)
            return i;

    return -1;
}

bool tools_call(Tools* tools, s32 index, const JDoc* json, s32 args, Answer* answer)
{
    Call call = {tools, json, args, &answer->text, &answer->pictures};

    return List[index].call(&call);
}
