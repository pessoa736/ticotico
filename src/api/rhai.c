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

// Rhai, a script language in Rust with an interpreter of its own. Its half is
// rhai/src/lib.rs, a static library: the values that cross are in the structs
// below, which are the same there.

#define _GNU_SOURCE // pthread_getattr_np

#include "core/core.h"

#include "tools.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__TIC_WINDOWS__)
#include <windows.h>
#elif defined(__TIC_LINUX__) || defined(__TIC_MACOSX__)
#include <pthread.h>
#endif

extern bool parse_note(const char* noteStr, s32* note, s32* octave);

typedef enum
{
    rhai_nil,
    rhai_bool,
    rhai_int,
    rhai_float,
    rhai_text,
    rhai_list,
    rhai_vector,
    rhai_function,
} rhai_kind;

typedef struct rhai_value
{
    s32 kind;                      // rhai_kind
    s32 count;                     // of a list C gives
    s64 integer;                   // of a bool, a whole number and a number
    double number;                 // the same ones
    const char* text;              // of a text
    const struct rhai_value* list; // C's own list
    const void* item;              // a list or a function of Rhai
    tic_vpu_batch batch;           // of a vector
} rhai_value;

typedef struct
{
    s32 argc;
    const rhai_value* args;
    rhai_value ret;
    const char* error;
    const void* context;
} rhai_call;

typedef struct
{
    const char* name;
    s32 min;
    s32 max;
    s32 points; // the x and y pairs a vector can be
    u32 texts;  // a bit for each argument wanted as text, whatever it is
} rhai_api;

typedef struct
{
    void* data;
    const rhai_api* functions;
    s32 count;
    bool clocked;

    bool (*call)(void* data, s32 index, rhai_call* call);
    bool (*progress)(void* data, u64 operations);
    size_t (*stack)(void* data, size_t address);
    void (*trace)(void* data, const char* text);
    const char* (*script)(void* data, const char* name);
    const char* (*read)(void* data, const char* name, s32* size);
    const char* (*foreign)(void* data, const char* name, const char** error);
    bool (*foreignCall)(void* data, const char* file, const char* name, rhai_call* call);

    bool (*vectorNew)(void* data, s32 count, s32 dim, tic_vpu_batch* batch);
    void (*vectorFree)(void* data, const tic_vpu_batch* batch);
    float* (*vectorData)(void* data, const tic_vpu_batch* batch);
    bool (*vectorRun)(void* data, s32 what, s32 op, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b, float k);
} rhai_host;

typedef enum
{
    rhai_missing,
    rhai_done,
    rhai_failed,
} rhai_outcome;

typedef struct rhai_machine rhai_machine;

extern rhai_machine* tic80rhai_new(const rhai_host* host);
extern void tic80rhai_free(rhai_machine* machine);
extern const char* tic80rhai_run(const rhai_machine* machine, const char* code);
extern s32 tic80rhai_call(const rhai_machine* machine, const char* name, const rhai_value* args, s32 argc, rhai_value* ret);
extern bool tic80rhai_has(const rhai_machine* machine, const char* name);
extern rhai_value tic80rhai_item(const void* item, s32 index);
extern s32 tic80rhai_invoke(const rhai_machine* machine, const void* context, const void* item, const s32* args, s32 argc, rhai_value* ret, s32 count);

enum
{
#define API_ID_DEF(name, ...) Api_##name,
    TIC_API_LIST(API_ID_DEF)
#undef API_ID_DEF

        ApiCount,
    ApiArgs = 24,
    MouseValues = 7,
};

typedef struct
{
    tic_core* core;
    rhai_machine* machine;
    rhai_api functions[ApiCount];
    rhai_value mouse[MouseValues];
    char error[256];
    char* names; // of the last file in another language

    // the C stack of the thread this runs in
    size_t stackStart;
    size_t stackEnd;
} RhaiVm;

static RhaiVm* getVm(tic_mem* tic)
{
    return ((tic_core*)tic)->currentVM;
}

// The call of a console's function: its arguments, with the ones left out as
// nil, and where its answer goes.
typedef struct
{
    RhaiVm* vm;
    tic_core* core;
    tic_mem* tic;
    const char* name;
    const void* context;
    s32 argc;
    const rhai_value* args;
    rhai_value* ret;
    bool failed;
} ApiCall;

static void fail(ApiCall* call, const char* text)
{
    if(!call->failed)
        snprintf(call->vm->error, sizeof call->vm->error, "%s", text);

    call->failed = true;
}

static bool isNil(const ApiCall* call, s32 index)
{
    return index >= call->argc || call->args[index].kind == rhai_nil;
}

static rhai_value ofInteger(s64 value)
{
    return (rhai_value){.kind = rhai_int, .integer = value, .number = (double)value};
}

static rhai_value ofBool(bool value)
{
    return (rhai_value){.kind = rhai_bool, .integer = value, .number = value};
}

static rhai_value ofNumber(double value)
{
    return (rhai_value){.kind = rhai_float, .integer = (s64)value, .number = value};
}

static rhai_value getValue(ApiCall* call, s32 index)
{
    if(isNil(call, index))
        return (rhai_value){.kind = rhai_nil};

    const rhai_value* value = &call->args[index];

    switch(value->kind)
    {
        case rhai_bool:
        case rhai_int:
        case rhai_float: return *value;

        // "12" is a number for the console in every language, and "x" is 0
        case rhai_text: return ofNumber(strtod(value->text, NULL));
    }

    char text[128];
    snprintf(text, sizeof text, "%s takes a number as argument %d", call->name, index + 1);
    fail(call, text);

    return (rhai_value){.kind = rhai_nil};
}

static s32 getInteger2(ApiCall* call, s32 index, s32 defValue)
{
    return isNil(call, index) ? defValue : (s32)getValue(call, index).integer;
}

static s32 getInteger(ApiCall* call, s32 index)
{
    return getInteger2(call, index, 0);
}

static float getNumber2(ApiCall* call, s32 index, float defValue)
{
    return isNil(call, index) ? defValue : (float)getValue(call, index).number;
}

static float getNumber(ApiCall* call, s32 index)
{
    return getNumber2(call, index, 0);
}

static bool getBool(ApiCall* call, s32 index, bool defValue)
{
    return isNil(call, index) ? defValue : getValue(call, index).number != 0;
}

static const char* getText(const ApiCall* call, s32 index, const char* defValue)
{
    return isNil(call, index) || !call->args[index].text ? defValue : call->args[index].text;
}

static bool isList(const ApiCall* call, s32 index)
{
    return !isNil(call, index) && call->args[index].kind == rhai_list;
}

static s32 itemInteger(const rhai_value* list, s32 index, s32 defValue)
{
    const rhai_value item = tic80rhai_item(list->item, index);
    return item.kind == rhai_nil ? defValue : (s32)item.integer;
}

// The transparent colors: a list of them or one, and none without the argument.
static s32 getColors(ApiCall* call, s32 index, u8 colors[TIC_PALETTE_SIZE])
{
    if(isNil(call, index))
        return 0;

    if(!isList(call, index))
    {
        colors[0] = (u8)getInteger(call, index);
        return 1;
    }

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
        colors[i] = (u8)itemInteger(&call->args[index], i, -1);

    return TIC_PALETTE_SIZE;
}

static void rhai_print(ApiCall* call)
{
    if(!call->argc)
        return;

    const s32 size = call->core->api.print(call->tic, getText(call, 0, "()"), getInteger(call, 1), getInteger(call, 2),
                                           (u8)getInteger2(call, 3, TIC_DEFAULT_COLOR), getBool(call, 4, false),
                                           getInteger2(call, 5, 1), getBool(call, 6, false));

    *call->ret = ofInteger(size);
}

static void rhai_cls(ApiCall* call)
{
    call->core->api.cls(call->tic, (u8)getInteger2(call, 0, tic_color_black));
}

static void rhai_pix(ApiCall* call)
{
    const s32 x = getInteger(call, 0);
    const s32 y = getInteger(call, 1);

    if(isNil(call, 2))
        *call->ret = ofInteger(call->core->api.pix(call->tic, x, y, 0, true));
    else
        call->core->api.pix(call->tic, x, y, (u8)getInteger(call, 2), false);
}

static void rhai_line(ApiCall* call)
{
    call->core->api.line(call->tic, getNumber(call, 0), getNumber(call, 1), getNumber(call, 2), getNumber(call, 3), (u32)getInteger(call, 4));
}

static void rhai_rect(ApiCall* call)
{
    call->core->api.rect(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3), (u32)getInteger(call, 4));
}

static void rhai_rectb(ApiCall* call)
{
    call->core->api.rectb(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3), (u32)getInteger(call, 4));
}

static void rhai_rrect(ApiCall* call)
{
    call->core->api.rrect(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3),
                          (u32)getInteger(call, 4), getInteger2(call, 5, -1), getNumber2(call, 6, 2));
}

static void rhai_rrectb(ApiCall* call)
{
    call->core->api.rrectb(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3),
                           (u32)getInteger(call, 4), getInteger2(call, 5, -1), getNumber2(call, 6, 2));
}

static void rhai_spr(ApiCall* call)
{
    u8 colors[TIC_PALETTE_SIZE];
    const s32 count = getColors(call, 3, colors);

    call->core->api.spr(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2),
                        getInteger2(call, 7, 1), getInteger2(call, 8, 1), colors, (u8)count, getInteger2(call, 4, 1),
                        (tic_flip)getInteger2(call, 5, tic_no_flip), (tic_rotate)getInteger2(call, 6, tic_no_rotate));
}

static void rhai_btn(ApiCall* call)
{
    *call->ret = isNil(call, 0)
                     ? ofInteger(call->core->api.btn(call->tic, -1))
                     : ofBool(call->core->api.btn(call->tic, getInteger(call, 0) & 0x1f) != 0);
}

static void rhai_btnp(ApiCall* call)
{
    *call->ret = isNil(call, 0)
                     ? ofInteger(call->core->api.btnp(call->tic, -1, -1, -1))
                     : ofBool(call->core->api.btnp(call->tic, getInteger(call, 0) & 0x1f, getInteger2(call, 1, -1), getInteger2(call, 2, -1)) != 0);
}

static void rhai_btnr(ApiCall* call)
{
    *call->ret = isNil(call, 0)
                     ? ofInteger(call->core->api.btnr(call->tic, -1))
                     : ofBool(call->core->api.btnr(call->tic, getInteger(call, 0) & 0x1f) != 0);
}

// The key asked for, tic_key_unknown for any: false when there is no such one.
static bool getKey(ApiCall* call, tic_key* key)
{
    const s32 value = getInteger2(call, 0, tic_key_unknown);
    *key = (tic_key)value;
    return value >= 0 && value < tic_keys_count;
}

static void rhai_key(ApiCall* call)
{
    tic_key key;
    *call->ret = ofBool(getKey(call, &key) && call->core->api.key(call->tic, key));
}

static void rhai_keyr(ApiCall* call)
{
    tic_key key;
    *call->ret = ofBool(getKey(call, &key) && call->core->api.keyr(call->tic, key));
}

static void rhai_keyp(ApiCall* call)
{
    tic_key key;
    *call->ret = ofBool(getKey(call, &key) && call->core->api.keyp(call->tic, key, getInteger2(call, 1, -1), getInteger2(call, 2, -1)));
}

static void rhai_sfx(ApiCall* call)
{
    const s32 index = getInteger2(call, 0, -1);
    const s32 channel = getInteger2(call, 3, 0);
    s32 note = -1;
    s32 octave = -1;
    s32 speed = SFX_DEF_SPEED;

    if(index >= SFX_COUNT)
    {
        fail(call, "unknown sfx index");
        return;
    }

    if(channel < 0 || channel >= TIC_SOUND_CHANNELS)
    {
        fail(call, "unknown channel");
        return;
    }

    if(index >= 0)
    {
        const tic_sample* effect = call->tic->ram->sfx.samples.data + index;

        note = effect->note;
        octave = effect->octave;
        speed = effect->speed;

        if(!isNil(call, 1) && call->args[1].kind == rhai_text)
        {
            if(!parse_note(call->args[1].text, &note, &octave))
            {
                fail(call, "invalid note, should be like C#4");
                return;
            }
        }
        else if(!isNil(call, 1))
        {
            const s32 id = getInteger(call, 1);
            note = id % NOTES;
            octave = id / NOTES;
        }
    }

    s32 left, right;

    if(isList(call, 4))
    {
        left = itemInteger(&call->args[4], 0, MAX_VOLUME);
        right = itemInteger(&call->args[4], 1, left);
    }
    else
        left = right = getInteger2(call, 4, MAX_VOLUME);

    call->core->api.sfx(call->tic, index, note, octave, getInteger2(call, 2, -1), channel, left & 0xf, right & 0xf, getInteger2(call, 5, speed));
}

static void remapCallback(void* data, s32 x, s32 y, RemapResult* result)
{
    const ApiCall* call = data;
    rhai_value values[3];

    const s32 count = tic80rhai_invoke(call->vm->machine, call->context, call->args[8].item,
                                       (const s32[]){result->index, x, y}, 3, values, COUNT_OF(values));

    if(count > 0)
        result->index = (u8)values[0].integer;

    if(count > 1 && values[1].kind != rhai_nil)
        result->flip = (tic_flip)values[1].integer;

    if(count > 2 && values[2].kind != rhai_nil)
        result->rotate = (tic_rotate)values[2].integer;
}

static void rhai_map(ApiCall* call)
{
    u8 colors[TIC_PALETTE_SIZE];
    const s32 count = getColors(call, 6, colors);
    const bool remap = !isNil(call, 8) && call->args[8].kind == rhai_function;

    if(!remap && !isNil(call, 8))
    {
        fail(call, "map takes a function as argument 9, such as |tile, x, y| tile");
        return;
    }

    call->core->api.map(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger2(call, 2, TIC_MAP_SCREEN_WIDTH),
                        getInteger2(call, 3, TIC_MAP_SCREEN_HEIGHT), getInteger(call, 4), getInteger(call, 5), colors,
                        (u8)count, getInteger2(call, 7, 1), remap ? remapCallback : NULL, remap ? call : NULL);
}

static void rhai_mget(ApiCall* call)
{
    *call->ret = ofInteger(call->core->api.mget(call->tic, getInteger(call, 0), getInteger(call, 1)));
}

static void rhai_mset(ApiCall* call)
{
    call->core->api.mset(call->tic, getInteger(call, 0), getInteger(call, 1), (u8)getInteger(call, 2));
}

static void rhai_peek(ApiCall* call)
{
    *call->ret = ofInteger(call->core->api.peek(call->tic, getInteger(call, 0), getInteger2(call, 1, BITS_IN_BYTE)));
}

static void rhai_poke(ApiCall* call)
{
    call->core->api.poke(call->tic, getInteger(call, 0), (u8)getInteger(call, 1), getInteger2(call, 2, BITS_IN_BYTE));
}

#define PEEK_DEF(bits)                                                                       \
    static void rhai_peek##bits(ApiCall* call)                                               \
    {                                                                                        \
        *call->ret = ofInteger(call->core->api.peek##bits(call->tic, getInteger(call, 0)));  \
    }                                                                                        \
                                                                                             \
    static void rhai_poke##bits(ApiCall* call)                                               \
    {                                                                                        \
        call->core->api.poke##bits(call->tic, getInteger(call, 0), (u8)getInteger(call, 1)); \
    }

PEEK_DEF(1)
PEEK_DEF(2)
PEEK_DEF(4)

#undef PEEK_DEF

static void rhai_memcpy(ApiCall* call)
{
    call->core->api.memcpy(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2));
}

static void rhai_memset(ApiCall* call)
{
    call->core->api.memset(call->tic, getInteger(call, 0), (u8)getInteger(call, 1), getInteger(call, 2));
}

static void rhai_trace(ApiCall* call)
{
    call->core->api.trace(call->tic, getText(call, 0, "()"), (u8)getInteger2(call, 1, TIC_DEFAULT_COLOR));
}

static void rhai_pmem(ApiCall* call)
{
    const u32 index = (u32)getInteger(call, 0);

    if(index >= TIC_PERSISTENT_SIZE)
    {
        fail(call, "invalid persistent tic index");
        return;
    }

    *call->ret = ofInteger(call->core->api.pmem(call->tic, index, 0, false));

    if(!isNil(call, 1))
        call->core->api.pmem(call->tic, index, (u32)getInteger(call, 1), true);
}

static void rhai_time(ApiCall* call)
{
    *call->ret = ofNumber(call->core->api.time(call->tic));
}

static void rhai_tstamp(ApiCall* call)
{
    *call->ret = ofInteger(call->core->api.tstamp(call->tic));
}

static void rhai_exit(ApiCall* call)
{
    call->core->api.exit(call->tic);
}

static void rhai_font(ApiCall* call)
{
    const char* text = getText(call, 0, "()");
    u8 chromakey = (u8)getInteger(call, 3);
    const s32 scale = getInteger2(call, 7, 1);
    char* bytes = tic_tool_utf8_latin1(text);

    const s32 size = scale ? call->core->api.font(call->tic, bytes ? bytes : text, getInteger(call, 1), getInteger(call, 2),
                                                  &chromakey, 1, getInteger2(call, 4, TIC_SPRITESIZE), getInteger2(call, 5, TIC_SPRITESIZE),
                                                  getBool(call, 6, false), scale, getBool(call, 8, false))
                           : 0;

    free(bytes);
    *call->ret = ofInteger(size);
}

static void rhai_mouse(ApiCall* call)
{
    const tic80_mouse* mouse = &call->tic->ram->input.mouse;
    const tic_point pos = call->core->api.mouse(call->tic);
    rhai_value* list = call->vm->mouse;

    list[0] = ofInteger(pos.x);
    list[1] = ofInteger(pos.y);
    list[2] = ofBool(mouse->left != 0);
    list[3] = ofBool(mouse->middle != 0);
    list[4] = ofBool(mouse->right != 0);
    list[5] = ofInteger(mouse->scrollx);
    list[6] = ofInteger(mouse->scrolly);

    *call->ret = (rhai_value){.kind = rhai_list, .count = MouseValues, .list = list};
}

static void rhai_circ(ApiCall* call)
{
    call->core->api.circ(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), (u32)getInteger(call, 3));
}

static void rhai_circb(ApiCall* call)
{
    call->core->api.circb(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), (u32)getInteger(call, 3));
}

static void rhai_elli(ApiCall* call)
{
    call->core->api.elli(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3), (u32)getInteger(call, 4));
}

static void rhai_ellib(ApiCall* call)
{
    call->core->api.ellib(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger(call, 2), getInteger(call, 3), (u32)getInteger(call, 4));
}

static void rhai_paint(ApiCall* call)
{
    call->core->api.paint(call->tic, getInteger(call, 0), getInteger(call, 1), (u32)getInteger(call, 2), (u8)getInteger2(call, 3, -1));
}

static void rhai_tri(ApiCall* call)
{
    call->core->api.tri(call->tic, getNumber(call, 0), getNumber(call, 1), getNumber(call, 2), getNumber(call, 3),
                        getNumber(call, 4), getNumber(call, 5), (u32)getInteger(call, 6));
}

static void rhai_trib(ApiCall* call)
{
    call->core->api.trib(call->tic, getNumber(call, 0), getNumber(call, 1), getNumber(call, 2), getNumber(call, 3),
                         getNumber(call, 4), getNumber(call, 5), (u32)getInteger(call, 6));
}

static void rhai_ttri(ApiCall* call)
{
    u8 colors[TIC_PALETTE_SIZE];
    const s32 count = getColors(call, 13, colors);
    const bool depth = !isNil(call, 14) && !isNil(call, 15) && !isNil(call, 16);

    call->core->api.ttri(call->tic, getNumber(call, 0), getNumber(call, 1), getNumber(call, 2), getNumber(call, 3),
                         getNumber(call, 4), getNumber(call, 5), getNumber(call, 6), getNumber(call, 7), getNumber(call, 8),
                         getNumber(call, 9), getNumber(call, 10), getNumber(call, 11),
                         (tic_texture_src)getInteger2(call, 12, tic_tiles_texture), colors, count, getNumber(call, 14),
                         getNumber(call, 15), getNumber(call, 16), depth);
}

static void rhai_clip(ApiCall* call)
{
    call->core->api.clip(call->tic, getInteger(call, 0), getInteger(call, 1), getInteger2(call, 2, TIC80_WIDTH), getInteger2(call, 3, TIC80_HEIGHT));
}

static void rhai_music(ApiCall* call)
{
    const s32 track = getInteger2(call, 0, -1);

    if(track >= MUSIC_TRACKS)
    {
        fail(call, "invalid music track index");
        return;
    }

    call->core->api.music(call->tic, -1, 0, 0, false, false, -1, -1);

    if(track >= 0)
        call->core->api.music(call->tic, track, getInteger2(call, 1, -1), getInteger2(call, 2, -1), getBool(call, 3, true),
                              getBool(call, 4, false), getInteger2(call, 5, -1), getInteger2(call, 6, -1));
}

static void rhai_vbank(ApiCall* call)
{
    *call->ret = ofInteger(call->core->state.vbank.id);

    if(!isNil(call, 0))
        call->core->api.vbank(call->tic, getInteger(call, 0));
}

static void rhai_sync(ApiCall* call)
{
    const s32 bank = getInteger(call, 1);

    if(bank < 0 || bank >= TIC_BANKS)
    {
        fail(call, "sync() error, invalid bank");
        return;
    }

    call->core->api.sync(call->tic, (u32)getInteger(call, 0), bank, getBool(call, 2, false));
}

static void rhai_reset(ApiCall* call)
{
    call->core->state.initialized = false;
}

static void rhai_fget(ApiCall* call)
{
    *call->ret = ofBool(call->core->api.fget(call->tic, getInteger(call, 0), (u8)getInteger(call, 1)));
}

static void rhai_fset(ApiCall* call)
{
    call->core->api.fset(call->tic, getInteger(call, 0), (u8)getInteger(call, 1), getBool(call, 2, false));
}

static void rhai_menuset(ApiCall* call)
{
    call->core->api.menuset(call->tic, getInteger(call, 0), getText(call, 1, ""), getText(call, 2, ""),
                            getInteger2(call, 3, -1), getInteger2(call, 4, -1), getBool(call, 5, true));
}

static void rhai_menuget(ApiCall* call)
{
    *call->ret = ofInteger(call->core->api.menuget(call->tic, getInteger2(call, 0, -1)));
}

static void rhai_menudel(ApiCall* call)
{
    call->core->api.menudel(call->tic, getInteger2(call, 0, -1));
}

static void rhai_menuopen(ApiCall* call)
{
    call->core->api.menuopen(call->tic, getInteger2(call, 0, -1));
}

static void rhai_menuclose(ApiCall* call)
{
    call->core->api.menuclose(call->tic);
}

#define VQT_DEF(name)                                                                \
    static void rhai_##name(ApiCall* call)                                           \
    {                                                                                \
        *call->ret = ofNumber(call->core->api.name(call->tic, getInteger(call, 0))); \
    }

VQT_DEF(vqt)
VQT_DEF(vqts)
VQT_DEF(vqtr)
VQT_DEF(vqtrs)
VQT_DEF(vqtw)
VQT_DEF(vqtsw)
VQT_DEF(vqtrw)
VQT_DEF(vqtrsw)

#undef VQT_DEF

#define FFT_DEF(name)                                                                                          \
    static void rhai_##name(ApiCall* call)                                                                     \
    {                                                                                                          \
        *call->ret = ofNumber(call->core->api.name(call->tic, getInteger(call, 0), getInteger2(call, 1, -1))); \
    }

FFT_DEF(fft)
FFT_DEF(ffts)
FFT_DEF(fftr)
FFT_DEF(fftrs)

#undef FFT_DEF

static void (*const ApiCalls[])(ApiCall* call) = {
#define API_CALL_DEF(name, ...) rhai_##name,
    TIC_API_LIST(API_CALL_DEF)
#undef API_CALL_DEF
};

// The draw and map functions take a vector where they take x and y, and a
// batch of them to do it at each. A digit gives where each point's x is, once
// the points before it are numbers; a batch goes only where a function takes
// one point.
static const char* const Points[ApiCount] = {
    [Api_print] = "2",
    [Api_pix] = "1",
    [Api_line] = "13",
    [Api_rect] = "1",
    [Api_rectb] = "1",
    [Api_circ] = "1",
    [Api_circb] = "1",
    [Api_elli] = "1",
    [Api_ellib] = "1",
    [Api_mget] = "1",
    [Api_mset] = "1",
    [Api_clip] = "1",
    [Api_spr] = "2",
    [Api_font] = "2",
    [Api_map] = "15",
    [Api_tri] = "135",
    [Api_trib] = "135",
};

static const u32 Texts[ApiCount] = {
    [Api_print] = 1 << 0,
    [Api_trace] = 1 << 0,
    [Api_font] = 1 << 0,
    [Api_menuset] = 1 << 1 | 1 << 2,
};

// The ones that ask for less than their row of TIC_API_LIST says.
static const bool Bare[ApiCount] = {
    [Api_print] = true,
    [Api_btn] = true,
    [Api_btnp] = true,
    [Api_btnr] = true,
    [Api_vbank] = true,
};

static bool runApi(ApiCall* call, s32 index)
{
    const s32 min = call->vm->functions[index].min;

    // Rhai counts them too, but a point may be one argument for it
    if(call->argc < min)
    {
        char text[128];
        snprintf(text, sizeof text, "%s takes %d arguments at least", call->name, min);
        fail(call, text);
        return false;
    }

    ApiCalls[index](call);
    return !call->failed;
}

static void putPoint(rhai_value* args, s32 index, const float* data)
{
    args[index] = ofNumber(data[0]);
    args[index + 1] = ofNumber(data[1]);
}

static bool callApi(void* data, s32 index, rhai_call* from)
{
    RhaiVm* vm = data;
    tic_core* core = vm->core;

    ApiCall call = {
        .vm = vm,
        .core = core,
        .tic = (tic_mem*)core,
        .name = vm->functions[index].name,
        .context = from->context,
        .argc = from->argc,
        .args = from->args,
        .ret = &from->ret,
    };

    from->error = vm->error;

    bool vectors = false;

    for(s32 i = 0; i < call.argc; i++)
        vectors |= call.args[i].kind == rhai_vector;

    if(!vectors || !Points[index] || call.argc > ApiArgs / 2)
        return runApi(&call, index);

    rhai_value args[ApiArgs];
    memcpy(args, call.args, sizeof(rhai_value) * (size_t)call.argc);
    call.args = args;

    for(const char* at = Points[index]; *at; at++)
    {
        const s32 first = *at - '1';

        if(first >= call.argc || args[first].kind != rhai_vector)
            continue;

        const tic_vpu_batch batch = args[first].batch;

        if(batch.dim < 2)
        {
            fail(&call, "a point takes a vec of 2 or more");
            return false;
        }

        if(batch.count > 1 && at[1])
        {
            fail(&call, "a point takes a vec, not a batch of them");
            return false;
        }

        memmove(args + first + 2, args + first + 1, sizeof(rhai_value) * (size_t)(call.argc - first - 1));
        call.argc++;

        // the batch may move while the function runs: ask where it is again
        for(s32 i = 0; i < batch.count; i++)
        {
            putPoint(args, first, core->vpu.api.data(core, &batch) + (ptrdiff_t)i * batch.dim);

            if(batch.count > 1 && !runApi(&call, index))
                return false;
        }

        if(batch.count > 1)
        {
            from->ret = (rhai_value){.kind = rhai_nil};
            return true;
        }
    }

    return runApi(&call, index);
}

// The clock of old consoles (core.h). An operation of Rhai is a statement or a
// part of an expression, smaller than a Lua instruction: the same code takes
// from 0.3 to 1.3 of Lua's cycles for each, 0.6 in the middle (rhai-test).
static bool onProgress(void* data, u64 operations)
{
    tic_core* core = ((RhaiVm*)data)->core;
    core->clock.used += operations * 3 / 5;

    // a clock slows the cart down, it never stops it: only its host does
    return core->stop && *core->stop;
}

// Rhai calls itself in C for each function of the cart, and stops with an error
// before the stack ends. It grows down in every system this is built for.
static void findStack(size_t address, size_t* start, size_t* end)
{
    // what any system has, unless it says it has more
    *end = address;
    *start = address - 512 * 1024;

#if defined(__TIC_WINDOWS__)
    MEMORY_BASIC_INFORMATION info;

    if(VirtualQuery((const void*)address, &info, sizeof info))
        *start = (size_t)info.AllocationBase;
#elif defined(__TIC_MACOSX__)
    *end = (size_t)pthread_get_stackaddr_np(pthread_self());
    *start = *end - pthread_get_stacksize_np(pthread_self());
#elif defined(__TIC_LINUX__) && defined(__GLIBC__)
    pthread_attr_t attr;

    if(pthread_getattr_np(pthread_self(), &attr) == 0)
    {
        void* base;
        size_t size;

        if(pthread_attr_getstack(&attr, &base, &size) == 0)
        {
            *start = (size_t)base;
            *end = *start + size;
        }

        pthread_attr_destroy(&attr);
    }
#endif
}

static size_t stackLeft(void* data, size_t address)
{
    RhaiVm* vm = data;

    // asked again only in another thread, as it reads a file in Linux
    if(address <= vm->stackStart || address > vm->stackEnd)
        findStack(address, &vm->stackStart, &vm->stackEnd);

    return address - vm->stackStart;
}

static void onTrace(void* data, const char* text)
{
    tic_core* core = ((RhaiVm*)data)->core;
    core->api.trace((tic_mem*)core, text, TIC_DEFAULT_COLOR);
}

static const char* findScript(void* data, const char* name)
{
    tic_core* core = ((RhaiVm*)data)->core;
    const tic_cart_file* file = core->files.find((tic_mem*)core, name);

    return file && file->script == core->currentScript ? file->code : NULL;
}

static const char* readFile(void* data, const char* name, s32* size)
{
    tic_core* core = ((RhaiVm*)data)->core;
    return core->files.read((tic_mem*)core, name, size);
}

// Starts a file in another language: its functions, one name a line.
static const char* openForeign(void* data, const char* name, const char** error)
{
    RhaiVm* vm = data;
    tic_core* core = vm->core;
    const tic_cart_file* file = core->files.find((tic_mem*)core, name);

    *error = vm->error;

    if(!file)
        snprintf(vm->error, sizeof vm->error, "the cart has no file '%s'", name);
    else if(!file->script)
        snprintf(vm->error, sizeof vm->error, "'%s' is a data file: it is read with read_file, not run", name);
    else if(!file->script->call)
        snprintf(vm->error, sizeof vm->error, "'%s' is %s, which can't be called from another language", name, file->script->name);
    else if(!core->files.require((tic_mem*)core, name))
        snprintf(vm->error, sizeof vm->error, "can't start '%s'", name);
    else
    {
        s32 count = 0;
        const tic_outline_item* items = file->script->getOutline ? file->script->getOutline(file->code, &count) : NULL;
        size_t size = 1;

        for(s32 i = 0; i < count; i++)
            size += (size_t)items[i].size + 1;

        char* names = malloc(size);

        if(names)
        {
            char* to = names;

            for(s32 i = 0; i < count; i++)
            {
                memcpy(to, items[i].pos, (size_t)items[i].size);
                to += items[i].size;
                *to++ = '\n';
            }

            *to = '\0';
        }

        free(vm->names);
        vm->names = names;

        return names;
    }

    return NULL;
}

static tic_value toValue(const rhai_value* value)
{
    switch(value->kind)
    {
        case rhai_bool: return (tic_value){.type = tic_value_bool, .number = value->number};
        case rhai_int:
        case rhai_float: return (tic_value){.type = tic_value_number, .number = value->number};
        case rhai_text: return (tic_value){.type = tic_value_string, .string = value->text};
        default: return (tic_value){.type = tic_value_nil};
    }
}

static rhai_value fromValue(const tic_value* value)
{
    switch(value->type)
    {
        case tic_value_bool: return ofBool(value->number != 0);
        case tic_value_number: return ofNumber(value->number);
        case tic_value_string: return (rhai_value){.kind = rhai_text, .text = value->string};
        default: return (rhai_value){.kind = rhai_nil};
    }
}

static bool callForeign(void* data, const char* fileName, const char* name, rhai_call* call)
{
    RhaiVm* vm = data;
    tic_core* core = vm->core;
    const tic_cart_file* file = core->files.find((tic_mem*)core, fileName);

    call->error = vm->error;

    if(!file || call->argc > TIC_CALL_ARGS)
    {
        snprintf(vm->error, sizeof vm->error, "%s.%s takes %d arguments at most", fileName, name, TIC_CALL_ARGS);
        return false;
    }

    tic_value args[TIC_CALL_ARGS], ret = {.type = tic_value_nil};

    for(s32 i = 0; i < call->argc; i++)
        args[i] = toValue(&call->args[i]);

    if(core->files.call((tic_mem*)core, file, name, args, call->argc, &ret))
    {
        call->ret = fromValue(&ret);
        return true;
    }

    if(ret.type == tic_value_string && ret.string)
        snprintf(vm->error, sizeof vm->error, "%s", ret.string);
    else
        snprintf(vm->error, sizeof vm->error, "'%s' has no function '%s'", fileName, name);

    return false;
}

static bool newVector(void* data, s32 count, s32 dim, tic_vpu_batch* batch)
{
    tic_core* core = ((RhaiVm*)data)->core;
    return core->vpu.api.alloc(core, count, dim, batch);
}

static void freeVector(void* data, const tic_vpu_batch* batch)
{
    tic_core* core = ((RhaiVm*)data)->core;
    core->vpu.api.free(core, batch);
}

static float* vectorData(void* data, const tic_vpu_batch* batch)
{
    tic_core* core = ((RhaiVm*)data)->core;
    return core->vpu.api.data(core, batch);
}

static bool runVector(void* data, s32 what, s32 op, const tic_vpu_batch* dst, const tic_vpu_batch* a, const tic_vpu_batch* b, float k)
{
    tic_core* core = ((RhaiVm*)data)->core;
    return core->vpu.api.run(core, what, op, dst->offset, a->offset, b->offset, k) == TIC_VPU_OK;
}

static void closeRhai(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    RhaiVm* vm = core->currentVM;

    if(vm)
    {
        if(vm->machine)
            tic80rhai_free(vm->machine);

        free(vm->names);
        free(vm);
        core->currentVM = NULL;
    }
}

static void reportError(tic_core* core, const char* text)
{
    // core->data is assigned in tic_core_tick
    if(core->data)
        core->data->error(core->data->data, text);
}

static bool initRhai(tic_mem* tic, const char* code)
{
    closeRhai(tic);

    tic_core* core = (tic_core*)tic;
    RhaiVm* vm = calloc(1, sizeof(RhaiVm));

    if(!vm)
        return false;

    static const rhai_api Functions[] = {
#define API_FUNC_DEF(name, _, __, max, min, ...) {#name, min, max, 0, 0},
        TIC_API_LIST(API_FUNC_DEF)
#undef API_FUNC_DEF
    };

    for(s32 i = 0; i < ApiCount; i++)
    {
        vm->functions[i] = Functions[i];
        vm->functions[i].points = Points[i] ? (s32)strlen(Points[i]) : 0;
        vm->functions[i].texts = Texts[i];

        if(Bare[i])
            vm->functions[i].min = 0;
    }

    vm->core = core;
    core->currentVM = vm;

    const rhai_host host = {
        .data = vm,
        .functions = vm->functions,
        .count = ApiCount,
        .clocked = core->clock.budget || core->stop,
        .call = callApi,
        .progress = onProgress,
        .stack = stackLeft,
        .trace = onTrace,
        .script = findScript,
        .read = readFile,
        .foreign = openForeign,
        .foreignCall = callForeign,
        .vectorNew = newVector,
        .vectorFree = freeVector,
        .vectorData = vectorData,
        .vectorRun = runVector,
    };

    vm->machine = tic80rhai_new(&host);

    const char* error = vm->machine ? tic80rhai_run(vm->machine, code) : "Rhai can't start";

    if(error)
    {
        reportError(core, error);
        closeRhai(tic);
    }

    return !error;
}

// Calls a function of the cart, if it has it.
static rhai_outcome callCart(tic_mem* tic, const char* name, const rhai_value* args, s32 argc)
{
    RhaiVm* vm = getVm(tic);

    if(!vm)
        return rhai_failed;

    rhai_value ret;
    const rhai_outcome outcome = (rhai_outcome)tic80rhai_call(vm->machine, name, args, argc, &ret);

    if(outcome == rhai_failed)
        reportError(vm->core, ret.text);

    return outcome;
}

static void callRhaiTick(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    const rhai_outcome outcome = callCart(tic, TIC_FN, NULL, 0);

    if(outcome == rhai_missing)
        reportError(core, "'fn TIC()...' isn't found :(");

#if defined(BUILD_DEPRECATED)
    if(outcome == rhai_done && tic80rhai_has(getVm(tic)->machine, OVR_FN))
    {
        OVR(core)
        {
            callCart(tic, OVR_FN, NULL, 0);
        }
    }
#endif
}

static void callRhaiScanline(tic_mem* tic, s32 row, void* data)
{
    (void)data;
    const rhai_value arg = ofInteger(row);
    callCart(tic, SCN_FN, &arg, 1);
}

static void callRhaiBorder(tic_mem* tic, s32 row, void* data)
{
    (void)data;
    const rhai_value arg = ofInteger(row);
    callCart(tic, BDR_FN, &arg, 1);
}

static void callRhaiMenu(tic_mem* tic, s32 index, void* data)
{
    (void)data;
    const rhai_value arg = ofInteger(index);
    callCart(tic, MENU_FN, &arg, 1);
}

static void callRhaiBoot(tic_mem* tic)
{
    callCart(tic, BOOT_FN, NULL, 0);

#if defined(BUILD_RENDER_CACHE)
    tic_core* core = (tic_core*)tic;
    const RhaiVm* vm = getVm(tic);

    core->state.has_scn = vm && tic80rhai_has(vm->machine, SCN_FN);
    core->state.has_bdr = vm && tic80rhai_has(vm->machine, BDR_FN);
#endif
}

// The bridge to the cart's files in other languages (core/vms.c): numbers,
// booleans and strings cross it, anything else arrives as nothing.
static bool callRhai(tic_mem* tic, const char* name, const tic_value* args, s32 argc, tic_value* ret)
{
    RhaiVm* vm = getVm(tic);
    rhai_value values[TIC_CALL_ARGS], result;

    *ret = (tic_value){.type = tic_value_nil};

    if(!vm || argc > TIC_CALL_ARGS)
        return false;

    for(s32 i = 0; i < argc; i++)
        values[i] = fromValue(&args[i]);

    const s32 outcome = tic80rhai_call(vm->machine, name, values, argc, &result);

    if(outcome != rhai_missing)
        *ret = toValue(&result);

    if(ret->type == tic_value_string)
        ret->string = vm->core->files.keep(tic, ret->string);

    return outcome == rhai_done;
}

static void evalRhai(tic_mem* tic, const char* code)
{
    const RhaiVm* vm = getVm(tic);

    // nothing has been run yet
    if(!vm)
        return;

    const char* error = tic80rhai_run(vm->machine, code);

    if(error)
        reportError(vm->core, error);
}

// "Variable not found: speed (line 12, position 5)"
static s32 rhaiErrorLine(tic_mem* memory, const char* text)
{
    (void)memory;
    static const char Mark[] = "(line ";

    const char* at = strstr(text, Mark);
    return at ? atoi(at + sizeof Mark - 1) : 0;
}

static bool isName(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const tic_outline_item* getRhaiOutline(const char* code, s32* size)
{
    static const char Start[] = "fn ";
    static tic_outline_item* items = NULL;

    free(items);
    items = NULL;
    *size = 0;

    for(const char* ptr = strstr(code, Start); ptr; ptr = strstr(ptr, Start))
    {
        const bool word = ptr == code || !isName(ptr[-1]);
        ptr += sizeof Start - 1;

        const char* start = ptr;

        while(isName(*ptr))
            ptr++;

        if(!word || ptr == start || *ptr != '(')
            continue;

        tic_outline_item* more = realloc(items, sizeof(tic_outline_item) * (size_t)(*size + 1));

        if(!more)
            break;

        items = more;
        items[*size].pos = start;
        items[*size].size = (s32)(ptr - start);
        (*size)++;
    }

    return items;
}

static const char* const RhaiKeywords[] = {
    "let", "const", "fn", "private", "return", "if", "else", "switch", "while", "loop", "do", "until", "for", "in",
    "break", "continue", "try", "catch", "throw", "import", "export", "as", "this", "true", "false", "global", "is",
    "Fn", "call", "curry", "type_of", "eval", "debug", "read_file", "vec"};

static const u8 DemoRom[] =
    {
#include "../build/assets/rhaidemo.tic.dat"
};

static const u8 MarkRom[] =
    {
#include "../build/assets/rhaimark.tic.dat"
};

static const u8 DemoParticles[] =
    {
#include "../build/assets/particles.tic.dat"
};

TIC_EXPORT const tic_script EXPORT_SCRIPT(Rhai) =
    {
        .id = 27,
        .name = "rhai",
        .fileExtension = ".rhai",
        .projectComment = "//",
        {
            .init = initRhai,
            .close = closeRhai,
            .tick = callRhaiTick,
            .boot = callRhaiBoot,
            .callback =
                {
                    .scanline = callRhaiScanline,
                    .border = callRhaiBorder,
                    .menu = callRhaiMenu,
                },
        },

        .call = callRhai,
        .getOutline = getRhaiOutline,
        .eval = evalRhai,
        .errorLine = rhaiErrorLine,

        .blockCommentStart = "/*",
        .blockCommentEnd = "*/",
        .singleComment = "//",
        .blockEnd = "}",

        .keywords = RhaiKeywords,
        .keywordsCount = COUNT_OF(RhaiKeywords),

        .demo = {DemoRom, sizeof DemoRom, NULL},
        .mark = {MarkRom, sizeof MarkRom, "rhaimark.tico"},
        .demos = (struct tic_demo[]){
            {DemoParticles, sizeof DemoParticles, "particles.tico"},
            {0},
        },
};

#if !defined(TIC_RUNTIME_STATIC)
#include "../../build/runtime_versions.h"
TIC_EXPORT const char* SCRIPT_RUNTIME_VERSION = TIC_RUNTIME_VERSION_RHAI;
#endif
