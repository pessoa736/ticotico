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

#include "tic.h"

// The parts of the help the console prints and the server an assistant talks to
// (mcp.h) gives as they are: the pages and the names of the keys.

// What each version brought, the newest first, for the `news` command. A
// change that a person will notice comes with a row here. The first one after a
// release starts a version of its own: it gets the NULL, and the one that had it
// gets the date of its release.
typedef struct
{
    const char* version; // of the first row of a version; NULL is this build's
    bool first;
    bool fix;
    const char* title; // one line of the console
    const char* text;
} HelpNewsRow;

extern const HelpNewsRow HelpNews[];
extern const s32 HelpNewsCount;

// The pages of the help: what Ticotico adds, a subject each. The console prints
// them, `export help` writes them, the GUIDES menu lists them, and an assistant
// reads them (mcp.h).
// clang-format off
#define HELP_PAGE_LIST(macro)                                            \
    macro(files, "FILES", "several files in one cart")                   \
    macro(project, "PROJECT", "the cart as a folder of text files")      \
    macro(editor, "EDITOR", "names, colors and jumps in the code")       \
    macro(check, "CHECK", "errors shown while you type")                 \
    macro(git, "GIT", "the versions of a cart, and a site to keep them") \
    macro(c, "C", "carts in C")                                          \
    macro(rust, "RUST", "carts in Rust")                                 \
    macro(rhai, "RHAI", "carts in Rhai")                                 \
    macro(clock, "CLOCK", "the 3.58 MHz of an old console")              \
    macro(vpu, "VPU", "thousands of vectors at once")                    \
    macro(vpuregs, "VPU REGISTERS", "the vVPU by peek and poke")
// clang-format on

typedef struct
{
    const char* name;
    const char* label; // in the menu
    const char* about; // in one line
    const char* text;
} HelpPage;

enum
{
#define HELP_PAGE(name, label, about) HelpPage_##name,
    HELP_PAGE_LIST(HELP_PAGE)
#undef HELP_PAGE
        HELP_PAGES
};

extern const HelpPage HelpPages[HELP_PAGES];

enum
{
    HELP_KEYS = 94,
};

typedef struct
{
    s32 code;
    const char* key;
} HelpKey;

extern const HelpKey HelpKeys[HELP_KEYS];
