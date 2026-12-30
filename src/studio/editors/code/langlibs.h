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

struct tic_script;

// The library each language brings to a cart, as it is there: what a cart can
// not use (os.execute, dofile) is not in it. tests/conformance/libs.c asks
// the languages themselves whether each name exists.

typedef struct
{
    // The object: "math", or "vec()" for what a call of vec returns. NULL for
    // the names used alone, as pairs.
    const char* owner;

    // "floor(x)" for a function, "pi" for the rest; NULL ends the list.
    const char* const* names;

    // What it also is: "vec()" for "vec().norm()". NULL for none.
    const char* same;

} LangLib;

// The libraries of a language, ended by one with no names and no `same`; never NULL.
const LangLib* lang_libs(const struct tic_script* script);

// The letters of a library name before its parameters.
s32 lang_lib_size(const char* name);
