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

typedef struct
{
    void (*fn)(Start*);
    s32 ticks;

} Stage;

// Long enough to read, and the console says the same right after.
enum
{
    LogoTicks = TIC80_FRAMERATE * 3 / 2,
};

struct Start
{
    tic_mem* tic;
    const StudioConfig* config;

    Stage stages[4];
    s32 stage;
    s32 ticks;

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

// The tico-tico, the bird the program is named after: beak shut and beak open,
// a palette colour to a letter. The carts of "new" have the same two in their
// tiles, over colour 14, which is why the bird does without it.
enum
{
    BirdSize = 16,
    BirdScale = 2,
    BirdFrames = 2,
};

static const char* const Bird[BirdFrames][BirdSize] =
    {
        {
            "................",
            "......00000.....",
            ".....0dddd00....",
            "....00000ddd0...",
            "....0dddd000d0..",
            "....0cccc0c0c033",
            "....00000000d330",
            "...0888dcccccd0.",
            "..0888880cccc0..",
            ".0f888f880cccd0.",
            "0f8f8f8f80cccd0.",
            "0ff8f8f8f0cccd0.",
            "00fff8ff0ccdd0..",
            "ff0ffff0ddd00...",
            "0..00000000.....",
            "......0..0......",
        },
        {
            "................",
            "......00000.....",
            ".....0dddd00....",
            "....00000ddd0.33",
            "....0dddd000d330",
            "....0cccc0c0c00.",
            "....00000000d330",
            "...0888dcccccd0.",
            "..0888880cccc0..",
            ".0f888f880cccd0.",
            "0f8f8f8f80cccd0.",
            "fff8f8f8f0cccd0.",
            "f0fff8ff0ccdd0..",
            "000ffff0ddd00...",
            "...00000000.....",
            "......0..0......",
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

// The name over four stripes, which cross the screen while the bird comes down
// to stand on the last letter and sings.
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
        Sweep = 12,
        BirdX = 183,
        BirdY = 14,
        Drop = 20,
        Song = 8,
    };

    tic_mem* tic = start->tic;
    const s32 time = LogoTicks - start->stages[start->stage].ticks;

    tic_api_cls(tic, tic_color_black);

    const s32 nameX = (TIC80_WIDTH - STRLEN(Name) * TIC_FONT_WIDTH * Scale) / 2;
    tic_api_print(tic, Name, nameX + 2, NameY + 2, tic_color_purple, true, Scale, false);
    tic_api_print(tic, Name, nameX, NameY, tic_color_red, true, Scale, false);

    for(s32 i = 0; i < COUNT_OF(Stripes); i++)
        tic_api_rect(tic, 0, StripesY + i * StripeHeight, TIC80_WIDTH * MIN(time + 1, Sweep) / Sweep, StripeHeight, Stripes[i]);

    printCenter(tic, "version " TIC_RELEASE, 99, tic_color_light_grey);
    printCenter(tic, TIC_BASED_ON, 122, tic_color_grey);

    // It lands slowing down, and opens the beak only once it stands.
    const s32 left = MAX(Drop - time, 0);
    const s32 frame = left ? 0 : (time - Drop) / Song % BirdFrames;

    drawBird(tic, frame, BirdX + left * left / 8, BirdY - left * left / 5);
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
                    {.fn = chime},
                    {.fn = logo, .ticks = LogoTicks},
                    {.fn = stop_chime},
                },
        };
    }

    return start;
}

void start_tick(Start* start)
{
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
