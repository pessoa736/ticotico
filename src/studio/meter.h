// The clock meter over a running cart: how much of the vCPU's and the vVPU's
// cycles its frames use, and how many of its TICs a second still run. A cart
// with a "clock:" line that uses more than it has gets slow and says nothing.
#pragma once

#include "tic.h"

// The numbers hold for this long, and are of the worst frame of the last ones.
#define METER_FRAMES (TIC80_FRAMERATE / 2)

typedef struct
{
    u64 used;
    u64 budget; // 0 for a cart that runs free
    u64 vpuUsed;
    u64 vpuBudget;
    u64 skipped; // TICs skipped since the cart started
} MeterFrame;

typedef struct
{
    u64 skipped;
    s32 frames;
    s32 ran;
    s32 cpu;
    s32 vpu;

    struct
    {
        bool settled;
        bool clock;
        s32 cpu; // of the budget, in percent
        s32 vpu;
        s32 fps;
    } shown;
} Meter;

// Before the first frame of a run.
void meter_reset(Meter* meter);
void meter_frame(Meter* meter, const MeterFrame* frame);

// On the finished picture, in the corner at the top right: the cart's own
// screen is not touched.
void meter_draw(const Meter* meter, u32* screen, const tic_font_data* font, const tic_palette* palette);
