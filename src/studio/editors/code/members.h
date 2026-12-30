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

#include "suggest.h"

// What a name after a dot can be: the fields of the object before it. It reads
// the cart's files once into a graph: every object has its fields, and links to
// the objects it was made from. `local e = Enemy.new()` gives e what Enemy has,
// `table.insert(list, e)` gives list[1] what e has, and `self` is the object of
// the method around it. It does not run or check anything; an object it knows
// nothing about has no fields.
//
// Lua, JavaScript and TypeScript are read with their scopes, Python, Ruby, C,
// Rust, MoonScript and the other languages with braces more loosely. The
// language's own libraries are in it too (langlibs.h).

typedef struct Members Members;

Members* members_new(void);
void members_free(Members* members);

// Reads the sources, the open file first.
void members_index(Members* members, const struct tic_script* script, const SuggestSource* sources, s32 count);

typedef struct
{
    const char* name; // `size` letters
    s32 size;
    SuggestKind kind;
    const char* detail; // a library function with its parameters, or NULL
    s32 file;           // the source it is in, -1 for the library
    s32 distance;       // 0 for the object's own, more for what it got from another

} Member;

typedef void (*MemberFound)(void* data, const Member* member);

// The fields of the object before `word`, an offset in the open file's `text`
// of `size` letters: the text as it is now, which can have a few letters more
// than the one read. False when the object is not known.
bool members_at(Members* members, const char* text, s32 size, s32 word, MemberFound found, void* data);

// Every field of every object.
void members_all(const Members* members, MemberFound found, void* data);
