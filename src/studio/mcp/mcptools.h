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

#include "mcptext.h"
#include "studio/jdoc.h"

#include <stdbool.h>

// What the server can do to the carts of a folder, one function a tool. They
// know nothing of the protocol: arguments come in and a text, with pictures at
// times, goes out.

typedef struct Tools Tools;

Tools* tools_new(const char* folder, const char* app);
void tools_free(Tools* tools);

// What a tool says. The pictures are items of the protocol's content, each
// after a comma.
typedef struct
{
    MText text;
    MText pictures;
} Answer;

s32 tools_count(void);

// The tool as the list of them has it, in JSON.
void tools_describe(s32 index, MText* out);

// The tool of a name, -1 for none.
s32 tools_find(const char* name);

// Does it, with `args` an object of the document or -1. False when it could
// not, and then the text says why and what to do.
bool tools_call(Tools* tools, s32 index, const JDoc* json, s32 args, Answer* answer);
