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

// The wiki inside the program: the pages of wiki/, the same files that make the
// one on GitHub. This is the reader without its screen: which pages there are,
// a page laid out in lines, and the search. It knows the markdown the pages
// use, and nothing else of it: headings, paragraphs, lists, tables, code,
// links to a page, to a part of it and to a site.

enum
{
    WIKI_NAME = 64,    // of a page, or of a part of one
    WIKI_TARGET = 256, // where a link goes
    WIKI_LANG = 16,    // of a block of code
};

typedef struct
{
    const char* name;  // as in a link: "Files in a cart"
    const char* text;  // its markdown
    const char* group; // the name of the group it starts in the list, or NULL
} WikiPage;

// The pages of the program, in the order of the list. The first is Home. The one
// called "Reference" is empty until its text is set: the console writes it, from
// the same tables as `help`.
const WikiPage* wiki_pages(s32* count);
// Keeps `markdown`, which has to stay there.
void wiki_set_reference(const char* markdown);

// The page called `name`, with spaces or dashes, in any case; -1 when there is none.
s32 wiki_page(const WikiPage* pages, s32 count, const char* name);

typedef enum
{
    WIKI_PLAIN,
    WIKI_STRONG,
    WIKI_CODE,
    WIKI_LINK,
    WIKI_TITLE, // of a part, by the level of its line
    WIKI_FAINT, // the mark of a list, the name of a column
    WIKI_BLOCK, // a line of a block of code
} WikiStyle;

typedef struct
{
    s32 text; // in the page's own text
    s32 size;
    s32 x;
    s32 width;
    WikiStyle style;
    s32 link; // -1 when it is none
} WikiSpan;

typedef struct
{
    s32 span;
    s32 spans;
    s32 block;  // the block of code it is of, or -1
    s32 level;  // of a title, from 1; 0 for the rest
    s32 source; // where its text starts in the markdown
} WikiLine;

typedef struct
{
    s32 line;   // its first one
    s32 lines;  // how many it has
    s32 source; // where its text starts in the markdown
    bool narrow;
    char lang[WIKI_LANG];
    char* text;
} WikiBlock;

typedef struct
{
    char target[WIKI_TARGET];
} WikiLink;

typedef struct
{
    char* text;
    s32 size;

    WikiLine* line;
    s32 lines;
    WikiSpan* span;
    s32 spans;
    WikiBlock* block;
    s32 blocks;
    WikiLink* link;
    s32 links;
} WikiDoc;

// How wide things are, in the pixels of who draws. Code has one width a letter:
// `code`, and `narrow` for a block with a line that `code` would not fit.
typedef struct
{
    s32 width;
    s32 space;
    s32 indent;
    s32 code;
    s32 narrow;
    s32 (*measure)(void* data, const char* text, s32 size);
    void* data;
} WikiMetrics;

WikiDoc* wiki_layout(const char* markdown, const WikiMetrics* metrics);
void wiki_free(WikiDoc* doc);

// The line of a part by its anchor, "where-the-carts-are"; -1 when it is not there.
s32 wiki_anchor(const WikiDoc* doc, const char* anchor);
// The line that has the byte `source` of the markdown.
s32 wiki_line_at(const WikiDoc* doc, s32 source);

typedef enum
{
    WIKI_HIT_PAGE,
    WIKI_HIT_PART,
    WIKI_HIT_LINE,
} WikiHitKind;

typedef struct
{
    WikiHitKind kind;
    s32 page;
    s32 source;           // where it is in the page's markdown
    s32 score;            // the best first
    char part[WIKI_NAME]; // the title over it, empty at the top of a page
    char text[128];       // the line, with no marks
} WikiHit;

// The lines that have every word of `query`, whatever the case: first what is
// called that, a function, a page or a part, then the rest. Returns how many were found, `max` at most.
s32 wiki_search(const WikiPage* pages, s32 count, const char* query, WikiHit* hits, s32 max);

// The place that explains `word`, a name in the code: the page called that, its row
// in a table, or the part. False when no page has it for a name.
bool wiki_lookup(const WikiPage* pages, s32 count, const char* word, WikiHit* hit);
