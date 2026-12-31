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
#include "studio/editors/code/code.h"
#include "studio/mouse.h"
#include "studio/wiki.h"

// The wiki's screen: a page to read, with its links and its examples, and over it
// the list of the pages, which is also the search: with nothing typed it has every
// page, and with something, what has it. An example goes to the clipboard, and a
// whole cart runs from here.

typedef struct WikiScreen WikiScreen;

typedef struct
{
    void* host;
    tic_mem* tic;
    MouseState* mouse;

    // a page in the browser; NULL where there is none
    void (*openPage)(void* host, const char* url);
    // a new cart with this code, running
    void (*run)(void* host, const tic_script* script, const char* code);
    // back to where the wiki was opened from
    void (*leave)(void* host);
    // the page of the reference, which is the caller's to free
    char* (*reference)(void* host);

} WikiDeps;

typedef struct
{
    struct
    {
        bool pointerOwned;
        bool captured; // the keys are someone else's this frame

    } frame;

    s32 editorTop;
    CodeTheme theme;

} WikiView;

enum
{
    WIKI_HISTORY = 32,
    WIKI_HITS = 48,
    WIKI_QUERY = 40,
};

typedef enum
{
    WIKI_TO_LINK, // its index
    WIKI_TO_COPY, // the block of code's
    WIKI_TO_RUN,
} WikiTargetKind;

// Something to press in a page, in the order of the page.
typedef struct
{
    WikiTargetKind kind;
    s32 index;
    tic_rect rect; // in the page; a link's is its first piece
} WikiTarget;

// A part of the screen that is longer than it, moved by the wheel, by the keys
// and by a finger.
typedef struct
{
    s32 pos;
    s32 grabbed; // where it was when the finger came down
    bool held;
    bool dragged; // far enough not to be a press
} WikiScroll;

typedef struct
{
    s32 page;
    s32 pos;
} WikiPlace;

// A row of the list: a page, what was found, or, with none, the name of a group.
typedef struct
{
    s32 page;
    s32 hit;
    s32 y;
    s32 height;
} WikiRow;

struct WikiScreen
{
    WikiDeps deps;
    const WikiView* view;
    tic_mem* tic;

    const WikiPage* pages;
    s32 count;
    char* reference;

    s32 page; // -1 before the first one
    WikiDoc* doc;
    s32* top; // of each line of the page
    s32 height;
    WikiScroll scroll;
    WikiTarget* target;
    s32 targets;
    s32 focus;          // of them, by the keyboard; -1 is none
    CodeState** colors; // of each block of code, NULL when it is no language's

    WikiPlace back[WIKI_HISTORY];
    s32 backs;

    struct
    {
        bool open;
        char query[WIKI_QUERY];
        WikiHit hit[WIKI_HITS];
        s32 hits;
        WikiRow* row;
        s32 rows;
        s32 height;
        s32 selected;
        WikiScroll scroll;
    } list;

    s32 copied; // the block just copied, -1 when it is long ago
    s32 copiedTicks;
    s32 ticks;
};

void initWikiScreen(WikiScreen* screen, const WikiDeps* deps);
void freeWikiScreen(WikiScreen* screen);
void wikiscreen_set_view(WikiScreen* screen, const WikiView* view);
void wikiscreen_tick(WikiScreen* screen);
// The first page, when there is none open yet.
void wikiscreen_enter(WikiScreen* screen);
// ESC: closes the list; false when there is nothing to close.
bool wikiscreen_escape(WikiScreen* screen);

// Opens the page called `text`, "Page#part" too; or the best place for that word,
// or the list with what has it.
void wikiscreen_open(WikiScreen* screen, const char* text);
