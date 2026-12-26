#include "meter.h"
#include "defines.h"
#include "tools.h"

#include <stdio.h>

enum
{
    MaxPercent = 999,
    TightPercent = 80, // from here on the number is yellow, and past 100 red
};

void meter_reset(Meter* meter)
{
    *meter = (Meter){.shown = {.fps = TIC80_FRAMERATE}};
}

// Rounded up: a frame a little over its cycles is not one that fits.
static s32 percent(u64 used, u64 budget)
{
    return budget ? (s32)MIN((used * 100 + budget - 1) / budget, (u64)MaxPercent) : 0;
}

void meter_frame(Meter* meter, const MeterFrame* frame)
{
    // A frame that only paid for the ones before ran no TIC.
    if(frame->skipped == meter->skipped)
        meter->ran++;

    meter->skipped = frame->skipped;
    meter->cpu = MAX(meter->cpu, percent(frame->used, frame->budget));
    meter->vpu = MAX(meter->vpu, percent(frame->vpuUsed, frame->vpuBudget));
    meter->frames++;

    const bool full = meter->frames == METER_FRAMES;

    meter->shown.clock = frame->budget > 0;

    // The first numbers of a run do not wait.
    if(full || !meter->shown.settled)
    {
        meter->shown.cpu = meter->cpu;
        meter->shown.vpu = meter->vpu;
    }

    if(full)
    {
        meter->shown.settled = true;
        meter->shown.fps = meter->ran * TIC80_FRAMERATE / METER_FRAMES;
        meter->frames = meter->ran = meter->cpu = meter->vpu = 0;
    }
}

typedef struct
{
    u32* pixel; // the left end of the line's first row
    const tic_font_data* font;
} Pen;

static void write(Pen* pen, const char* text, u32 color)
{
    for(; *text; text++, pen->pixel += TIC_ALTFONT_WIDTH)
        for(s32 y = 0; y < TIC_FONT_HEIGHT; y++)
            for(s32 x = 0; x < TIC_ALTFONT_WIDTH; x++)
                if(pen->font->data[(u8)*text * BITS_IN_BYTE + y] & (1 << x))
                    pen->pixel[y * TIC80_FULLWIDTH + x] = color;
}

static tic_color percentColor(s32 value)
{
    return value > 100 ? tic_color_red : value >= TightPercent ? tic_color_yellow
                                                               : tic_color_light_green;
}

void meter_draw(const Meter* meter, u32* screen, const tic_font_data* font, const tic_palette* palette)
{
    enum
    {
        Chars = STRLEN("CPU 100% VPU 100% 60FPS"),
        Width = Chars * TIC_ALTFONT_WIDTH + 1,
        Height = TIC_FONT_HEIGHT + 1,
        Left = TIC80_MARGIN_LEFT + TIC80_WIDTH - Width,
    };

#define COLOR(index) tic_rgba(&palette->colors[index])

    for(s32 y = 0; y < Height; y++)
        for(s32 x = 0; x < Width; x++)
            screen[y * TIC80_FULLWIDTH + Left + x] = COLOR(tic_color_black);

    Pen pen = {screen + TIC80_FULLWIDTH + Left + 1, font};
    const u32 grey = COLOR(tic_color_light_grey);

    if(!meter->shown.clock)
    {
        write(&pen, "this cart has no clock", grey);
        return;
    }

    char text[16];

    write(&pen, "CPU", grey);
    snprintf(text, sizeof text, "%4i%%", meter->shown.cpu);
    write(&pen, text, COLOR(percentColor(meter->shown.cpu)));

    write(&pen, " VPU", grey);
    snprintf(text, sizeof text, "%4i%%", meter->shown.vpu);
    write(&pen, text, COLOR(percentColor(meter->shown.vpu)));

    snprintf(text, sizeof text, "%3i", meter->shown.fps);
    write(&pen, text, COLOR(meter->shown.fps < TIC80_FRAMERATE ? tic_color_red : tic_color_light_green));
    write(&pen, "FPS", grey);

#undef COLOR
}
