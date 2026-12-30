// The meter over a running cart: how much of the vCPU's and the vVPU's cycles
// its frames use, how many of its TICs a second still run, and how full its
// memory is. A cart with a "clock:" line that uses more than it has gets slow
// and says nothing.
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

    // Read only when the numbers change, not in every frame.
    const u8* vram; // TIC_VRAM_SIZE bytes
    const u8* ram;  // the TIC_RAM_SIZE - TIC_VRAM_SIZE after them
    s32 vectors;    // bytes of the vVPU RAM in use
} MeterFrame;

typedef struct
{
    u64 skipped;
    s32 frames;
    s32 ran;
    s32 cpu;
    s32 vpu;
    s32 vectors;

    struct
    {
        bool settled;
        bool clock;
        s32 cpu; // of the budget, in percent
        s32 vpu;
        s32 fps;

        // of each memory, in percent: the bytes that are not zero, and for
        // the vectors the ones their batches take
        s32 ram;
        s32 vram;
        s32 vectors;
    } shown;
} Meter;

// Before the first frame of a run.
void meter_reset(Meter* meter);
void meter_frame(Meter* meter, const MeterFrame* frame);

// On the finished picture, in the corner at the top right: the cart's own
// screen is not touched.
void meter_draw(const Meter* meter, u32* screen, const tic_font_data* font, const tic_palette* palette);
