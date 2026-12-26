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

#include "api.h"
#include "text.h"

#include <stdbool.h>

// The code editor's search model: the outline, the bookmarks, goto and the
// plain-text search. It answers data; the editor owns the sidebar, the caret
// and the screen, and the module links without the studio.

typedef struct
{
    tic_outline_item* items;
    s32 size;

} CodeItems;

bool isFilterMatch(const char* buffer, s32 size, const char* filter);

// The language's outline, minus the items in comments, matching the filter and
// sorted by position. The caller owns the items.
void code_outline(Text* text, const char* filter, CodeItems* items);

// Every bookmark comment line, in buffer order; the item points at the note.
void code_bookmarks(Text* text, CodeItems* items);

// The note position of the nearest bookmark line in the given direction, or
// NULL at the edge of the buffer.
const char* code_bookmark_prev(Text* text, const char* from);
const char* code_bookmark_next(Text* text, const char* from);

// The first byte of the line the goto popup names, clamped the way the editor
// clamps it; `line` is the resolved 0-based line.
const char* code_goto_line(Text* text, const char* lineText, s32* line);

// The first occurrence at or after `from`, or none; the wrapping is the
// caller's.
const char* code_search_down(const char* start, const char* from, const char* needle);
const char* code_search_up(const char* start, const char* from, const char* needle);

// The next occurrence inside [start, end), or the previous one, going around at
// the edge. `from` is where the search begins: a match there is the next one,
// and never the previous.
const char* code_search_around(const char* start, const char* end, const char* from, const char* needle, bool reverse);

// How many occurrences [start, end) has, counted from its start without
// overlaps; `current` is the 1-based place of the one at `at`, or 0.
s32 code_search_count(const char* start, const char* end, const char* needle, const char* at, s32* current);

// Replaces every occurrence inside [start, end) and moves `end` with the text.
// Returns how many, or -1 with nothing changed when the text would not fit. The
// caret, the colours and the history are the caller's.
s32 code_replace_all(Text* text, s32 start, s32* end, const char* needle, const char* with);
