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

#include "mcptext.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void mtext_free(MText* text)
{
    free(text->data);
    *text = (MText){0};
}

// Room for `size` more bytes and the zero.
static bool grow(MText* text, size_t size)
{
    if(text->size + size + 1 > text->capacity)
    {
        size_t capacity = text->capacity ? text->capacity : 256;

        while(capacity < text->size + size + 1)
            capacity *= 2;

        char* data = realloc(text->data, capacity);

        if(!data)
        {
            text->failed = true;
            return false;
        }

        text->data = data;
        text->capacity = capacity;
    }

    return true;
}

void mtext_put(MText* text, const char* data, size_t size)
{
    if(!grow(text, size))
        return;

    memcpy(text->data + text->size, data, size);
    text->size += size;
    text->data[text->size] = '\0';
}

void mtext_add(MText* text, const char* string)
{
    mtext_put(text, string, strlen(string));
}

void mtext_format(MText* text, const char* format, ...)
{
    va_list args;

    va_start(args, format);
    const int size = vsnprintf(NULL, 0, format, args);
    va_end(args);

    if(size < 0 || !grow(text, (size_t)size))
        return;

    va_start(args, format);
    vsnprintf(text->data + text->size, (size_t)size + 1, format, args);
    va_end(args);
    text->size += (size_t)size;
}

// The bytes of the character at `c`, 0 when they are not one.
static s32 characterSize(const u8* c)
{
    const s32 size = *c < 0x80 ? 1 : *c >= 0xc2 && *c < 0xe0 ? 2
                                 : *c >= 0xe0 && *c < 0xf0   ? 3
                                 : *c >= 0xf0 && *c < 0xf5   ? 4
                                                             : 0;

    for(s32 i = 1; i < size; i++)
        if((c[i] & 0xc0) != 0x80)
            return 0;

    // the forms UTF-8 has no use for: a longer way to write a character, and
    // the halves of UTF-16
    if((*c == 0xe0 && c[1] < 0xa0) || (*c == 0xed && c[1] >= 0xa0) || (*c == 0xf0 && c[1] < 0x90) || (*c == 0xf4 && c[1] >= 0x90))
        return 0;

    return size;
}

void mtext_json(MText* text, const char* string)
{
    mtext_add(text, "\"");

    for(const u8* c = (const u8*)string; *c;)
    {
        const s32 size = characterSize(c);

        if(size == 0)
            mtext_add(text, "?");
        else if(*c == '"' || *c == '\\')
            mtext_format(text, "\\%c", *c);
        else if(*c == '\n')
            mtext_add(text, "\\n");
        else if(*c == '\t')
            mtext_add(text, "\\t");
        else if(*c < 0x20)
            mtext_format(text, "\\u%04x", *c);
        else
            mtext_put(text, (const char*)c, (size_t)size);

        c += size ? size : 1;
    }

    mtext_add(text, "\"");
}

void mtext_base64(MText* text, const u8* data, size_t size)
{
    static const char Digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    if(!grow(text, (size + 2) / 3 * 4))
        return;

    char* out = text->data + text->size;

    for(size_t i = 0; i < size; i += 3)
    {
        const u32 bits = (u32)data[i] << 16 | (i + 1 < size ? (u32)data[i + 1] << 8 : 0) | (i + 2 < size ? data[i + 2] : 0);

        *out++ = Digits[bits >> 18];
        *out++ = Digits[bits >> 12 & 63];
        *out++ = i + 1 < size ? Digits[bits >> 6 & 63] : '=';
        *out++ = i + 2 < size ? Digits[bits & 63] : '=';
    }

    *out = '\0';
    text->size = (size_t)(out - text->data);
}

const char* mtext_string(const MText* text)
{
    return text->data ? text->data : "";
}
