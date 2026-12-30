/* The clock and memory meter: the numbers it shows for the frames it is given, and that it
 * draws in its corner and nowhere else. */
#include "studio/meter.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static MeterFrame frameOf(u64 used, u64 vpuUsed, u64 skipped)
{
    return (MeterFrame){.used = used, .budget = 1000, .vpuUsed = vpuUsed, .vpuBudget = 3000, .skipped = skipped};
}

static void testNumbers(void)
{
    Meter meter;
    meter_reset(&meter);

    // A number from the first frame on.
    meter_frame(&meter, &(MeterFrame){.used = 450, .budget = 1000, .vpuUsed = 90, .vpuBudget = 3000});
    assert(meter.shown.clock);
    assert(meter.shown.cpu == 45);
    assert(meter.shown.vpu == 3);
    assert(meter.shown.fps == TIC80_FRAMERATE);

    // Then the worst frame of each half a second, held for the next one.
    for(s32 i = 1; i < METER_FRAMES; i++)
        meter_frame(&meter, &(MeterFrame){.used = i == 9 ? 801 : 100, .budget = 1000, .vpuBudget = 3000});

    assert(meter.shown.cpu == 81);

    for(s32 i = 0; i < METER_FRAMES - 1; i++)
    {
        const MeterFrame frame = frameOf(200, 0, 0);
        meter_frame(&meter, &frame);
        assert(meter.shown.cpu == 81);
    }

    const MeterFrame frame = frameOf(200, 0, 0);
    meter_frame(&meter, &frame);
    assert(meter.shown.cpu == 20);
    assert(meter.shown.vpu == 0);

    puts("numbers ok");
}

// A TIC of three frames' cycles is followed by two frames that run none.
static void testSlow(void)
{
    Meter meter;
    meter_reset(&meter);

    for(s32 i = 0; i < METER_FRAMES; i++)
    {
        const bool runs = i % 3 == 0;
        const MeterFrame frame = frameOf(runs ? 2990 : 0, 0, i - i / 3);
        meter_frame(&meter, &frame);
    }

    assert(meter.shown.cpu == 299);
    assert(meter.shown.fps == TIC80_FRAMERATE / 3);

    // Another run starts from nothing.
    meter_reset(&meter);
    assert(meter.shown.fps == TIC80_FRAMERATE);
    assert(!meter.shown.clock);

    puts("slow ok");
}

// The memories: read twice a second, but the vectors in every frame.
static void testMemory(void)
{
    static u8 vram[TIC_VRAM_SIZE];
    static u8 ram[TIC_RAM_SIZE - TIC_VRAM_SIZE];
    MeterFrame frame = {.vram = vram, .ram = ram};

    Meter meter;
    meter_reset(&meter);

    // With no clock too. One byte is not nothing, and one missing is not all.
    memset(vram, 1, sizeof vram / 2);
    ram[sizeof ram - 1] = 9;
    frame.vectors = 16;
    meter_frame(&meter, &frame);
    assert(!meter.shown.clock);
    assert(meter.shown.vram == 50 && meter.shown.ram == 1 && meter.shown.vectors == 1);

    memset(vram, 0, sizeof vram);
    memset(ram, 1, sizeof ram - 1);
    ram[0] = 0;

    for(s32 i = 1; i < METER_FRAMES; i++)
    {
        assert(meter.shown.vram == 50 && meter.shown.ram == 1);
        frame.vectors = i == 7 ? 0x10000 - 64 : 0;
        meter_frame(&meter, &frame);
    }

    assert(meter.shown.vram == 0 && meter.shown.ram == 99 && meter.shown.vectors == 100);

    puts("memory ok");
}

static void testDraw(void)
{
    enum
    {
        Size = TIC80_FULLWIDTH * TIC80_FULLHEIGHT
    };

    static const u32 Untouched = 0x12345678;

    u32* screen = malloc(sizeof(u32) * Size);
    tic_font_data font;
    tic_palette palette;
    memset(&font, 0xff, sizeof font);

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
        palette.colors[i] = (tic_rgb){(u8)i, (u8)i, (u8)i};

    for(s32 clock = 0; clock < 2; clock++)
    {
        Meter meter;
        meter_reset(&meter);

        const MeterFrame frame = {.used = 99999, .budget = clock ? 1 : 0};
        meter_frame(&meter, &frame);
        assert(meter.shown.cpu == (clock ? 999 : 0));

        for(s32 i = 0; i < Size; i++)
            screen[i] = Untouched;

        meter_draw(&meter, screen, &font, &palette);

        s32 drawn = 0;

        for(s32 i = 0; i < Size; i++)
        {
            const s32 x = i % TIC80_FULLWIDTH, y = i / TIC80_FULLWIDTH;
            const bool corner = y <= 2 * TIC_FONT_HEIGHT && x >= TIC80_FULLWIDTH / 2 && x < TIC80_FULLWIDTH - TIC80_MARGIN_RIGHT;

            if(screen[i] != Untouched)
            {
                assert(corner);
                drawn++;
            }
        }

        assert(drawn > 0);
    }

    free(screen);

    puts("draw ok");
}

int main(void)
{
    testNumbers();
    testSlow();
    testMemory();
    testDraw();

    return 0;
}
