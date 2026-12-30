#pragma once

#include "tic80_types.h"

// The cycle counter of the old consoles' clock (core.h), put into a WASM
// module when it is loaded: each run of instructions without a branch adds its
// cycles to a global of its own before it starts. The module in the cart stays
// as it is, and one that runs free is not touched.

typedef struct
{
    u8* data; // malloc'd, NULL when the module could not be counted
    u32 size;

    // the 64-bit counter, by its index
    u32 global;

    // the function the module calls at its loops and its functions' starts when
    // the counter is past the limit, for the host to put in; it takes and gives
    // nothing. It is there only with a limit.
    u32 function;
} WasmMeter;

// A limit above 0 makes a module that does not return ask its host each time
// it is past that many cycles. The bytes may be anything: a module that is not
// well formed, or uses what wasm3 does not know, is not counted.
WasmMeter wasm_meter(const u8* wasm, u32 size, u32 limit);
