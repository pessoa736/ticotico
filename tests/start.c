/* The splash links without the studio: this file builds start.c with the core
 * and the module it plays through, sound.c, so a call to anything studio.c
 * provides fails to link here rather than appearing quietly in the app build.
 *
 * Target start-test in cmake/tests.cmake; `ctest -R start` runs it.
 */
#include "studio/screens/start.h"
#include "studio/sound.h"
#include <assert.h>
#include <stdio.h>

static tic_cartridge Cart;
static StudioConfig Cfg;

// The sample channel 0 is playing, or -1: what the chime's stages differ in.
static s32 channelSample(tic_mem* tic)
{
    return ((tic_core*)tic)->state.sfx.channels[0].index;
}

// Every pixel drawn on the screen, so the test can tell a splash that drew from
// one that only ran its stages.
static s32 screenSum(tic_mem* tic)
{
    s32 sum = 0;

    for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
        sum += tic_tool_peek4(tic->ram->vram.screen.data, i);

    return sum;
}

static Start* makeSplash(tic_mem* tic)
{
    Cfg.cart = &Cart;

    return start_create(&(StartDeps){.tic = tic, .config = &Cfg});
}

static void testBanner(void)
{
    char text[STUDIO_TEXT_BUFFER_SIZE];
    u8 color[STUDIO_TEXT_BUFFER_SIZE];

    start_banner(text, color);

    // The buffer is a screen, not a string: each row carries one line, and the
    // row the name and the version land on is the row the splash draws them on.
    assert(strstr(text + STUDIO_TEXT_BUFFER_WIDTH, TIC_NAME_FULL));
    assert(strstr(text + 2 * STUDIO_TEXT_BUFFER_WIDTH, TIC_RELEASE));
    assert(strstr(text + 3 * STUDIO_TEXT_BUFFER_WIDTH, "based on TIC-80"));

    // Nothing is left behind in the rows it does not write to.
    assert(text[0] == '\0');
    assert(text[STUDIO_TEXT_BUFFER_SIZE - 1] == '\0');

    assert(color[0] == tic_color_black);
    assert(color[STUDIO_TEXT_BUFFER_WIDTH] == tic_color_red);

    puts("banner ok");
}

static void testIntro(tic_mem* tic)
{
    Start* start = makeSplash(tic);
    assert(start);

    s32 ticks = 0;

    while(!start_done(start) && ticks < 10 * TIC80_FRAMERATE)
    {
        start_tick(start);
        ticks++;

        // The pulsing tiles are drawn from the first frames on, and their second
        // ends on a blank screen — so what appears with the banner is the
        // banner, and a splash that never filled its own copy would draw none of
        // it while the console, which fills its own, stayed right.
        if(ticks == TIC80_FRAMERATE / 2)
            assert(screenSum(tic) > 0);

        if(ticks == TIC80_FRAMERATE)
            assert(screenSum(tic) == 0);

        // The chime is the bird's song, the cart's own first sample: nothing
        // plays while it flies in.
        if(ticks == TIC80_FRAMERATE * 2)
        {
            assert(channelSample(tic) < 0);
            assert(screenSum(tic) > 0);
        }

        // By then the bird has landed and sung, and it stands on the last letter: its white outline is
        // there, over the black, and so are the ends of the four stripes.
        if(ticks == TIC80_FRAMERATE * 9 / 2)
        {
            assert(channelSample(tic) == 1);

            s32 white = 0;

            for(s32 y = 0; y < 50; y++)
                for(s32 x = 0; x < TIC80_WIDTH; x++)
                    white += tic_tool_peek4(tic->ram->vram.screen.data, y * TIC80_WIDTH + x) == tic_color_white;

            assert(white > 100);

            static const u8 Stripes[] = {tic_color_red, tic_color_light_blue, tic_color_orange, tic_color_yellow};

            for(s32 i = 0; i < COUNT_OF(Stripes); i++)
                assert(tic_tool_peek4(tic->ram->vram.screen.data, (80 + i * 3) * TIC80_WIDTH + TIC80_WIDTH - 1) == Stripes[i]);
        }
    }

    // A second of pulsing, four and a half of the name, and the frame that stops
    // the chime.
    assert(start_done(start));
    assert(ticks == TIC80_FRAMERATE * 11 / 2 + 1);
    assert(channelSample(tic) < 0);

    start_free(start);
    puts("intro ok");
}

// A key held as the splash plays ends it when it is let go, and not before, with
// the chime silent. Any other key is the console's.
static void testSkip(tic_mem* tic)
{
    static const struct
    {
        tic_key key;
        s32 at;
        bool ends;
    } Cases[] =
        {
            {tic_key_return, TIC80_FRAMERATE / 2, true},
            {tic_key_escape, TIC80_FRAMERATE * 2, true},
            {tic_key_return, TIC80_FRAMERATE * 9 / 2, true},
            {tic_key_a, TIC80_FRAMERATE * 2, false},
        };

    for(s32 i = 0; i < COUNT_OF(Cases); i++)
    {
        Start* start = makeSplash(tic);
        assert(start);

        for(s32 t = 0; t < Cases[i].at; t++)
            start_tick(start);

        tic->ram->input.keyboard.keys[0] = Cases[i].key;
        start_tick(start);
        start_tick(start);
        assert(!start_done(start));

        tic->ram->input.keyboard.data = 0;
        start_tick(start);
        assert(start_done(start) == Cases[i].ends);

        if(Cases[i].ends)
            assert(channelSample(tic) < 0);

        sound_stop(tic, 0);
        start_free(start);
    }

    puts("skip ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testBanner();
    testIntro(tic);
    testSkip(tic);

    tic_core_close(tic);
    puts("start ok");
    return 0;
}
