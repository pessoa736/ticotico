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

#include "mcpplay.h"

#include "core/core.h"
#include "ext/png.h"
#include "studio/threads.h"

#include <stdlib.h>
#include <string.h>

enum
{
    // The trace a result carries, and how long a cart that was told to stop has
    // to do it.
    TRACE_SIZE = 6000,
    STOP_MS = 2000,
};

struct Play
{
    PlayRequest request;
    PlayResult result;
    tic_core* core;

    Thread thread;
    Lock lock;
    Signal signal;
    bool done;
    volatile bool stop;

    // the last line of the trace and how many times it came in a row
    MText traced;
    s32 repeated;
    s32 traceLost;
};

static void traceFlush(Play* play)
{
    if(!play->repeated)
        return;

    if(play->result.trace.size + play->traced.size > TRACE_SIZE)
        play->traceLost += play->repeated;
    else if(play->repeated > 1)
        mtext_format(&play->result.trace, "%s  (%d times)\n", mtext_string(&play->traced), play->repeated);
    else
        mtext_format(&play->result.trace, "%s\n", mtext_string(&play->traced));

    play->repeated = 0;
}

static void onTrace(void* data, const char* text, u8 color)
{
    (void)color;
    Play* play = data;

    play->result.traceLines++;

    if(play->repeated && strcmp(mtext_string(&play->traced), text) == 0)
    {
        play->repeated++;
        return;
    }

    traceFlush(play);
    mtext_free(&play->traced);
    mtext_put(&play->traced, text, MIN(strlen(text), (size_t)TRACE_SIZE / 4));
    play->repeated = 1;
}

static void onError(void* data, const char* info)
{
    Play* play = data;

    if(play->result.error.size)
        return;

    const tic_script* script = tic_get_script(&play->core->memory);

    mtext_add(&play->result.error, info && *info ? info : "the cart failed");
    play->result.line = info && script->errorLine ? script->errorLine(&play->core->memory, info) : 0;
}

static void onExit(void* data)
{
    Play* play = data;
    play->result.ended = true;
}

// Sixty to a second, and one each frame: the cart's time() does not see how
// fast the machine is.
static u64 frameCounter(void* data)
{
    const Play* play = data;
    return (u64)play->result.frame;
}

static u64 frameFreq(void* data)
{
    (void)data;
    return TIC80_FRAMERATE;
}

static tic80_input inputAt(const PlayRequest* request, s32 frame)
{
    tic80_input input = {0};
    s32 keys = 0;

    for(s32 i = 0; i < request->inputsCount; i++)
    {
        const PlayInput* held = &request->inputs[i];

        if(frame < held->from || frame > held->to)
            continue;

        input.gamepads.data |= held->gamepads;

        for(s32 k = 0; k < PLAY_KEYS && held->keys[k]; k++)
            if(keys < TIC80_KEY_BUFFER)
                input.keyboard.keys[keys++] = held->keys[k];

        if(held->mouse)
            input.mouse = held->pointer;
    }

    return input;
}

static void takeShot(Play* play)
{
    PlayResult* result = &play->result;

    if(result->shotsCount == PLAY_SHOTS)
        return;

    // the picture without its border, so a pixel of it is a place in the cart
    const u32* screen = play->core->memory.product.screen + TIC80_MARGIN_TOP * TIC80_FULLWIDTH + TIC80_MARGIN_LEFT;
    s32 size = 0;
    u8* png = play_png(screen, TIC80_FULLWIDTH, TIC80_WIDTH, TIC80_HEIGHT, play->request.scale, &size);

    if(png)
    {
        result->shots[result->shotsCount].frame = result->frame;
        result->shots[result->shotsCount].png = png;
        result->shots[result->shotsCount].size = size;
        result->shotsCount++;
    }
}

static void measureClock(Play* play)
{
    const tic_core* core = play->core;

    if(!core->clock.budget)
        return;

    play->result.clock = true;

    const u64 cpu = core->clock.used * 100 / core->clock.budget;
    const u64 vpu = core->clock.vpuBudget ? core->clock.vpuUsed * 100 / core->clock.vpuBudget : 0;
    const s32 percent = (s32)MIN(cpu > vpu ? cpu : vpu, (u64)1000000);

    if(percent > play->result.clockWorst)
    {
        play->result.clockWorst = percent;
        play->result.clockFrame = play->result.frame;
    }

    play->result.clockSkipped = (s32)core->clock.skipped;
}

static THREAD_RESULT playMain(void* data)
{
    Play* play = data;
    PlayResult* result = &play->result;
    tic_mem* tic = &play->core->memory;

    tic_tick_data tickData = {
        .error = onError,
        .trace = onTrace,
        .exit = onExit,
        .data = play,
        .counter = frameCounter,
        .freq = frameFreq,
    };

    tic_api_reset(tic);

    for(s32 frame = 1; frame <= play->request.frames && !play->stop; frame++)
    {
        result->frame = frame;
        tic->ram->input = inputAt(&play->request, frame);

        tic_core_tick_start(tic);
        tic_core_tick(tic, &tickData);
        measureClock(play);
        tic_core_tick_end(tic);
        tic_core_blit(tic);

        const bool last = frame == play->request.frames || result->error.size || result->ended || play->stop;
        bool asked = false;

        for(s32 i = 0; i < play->request.shotsCount; i++)
            asked = asked || play->request.shots[i] == frame;

        // a cart that ends before a picture that was asked for shows its last
        if(asked || (last && play->request.shotsCount && !result->shotsCount))
            takeShot(play);

        if(last)
            break;
    }

    result->late = play->stop;
    traceFlush(play);

    if(play->traceLost)
        mtext_format(&result->trace, "... and %d more lines\n", play->traceLost);

    // the VM goes where it was made
    tic_core_close(tic);
    play->core = NULL;

    lockTake(&play->lock);
    play->done = true;
    signalSend(&play->signal);
    lockGive(&play->lock);

    return THREAD_RETURN;
}

// Waits for the end, `ms` at most.
static bool waitDone(Play* play, s32 ms)
{
    enum
    {
        Step = 50,
    };

    lockTake(&play->lock);

    // a signal can come for no reason, so the time is counted in small waits
    for(s32 waited = 0; !play->done && waited < ms; waited += Step)
        signalWaitFor(&play->signal, &play->lock, Step);

    const bool done = play->done;
    lockGive(&play->lock);

    return done;
}

Play* play_run(const tic_cartridge* cart, const PlayRequest* request, s32 seconds)
{
    Play* play = calloc(1, sizeof *play);

    if(!play)
        return NULL;

    play->request = *request;
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);

    if(!tic)
    {
        free(play);
        return NULL;
    }

    play->core = (tic_core*)tic;
    play->core->stop = &play->stop;
    memcpy(&tic->cart, cart, sizeof *cart);

    lockInit(&play->lock, &play->signal);

    if(!threadStart(&play->thread, playMain, play))
    {
        tic_core_close(tic);
        lockFree(&play->lock, &play->signal);
        free(play);
        return NULL;
    }

    if(!waitDone(play, seconds * 1000))
    {
        play->stop = true;
        waitDone(play, STOP_MS);
    }

    return play;
}

const PlayResult* play_result(const Play* play)
{
    return &play->result;
}

bool play_over(Play* play)
{
    return waitDone(play, 0);
}

void play_free(Play* play)
{
    if(!play)
        return;

    threadJoin(play->thread);
    lockFree(&play->lock, &play->signal);

    for(s32 i = 0; i < play->result.shotsCount; i++)
        free(play->result.shots[i].png);

    mtext_free(&play->result.error);
    mtext_free(&play->result.trace);
    mtext_free(&play->traced);
    free(play);
}

u8* play_png(const u32* pixels, s32 stride, s32 width, s32 height, s32 scale, s32* size)
{
    const s32 wide = width * scale, high = height * scale;
    u32* big = malloc(sizeof(u32) * (size_t)wide * (size_t)high);

    if(!big)
        return NULL;

    for(s32 y = 0; y < high; y++)
        for(s32 x = 0; x < wide; x++)
            big[y * wide + x] = pixels[y / scale * stride + x / scale];

    const png_buffer png = png_write((png_img){.width = wide, .height = high, .values = big}, (png_buffer){0});

    free(big);
    *size = png.size;
    return png.data;
}
