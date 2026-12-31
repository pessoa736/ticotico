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

#pragma once

#include "script.h"
#include "tic.h"

#include <stddef.h>

// C in a cart: the source stays in the code chunk, the clang of the PC
// compiles it to WebAssembly, and the module goes into the binary chunk,
// where the WASM runtime runs it. A module carries the hash of the source it
// came from, so a run compiles only when the source changed, and a cart that
// came with its module runs without any compiler.
//
// Rust in a cart is the same, with the rustc of the PC and no cargo: the main
// file, or the first .rs file of a cart in another language, is the crate, and
// the cart's other .rs files are its modules (mod enemy;).

enum
{
    CCOMPILE_FILES = 64,
    CCOMPILE_NAME = 48,
};

typedef enum
{
    CLanguage_None,
    CLanguage_C,
    CLanguage_Rust,
} CLanguage;

typedef struct
{
    char name[CCOMPILE_NAME]; // main.c or main.rs for the main file
    const char* text;         // inside the cart's code
    s32 size;
    s32 firstLine; // the cart's line it starts on, from 0
    bool header;   // a .h file: included, not compiled
    bool rust;     // Rust, else C
} CSource;

// The C and Rust files of a cart's code: the main file when the cart is in
// one of them, every .c, .h and .rs file. Returns how many.
s32 ccompile_sources(const char* code, const tic_script* main, CSource* sources, s32 max);

// The language that needs a compiler, and what to call it, its compiler, and
// what the PC needs to have for it; where no compiler can be called, that.
CLanguage ccompile_language(const tic_cartridge* cart, const tic_script* main);
const char* ccompile_name(CLanguage language);
const char* ccompile_compiler(CLanguage language);
const char* ccompile_needs(CLanguage language);

// What a source may not do, as it would reach the PC. C: include anything but
// tic80.h, the cart's own .h files and the compiler's freestanding headers,
// or ask the PC whether a file is there. Rust: include!, env! and the like,
// and the attributes that name files. Also a cart with both, as it has one
// module. NULL when all is right, else a message naming the cart's line, in
// error.
const char* ccompile_check(const CSource* sources, s32 count, char* error, size_t size);

// The sources' hash, with the compiler's options: a module made from them
// carries it. A release is for a cart that leaves the studio: rustc takes four
// times longer, for a smaller module.
u64 ccompile_hash(const CSource* sources, s32 count, bool release);

// The hash a module carries, 0 for none.
u64 ccompile_module_hash(const u8* module, s32 size);

// The module with the hash, at its end: the new size, 0 when it would not fit
// in capacity.
s32 ccompile_add_hash(u8* module, s32 size, s32 capacity, u64 hash);

// The cart has C or Rust, and its module was not made from the source it has
// now; or, for a release, was not made as one. A release runs as well.
bool ccompile_needed(const tic_cartridge* cart, const tic_script* main, bool release);

// The same, without waiting: begin starts the compiler (NULL when it can't, and
// output says why), poll is true once it ended, and end puts the module in
// the cart, or says why not in output, freeing the job. A cart whose
// source changed meanwhile gets nothing. cancel stops it.
typedef struct CCompileJob CCompileJob;

CCompileJob* ccompile_begin(const tic_cartridge* cart, const tic_script* main, bool release, char* output, size_t size);
bool ccompile_poll(CCompileJob* job);
bool ccompile_end(CCompileJob* job, tic_cartridge* cart, const tic_script* main, char* output, size_t size);
void ccompile_cancel(CCompileJob* job);

// Compiles the cart's C or Rust into its binary chunk. False when it could not:
// output then says why, with the compiler's messages, their lines the cart's
// ("cart:12:5: error: ..."). Only where the studio runs on a PC.
bool ccompile_run(tic_cartridge* cart, const tic_script* main, bool release, char* output, size_t size);

// The compilers that came inside the program, unpacked in libs, are the ones to
// call from now on; folder is where they can keep their own, "compilers", which
// is emptied every time. Without them in libs, nothing changes.
void ccompile_bundle(const char* libs, const char* folder);

// There is a compiler of the language that this can call.
bool ccompile_available(CLanguage language);
