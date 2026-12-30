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
// (mcp.h) gives as they are: the files of a cart, the vVPU, and the names of
// the keys.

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

extern const char HelpFiles[];
extern const char HelpVpu[];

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
