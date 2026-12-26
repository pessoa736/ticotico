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

#pragma once

#include "mcptext.h"
#include "tic.h"

#include <stdbool.h>

// A cart that runs for some frames with nobody watching: what is pressed on
// each frame comes with the request, time passes a sixtieth of a second a
// frame however long one takes, and what it draws, traces and fails with is
// kept. It runs on a thread of its own, so a cart that never ends a TIC does
// not take the server with it.

enum
{
    PLAY_FRAMES = 3600,
    PLAY_SHOTS = 6,
    PLAY_INPUTS = 256,
    PLAY_KEYS = 4,
    PLAY_SECONDS = 20,
};

// What is held from one frame to another, both included. The first is 1.
typedef struct
{
    s32 from;
    s32 to;
    u32 gamepads;
    u8 keys[PLAY_KEYS];
    bool mouse;
    tic80_mouse pointer;
} PlayInput;

typedef struct
{
    s32 frames;
    s32 scale;
    s32 shots[PLAY_SHOTS];
    s32 shotsCount;
    PlayInput inputs[PLAY_INPUTS];
    s32 inputsCount;
} PlayRequest;

typedef struct
{
    // The frame it went to.
    s32 frame;

    // Its time ended before the frames did.
    bool late;

    // It called exit().
    bool ended;

    // The error it stopped with, and the line of the cart, from 1, or 0.
    MText error;
    s32 line;

    MText trace;
    s32 traceLines;

    // The clock line of the cart: the frame that used the most of it, in
    // percent, and how many TICs were skipped to pay for it.
    bool clock;
    s32 clockWorst;
    s32 clockFrame;
    s32 clockSkipped;

    struct
    {
        s32 frame;
        u8* png;
        s32 size;
    } shots[PLAY_SHOTS];
    s32 shotsCount;
} PlayResult;

typedef struct Play Play;

// Runs a copy of the cart and waits. NULL without memory or a thread. The
// result lives until play_free.
Play* play_run(const tic_cartridge* cart, const PlayRequest* request, s32 seconds);
const PlayResult* play_result(const Play* play);

// False when the cart would not stop, and its thread is still in it: what the
// result says is not to be read, and another one cannot run. It can end later.
bool play_over(Play* play);

// Only once it is over.
void play_free(Play* play);

// A picture as a PNG `scale` times its size, for the caller to free.
u8* play_png(const u32* pixels, s32 stride, s32 width, s32 height, s32 scale, s32* size);
