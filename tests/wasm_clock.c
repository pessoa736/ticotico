/* The clock of old consoles in WASM: the cycles a module uses, counted without
 * changing what it does, a host that ends one that does not return, and bytes
 * that are no module.
 *
 * Target wasm-clock-test in cmake/tests.cmake; `ctest -R wasm-clock` runs it.
 */
#include "api/wasmmeter.h"
#include "core/core.h"
#include "cart.h"
#include "script.h"
#include "tools.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char Error[1024];
static char Trace[1024];

static void onTrace(void* data, const char* text, u8 color)
{
    (void)data;
    (void)color;
    snprintf(Trace, sizeof Trace, "%s", text);
}

static void onError(void* data, const char* message)
{
    (void)data;

    if(!*Error)
        snprintf(Error, sizeof Error, "%s", message);
}

static u64 onCounter(void* data)
{
    (void)data;
    return 0;
}

static u64 onFreq(void* data)
{
    (void)data;
    return 1;
}

static void tick(tic_mem* tic, s32 frames)
{
    static tic_tick_data data = {
        .error = onError,
        .trace = onTrace,
        .counter = onCounter,
        .freq = onFreq,
    };

    for(s32 i = 0; i < frames && !*Error; i++)
        tic_core_tick(tic, &data);
}

static void start(tic_mem* tic, const char* clock)
{
    Error[0] = Trace[0] = '\0';
    tic_api_reset(tic);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "-- script: wasm\n%s", clock);
}

// A module whose TIC is this code, locals first, small enough for its sizes to
// be a byte each.
static u32 makeModule(u8* out, const u8* body, u32 size)
{
    static const u8 Head[] = {
        0, 'a', 's', 'm', 1, 0, 0, 0,    //
        1, 4, 1, 0x60, 0, 0,             // a type: takes and gives nothing
        3, 2, 1, 0,                      // a function of it
        7, 7, 1, 3, 'T', 'I', 'C', 0, 0, // which is TIC
    };

    assert(size + 2 < 0x80);

    const u8 code[] = {10, (u8)(size + 2), 1, (u8)size};

    memcpy(out, Head, sizeof Head);
    memcpy(out + sizeof Head, code, sizeof code);
    memcpy(out + sizeof Head + sizeof code, body, size);

    return (u32)(sizeof Head + sizeof code) + size;
}

static void setModule(tic_mem* tic, const u8* body, u32 size)
{
    memset(&tic->cart, 0, sizeof tic->cart);
    tic->cart.binary.size = makeModule((u8*)tic->cart.binary.data, body, size);
}

// for(i = 0; ++i < 1000;): an addition, a comparison and a branch a turn
static const u8 Loop[] = {
    1, 1, 0x7f,                      //
    0x03, 0x40,                      // loop
    0x20, 0, 0x41, 1, 0x6a, 0x22, 0, // i += 1
    0x41, 0xe8, 0x07, 0x49, 0x0d, 0, // if(i < 1000) again
    0x0b, 0x0b,                      //
};

static const u8 Branches[] = {
    0,                                                    //
    0x41, 0, 0x04, 0x40,                                  // if(0): 1
    0x41, 5, 0x41, 6, 0x6c, 0x1a,                         // not run
    0x05,                                                 // else
    0x41, 1, 0x41, 2, 0x6a, 0x41, 3, 0x6a, 0x1a,          // 2
    0x0b,                                                 //
    0x02, 0x40, 0x0c, 0,                                  // a jump out of a block: 1
    0x02, 0x40, 0x41, 1, 0x41, 1, 0x6a, 0x1a, 0x0b,       // dead, with a block in it
    0x0b,                                                 //
    0x02, 0x40, 0x02, 0x40, 0x41, 7, 0x0e, 1, 0, 1, 0x0b, // a table that jumps past the next: 1
    0x41, 1, 0x41, 1, 0x6a, 0x1a, 0x0b,                   //
    0x41, 9, 0x41, 9, 0x6a, 0x1a,                         // 1
    0x0f, 0x00, 0x0b,                                     // return: 1
};

static const u8 Endless[] = {0, 0x03, 0x40, 0x0c, 0, 0x0b, 0x0b};

static void testCount(tic_mem* tic)
{
    const struct
    {
        const u8* body;
        u32 size;
        u64 cycles;
    } Cases[] = {{Loop, sizeof Loop, 3000}, {Branches, sizeof Branches, 7}};

    tic_core* core = (tic_core*)tic;
    static volatile bool stop = false;

    for(size_t i = 0; i < COUNT_OF(Cases); i++)
        for(s32 asked = 0; asked < 2; asked++)
        {
            setModule(tic, Cases[i].body, Cases[i].size);
            core->stop = asked ? &stop : NULL;
            start(tic, "-- clock: 3.58\n");

            for(s32 frame = 0; frame < 3; frame++)
            {
                tick(tic, 1);
                assert(!*Error && !*Trace);
                assert(core->clock.budget == 59667 && core->clock.used == Cases[i].cycles);
            }
        }

    core->stop = NULL;

    // a tenth of the clock's tenth: each TIC pays with the frames after it
    setModule(tic, Loop, sizeof Loop);
    start(tic, "-- clock: 0.0358\n");
    tick(tic, 60);
    assert(!*Error && core->clock.budget == 597);
    assert(core->clock.skipped >= 45 && core->clock.skipped <= 50);

    // without the line it runs free
    start(tic, "");
    tick(tic, 3);
    assert(!*Error && core->clock.budget == 0 && core->clock.used == 0);

    puts("wasm clock count ok");
}

static void testStop(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    static volatile bool stop = true;

    core->stop = &stop;
    setModule(tic, Endless, sizeof Endless);
    start(tic, "");
    tick(tic, 1);
    assert(strstr(Error, "did not end in time"));

    core->stop = NULL;
    puts("wasm clock stop ok");
}

static const tic_script* wasmScript(void)
{
    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, "wasm") == 0)
            return *it;

    return NULL;
}

// The demo does the same with the counter as without it.
static void testDemo(tic_mem* tic)
{
    const tic_script* wasm = wasmScript();
    static u8 data[TIC_BINARY_SIZE * 4];
    const s32 size = tic_tool_unzip(data, sizeof data, wasm->demo.data, wasm->demo.size);
    assert(size > 0);

    static u8 screens[2][sizeof(tic_vram)];

    for(s32 i = 0; i < 2; i++)
    {
        tic_cart_load(&tic->cart, data, size);
        start(tic, i ? "-- clock: 1000\n" : "");
        tick(tic, 30);
        assert(!*Error && !*Trace);
        assert((((tic_core*)tic)->clock.used > 0) == (i == 1));
        memcpy(screens[i], &tic->ram->vram, sizeof screens[i]);
    }

    assert(memcmp(screens[0], screens[1], sizeof screens[0]) == 0);

    puts("wasm clock demo ok");
}

static void meterBytes(const u8* bytes, u32 size)
{
    // a copy of its own size, for the sanitizer to see a byte past it
    u8* copy = malloc(size ? size : 1);
    assert(copy);
    memcpy(copy, bytes, size);

    for(u32 limit = 0; limit < 2; limit++)
    {
        const WasmMeter meter = wasm_meter(copy, size, limit * 1000);
        assert(!meter.data == !meter.size);
        free(meter.data);
    }

    free(copy);
}

static void testBytes(tic_mem* tic)
{
    static u8 module[128];
    const struct
    {
        const u8* body;
        u32 size;
    } Bodies[] = {{Loop, sizeof Loop}, {Branches, sizeof Branches}, {Endless, sizeof Endless}};

    for(size_t i = 0; i < COUNT_OF(Bodies); i++)
    {
        const u32 size = makeModule(module, Bodies[i].body, Bodies[i].size);

        for(u32 cut = 0; cut < size; cut++)
            meterBytes(module, cut);

        for(u32 at = 0; at < size; at++)
        {
            const u8 was = module[at];

            for(s32 value = 0; value < 256; value++)
            {
                module[at] = (u8)value;
                meterBytes(module, size);
            }

            module[at] = was;
        }
    }

    assert(!wasm_meter(NULL, 0, 0).data);

    // a vector instruction, which wasm3 has none of: the cart says it is not
    // counted before it says what is wrong with it
    static const u8 Vector[] = {0, 0xfd, 0x0c, 0x0b};
    setModule(tic, Vector, sizeof Vector);
    start(tic, "-- clock: 3.58\n");
    tick(tic, 1);
    assert(strstr(Trace, "runs free") && ((tic_core*)tic)->clock.budget == 0);

    puts("wasm clock bytes ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testCount(tic);
    testStop(tic);
    testDemo(tic);
    testBytes(tic);

    tic_core_close(tic);
    puts("wasm clock tests passed");
    return 0;
}
