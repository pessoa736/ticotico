#include "meter.h"
#include "defines.h"
#include "tools.h"
#include "core/vpu.h"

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

// Rounded down but for a first byte: 100% is a memory with no byte left.
static s32 filled(u64 used, u64 size)
{
    return used ? (s32)MAX(used * 100 / size, (u64)1) : 0;
}

static s32 written(const u8* memory, s32 size)
{
    s32 count = 0;

    for(s32 i = 0; memory && i < size; i++)
        count += memory[i] != 0;

    return filled((u64)count, (u64)size);
}

void meter_frame(Meter* meter, const MeterFrame* frame)
{
    // A frame that only paid for the ones before ran no TIC.
    if(frame->skipped == meter->skipped)
        meter->ran++;

    meter->skipped = frame->skipped;
    meter->cpu = MAX(meter->cpu, percent(frame->used, frame->budget));
    meter->vpu = MAX(meter->vpu, percent(frame->vpuUsed, frame->vpuBudget));
    meter->vectors = MAX(meter->vectors, filled((u64)frame->vectors, TIC_VPU_SIZE - TIC_VPU_REGS));
    meter->frames++;

    const bool full = meter->frames == METER_FRAMES;

    meter->shown.clock = frame->budget > 0;

    // The first numbers of a run do not wait.
    if(full || !meter->shown.settled)
    {
        meter->shown.cpu = meter->cpu;
        meter->shown.vpu = meter->vpu;
        meter->shown.vectors = meter->vectors;
    }

    if(full || (meter->frames == 1 && !meter->shown.settled))
    {
        meter->shown.vram = written(frame->vram, TIC_VRAM_SIZE);
        meter->shown.ram = written(frame->ram, TIC_RAM_SIZE - TIC_VRAM_SIZE);
    }

    if(full)
    {
        meter->shown.settled = true;
        meter->shown.fps = meter->ran * TIC80_FRAMERATE / METER_FRAMES;
        meter->frames = meter->ran = meter->cpu = meter->vpu = meter->vectors = 0;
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

static u32 colorOf(const tic_palette* palette, tic_color index)
{
    return tic_rgba(&palette->colors[index]);
}

static void writePercent(Pen* pen, const tic_palette* palette, const char* name, s32 value, tic_color color)
{
    char text[16];

    write(pen, name, colorOf(palette, tic_color_light_grey));
    snprintf(text, sizeof text, "%4i%%", value);
    write(pen, text, colorOf(palette, color));
}

// A line of the meter, ending at the right side of the picture.
static Pen lineOf(u32* screen, s32 line, s32 chars, const tic_font_data* font, const tic_palette* palette)
{
    const s32 width = chars * TIC_ALTFONT_WIDTH + 1;
    const s32 left = TIC80_MARGIN_LEFT + TIC80_WIDTH - width;
    const s32 top = line * TIC_FONT_HEIGHT;

    for(s32 y = 0; y < TIC_FONT_HEIGHT + 1; y++)
        for(s32 x = 0; x < width; x++)
            screen[(top + y) * TIC80_FULLWIDTH + left + x] = colorOf(palette, tic_color_black);

    return (Pen){screen + (top + 1) * TIC80_FULLWIDTH + left + 1, font};
}

void meter_draw(const Meter* meter, u32* screen, const tic_font_data* font, const tic_palette* palette)
{
    const u32 grey = colorOf(palette, tic_color_light_grey);
    Pen pen = lineOf(screen, 0, STRLEN("CPU 100% VPU 100% 60FPS"), font, palette);

    if(meter->shown.clock)
    {
        writePercent(&pen, palette, "CPU", meter->shown.cpu, percentColor(meter->shown.cpu));
        writePercent(&pen, palette, " VPU", meter->shown.vpu, percentColor(meter->shown.vpu));

        char text[16];
        snprintf(text, sizeof text, "%3i", meter->shown.fps);
        write(&pen, text, colorOf(palette, meter->shown.fps < TIC80_FRAMERATE ? tic_color_red : tic_color_light_green));
        write(&pen, "FPS", grey);
    }
    else
        write(&pen, "this cart has no clock", grey);

    // A full RAM or VRAM is a cart that uses all it has. The vectors' is the
    // one that ends the cart when it is full.
    pen = lineOf(screen, 1, STRLEN("RAM 100% VRAM 100% VEC 100%"), font, palette);
    writePercent(&pen, palette, "RAM", meter->shown.ram, tic_color_light_green);
    writePercent(&pen, palette, " VRAM", meter->shown.vram, tic_color_light_green);
    writePercent(&pen, palette, " VEC", meter->shown.vectors, percentColor(meter->shown.vectors));
}
