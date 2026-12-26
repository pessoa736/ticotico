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

#include "start.h"
#include "studio/sound.h"
#include "tools.h"

typedef struct
{
    void (*fn)(Start*);
    s32 ticks;

} Stage;

// The splash after its second of pulsing, in frames: the bird crosses the screen,
// lands, sings, and there is time left to read the name before it all fades.
enum
{
    FlyStart = 20,
    FlyTicks = 100,
    LandTick = FlyStart + FlyTicks,
    SingTick = LandTick + 24,
    FadeTicks = 28,
    LogoTicks = TIC80_FRAMERATE * 9 / 2,
};

struct Start
{
    tic_mem* tic;
    const StudioConfig* config;

    Stage stages[5];
    s32 stage;
    s32 ticks;

    // A key or a button that ends the splash is down; it ends when it is let go.
    bool skipping;

    bool done;
};

static void reset(Start* start)
{
    u8* tile = (u8*)start->tic->ram->tiles.data;

    tic_api_cls(start->tic, tic_color_black);

    static const u8 Reset[] = {0x0, 0x2, 0x42, 0x00};
    u8 val = Reset[sizeof(Reset) * (start->ticks % TIC80_FRAMERATE) / TIC80_FRAMERATE];

    for(s32 i = 0; i < (s32)sizeof(tic_tile); i++)
        tile[i] = val;

    tic_api_map(start->tic, 0, 0, TIC_MAP_SCREEN_WIDTH, TIC_MAP_SCREEN_HEIGHT + (TIC80_HEIGHT % TIC_SPRITESIZE ? 1 : 0), 0, 0, 0, 0, 1, NULL, NULL);
}

// The tico-tico, the bird the program is named after, a palette colour to a
// letter. The head is in the same place in every frame, so that landing does not
// make it jump. The carts of "new" have the first two in their tiles, over colour
// 14, which is why the bird does without it.
enum
{
    BirdStands,
    BirdSings,
    BirdWingsUp,
    BirdWingsLevel,
    BirdWingsDown,
    BirdFrames,

    BirdSize = 20,
    BirdScale = 2,
};

static const char* const Bird[BirdFrames][BirdSize] =
    {
        [BirdStands] = {
            "....................",
            "....................",
            "....................",
            "....................",
            "..........00000.....",
            ".........0dddd00....",
            "........00000ddd0...",
            "........0dddd000d0..",
            "........0cccc0c0c033",
            "........00000000d330",
            ".......0888dcccccd0.",
            "......0888880cccc0..",
            ".....0f888f880cccd0.",
            "....0f8f8f8f80cccd0.",
            "....0ff8f8f8f0cccd0.",
            "....00fff8ff0ccdd0..",
            "....ff0ffff0ddd00...",
            "....0..00000000.....",
            "..........0..0......",
            "....................",
        },
        [BirdSings] = {
            "....................",
            "....................",
            "....................",
            "....................",
            "..........00000.....",
            ".........0dddd00....",
            "........00000ddd0...",
            "........0dddd000d033",
            "........0cccc0c0c330",
            "........00000000d30.",
            ".......0888dcccccd33",
            "......0888880cccc0..",
            ".....0f888f880cccd0.",
            "....0f8f8f8f80cccd0.",
            "....0ff8f8f8f0cccd0.",
            "....00fff8ff0ccdd0..",
            "....ff0ffff0ddd00...",
            "....0..00000000.....",
            "..........0..0......",
            "....................",
        },
        [BirdWingsUp] = {
            "..000...............",
            ".0ff00..............",
            ".0f8ff0.............",
            "..0f88f0............",
            "..0ff88f0.00000.....",
            "...0f888f0dddd00....",
            "...0ff888f000ddd0...",
            "....0f88880dd000d0..",
            ".....0ff880cc0c0c033",
            "......0000000000d330",
            "000.0088888dccccccd0",
            "0ff0888888ccccccccd0",
            ".0fff88888cccccccd0.",
            "..00fff88ddccccddd0.",
            "....0000dddddddd00..",
            "........00000000....",
            "....................",
            "....................",
            "....................",
            "....................",
        },
        [BirdWingsLevel] = {
            "....................",
            "....................",
            "....................",
            "....................",
            "..........00000.....",
            ".........0dddd00....",
            "........00000ddd0...",
            "........0dddd000d0..",
            "........0cccc0c0c033",
            ".....00000000000d330",
            "00000f888880ccccccd0",
            "0f0ff8888880ccccccd0",
            ".00fff88f80ccccccd0.",
            "..00000000dccccddd0.",
            "....0000dddddddd00..",
            "........00000000....",
            "....................",
            "....................",
            "....................",
            "....................",
        },
        [BirdWingsDown] = {
            "....................",
            "....................",
            "....................",
            "....................",
            "..........00000.....",
            ".........0dddd00....",
            "........00000ddd0...",
            "........0dddd000d0..",
            "........0cccc0c0c033",
            ".......000000000d330",
            "000.000000000cccccd0",
            "0ff00888888880ccccd0",
            ".0ff0f888888f0cccd0.",
            "..00f0f8888f0ccddd0.",
            "....00ff88ff0ddd00..",
            "......0f88f00000....",
            "......0fff0.........",
            ".......0f0..........",
            ".......00...........",
            "....................",
        },
};

static s32 birdColor(s32 frame, s32 x, s32 y)
{
    if(x < 0 || y < 0 || x >= BirdSize || y >= BirdSize)
        return -1;

    const char pixel = Bird[frame][y][x];

    return pixel == '.' ? -1 : pixel <= '9' ? pixel - '0'
                                            : pixel - 'a' + 10;
}

// Over the black of the splash the black outline would be lost, so a white one
// goes around it.
static void drawBird(tic_mem* tic, s32 frame, s32 left, s32 top)
{
    for(s32 y = -1; y <= BirdSize; y++)
        for(s32 x = -1; x <= BirdSize; x++)
        {
            s32 color = birdColor(frame, x, y);

            if(color < 0 && (birdColor(frame, x - 1, y) >= 0 || birdColor(frame, x + 1, y) >= 0 ||
                             birdColor(frame, x, y - 1) >= 0 || birdColor(frame, x, y + 1) >= 0))
                color = tic_color_white;

            if(color >= 0)
                tic_api_rect(tic, left + x * BirdScale, top + y * BirdScale, BirdScale, BirdScale, (u8)color);
        }
}

static void printCenter(tic_mem* tic, const char* text, s32 y, u8 color)
{
    const s32 width = (s32)strlen(text) * TIC_FONT_WIDTH;
    tic_api_print(tic, text, (TIC80_WIDTH - width) / 2, y, color, true, 1, false);
}

static void chime(Start* start)
{
    sound_play(start->tic, &start->config->cart->bank0.sfx, 1);
}

static void stop_chime(Start* start)
{
    sound_stop(start->tic, 0);
}

// Takes the whole screen towards black, level 0 being black and FadeTicks what was
// drawn. The studio sets the palette after the splash has drawn, so what changes
// is the pixels: each colour becomes the palette's nearest to a darker one. In
// three steps, because with more of them a grey goes through green on its way.
static void fade(tic_mem* tic, const tic_palette* palette, s32 level)
{
    if(level >= FadeTicks)
        return;

    enum
    {
        Steps = 3
    };

    const s32 step = level * Steps / FadeTicks;
    u8 darker[TIC_PALETTE_SIZE];

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
    {
        const tic_rgb* from = &palette->colors[i];
        const tic_rgb to = {
            .r = (u8)(from->r * step / Steps),
            .g = (u8)(from->g * step / Steps),
            .b = (u8)(from->b * step / Steps),
        };

        darker[i] = (u8)tic_nearest_color(palette->colors, &to, TIC_PALETTE_SIZE);
    }

    u8* screen = tic->ram->vram.screen.data;

    for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
        tic_tool_poke4(screen, i, darker[tic_tool_peek4(screen, i)]);
}

// Flies in from the left, beating its wings, over the name and down to its last
// letter; then a hop, and two notes.
static void bird(tic_mem* tic, s32 time)
{
    enum
    {
        Left = 175,
        Top = 8,
        Distance = Left + BirdSize * BirdScale + BirdScale,
        Rise = 9,
        Beat = 4,
        HopTicks = 12,
    };

    if(time < FlyStart)
        return;

    if(time < LandTick)
    {
        static const u8 Wings[] = {BirdWingsUp, BirdWingsLevel, BirdWingsDown, BirdWingsLevel};

        // It slows down as it arrives, and the body goes up as the wings go down.
        const s32 rest = LandTick - time;
        const s32 beat = (time - FlyStart) / Beat % COUNT_OF(Wings);
        const s32 x = Left - Distance * rest * (rest + FlyTicks) / (2 * FlyTicks * FlyTicks);
        const s32 y = Top - Rise * 4 * rest * (FlyTicks - rest) / (FlyTicks * FlyTicks);
        const s32 lift = Wings[beat] == BirdWingsDown ? 1 : 0;

        drawBird(tic, Wings[beat], x, y - lift);
        return;
    }

    const s32 hop = time - LandTick;
    const s32 height = hop < HopTicks ? hop * (HopTicks - hop) / 9 : 0;

    // When the beak opens and when it shuts, counting from the first note.
    const s32 note = time - SingTick;
    const bool sings = (note >= 0 && note < 12) || (note >= 20 && note < 38);

    drawBird(tic, sings ? BirdSings : BirdStands, Left, Top - height);
}

// The name over four stripes, which cross the screen while the bird flies in.
static void logo(Start* start)
{
    static const char Name[] = "TICOTICO";
    static const u8 Stripes[] = {tic_color_red, tic_color_light_blue, tic_color_orange, tic_color_yellow};

    enum
    {
        Scale = 4,
        NameY = 50,
        StripesY = 80,
        StripeHeight = 3,
        Sweep = 50,
        Delay = 6,
    };

    tic_mem* tic = start->tic;
    const s32 time = start->ticks - TIC80_FRAMERATE;

    tic_api_cls(tic, tic_color_black);

    const s32 nameX = (TIC80_WIDTH - STRLEN(Name) * TIC_FONT_WIDTH * Scale) / 2;
    tic_api_print(tic, Name, nameX + 2, NameY + 2, tic_color_purple, true, Scale, false);
    tic_api_print(tic, Name, nameX, NameY, tic_color_red, true, Scale, false);

    // One after the other, each slowing down as it gets to the other side.
    for(s32 i = 0; i < COUNT_OF(Stripes); i++)
    {
        const s32 rest = CLAMP(Sweep - (time - i * Delay), 0, Sweep);
        tic_api_rect(tic, 0, StripesY + i * StripeHeight, TIC80_WIDTH - TIC80_WIDTH * rest * rest / (Sweep * Sweep), StripeHeight, Stripes[i]);
    }

    printCenter(tic, "version " TIC_RELEASE, 99, tic_color_light_grey);
    printCenter(tic, TIC_BASED_ON, 122, tic_color_grey);

    bird(tic, time);

    fade(tic, &start->config->cart->bank0.palette.vbank0, MIN(time + 1, LogoTicks - 1 - time));
}

void start_banner(char* text, u8* color)
{
    static const struct
    {
        const char* text;
        u8 color;
    } Header[] =
        {
            {"", tic_color_black},
            {" " TIC_NAME_FULL, tic_color_red},
            {" version " TIC_RELEASE, tic_color_light_grey},
            {" " TIC_COPYRIGHT, tic_color_grey},
        };

    memset(text, 0, STUDIO_TEXT_BUFFER_SIZE);
    memset(color, tic_color_black, STUDIO_TEXT_BUFFER_SIZE);

    for(s32 i = 0; i < COUNT_OF(Header); i++)
    {
        strcpy(&text[i * STUDIO_TEXT_BUFFER_WIDTH], Header[i].text);
        memset(&color[i * STUDIO_TEXT_BUFFER_WIDTH], Header[i].color, STUDIO_TEXT_BUFFER_WIDTH);
    }
}

Start* start_create(const StartDeps* deps)
{
    Start* start = calloc(1, sizeof(Start));

    if(start)
    {
        *start = (Start){
            .tic = deps->tic,
            .config = deps->config,
            .stages =
                {
                    {.fn = reset, .ticks = TIC80_FRAMERATE},
                    {.fn = logo, .ticks = SingTick},
                    {.fn = chime},
                    {.fn = logo, .ticks = LogoTicks - SingTick},
                    {.fn = stop_chime},
                },
        };
    }

    return start;
}

// A click, ENTER or ESC, and only once it is let go: the console would take a key
// still down for a new one.
static bool skipped(Start* start)
{
    tic_mem* tic = start->tic;
    const bool down = tic->ram->input.mouse.left || tic_api_key(tic, tic_key_return) || tic_api_key(tic, tic_key_escape);
    const bool released = start->skipping && !down;

    start->skipping = down;

    return released;
}

void start_tick(Start* start)
{
    // What is left is to stop the chime.
    if(skipped(start) && start->stage < COUNT_OF(start->stages))
        start->stage = COUNT_OF(start->stages) - 1;

    // A stage with no ticks runs in zero time — the two that start and stop the
    // chime — and the intro is over when there are none left.
    while(start->stage < COUNT_OF(start->stages) && start->stages[start->stage].ticks == 0)
    {
        start->stages[start->stage].fn(start);
        start->stage++;
    }

    if(start->stage >= COUNT_OF(start->stages))
    {
        start->done = true;
        return;
    }

    tic_api_cls(start->tic, TIC_COLOR_BG);

    Stage* stage = &start->stages[start->stage];
    stage->fn(start);

    if(stage->ticks > 0 && --stage->ticks == 0)
        start->stage++;

    start->ticks++;
}

bool start_done(const Start* start)
{
    return start->done;
}

void start_free(Start* start)
{
    free(start);
}
