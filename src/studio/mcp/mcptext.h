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

#include <stdbool.h>
#include <stddef.h>

// A text that grows, for the answers. Without memory it stays as it was and
// says so in `failed`: the callers look once, at the end.
typedef struct
{
    char* data;
    size_t size;
    size_t capacity;
    bool failed;
} MText;

void mtext_free(MText* text);
void mtext_put(MText* text, const char* data, size_t size);
void mtext_add(MText* text, const char* string);

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void
mtext_format(MText* text, const char* format, ...);

// The string as JSON, with its quotes. What is not UTF-8, as in a cart of
// before it, shows as "?".
void mtext_json(MText* text, const char* string);
void mtext_base64(MText* text, const u8* data, size_t size);

// What is there, never NULL.
const char* mtext_string(const MText* text);
