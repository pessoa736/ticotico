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

#include "langlibs.h"
#include "members.h"

#include <ctype.h>

// The inside of members.h: the graph, which membersread.c fills from the texts
// and members.c answers from.

enum
{
    NodesMax = 65536,
    LinksMax = 65536,
    FieldsMax = 16384,

    NodeSlots = 32768, // a power of two

    Root = 1, // its children are the global names
};

// An object, by the name it has in the one it is in: `player.pos` is the child
// `pos` of `player`. What a call gives is the child `()`, an item of a list
// `[]`, and the first parameter `#0`.
typedef struct
{
    u32 name;
    s32 parent;
    s32 hashNext;
    s32 child;   // the first one
    s32 sibling; // the next one of the same parent
    s32 link;    // the first of what it also is
    s32 field;   // when it was seen as a field, or -1
    s32 lib;     // the library names it has, or -1

} Node;

typedef struct
{
    s32 to;
    s32 next;

} Link;

typedef struct
{
    char name[SUGGEST_NAME];
    u8 kind;
    u8 file;

} Field;

// A name of the open file and the letters where it means that object.
typedef struct
{
    u32 name;
    s32 node;
    s32 start;
    s32 end;

} Binding;

struct Members
{
    Node* nodes;
    s32 nodeCount;
    s32 nodeSize;
    s32* slots;

    Link* links;
    s32 linkCount;
    s32 linkSize;

    Field* fields;
    s32 fieldCount;
    s32 fieldSize;

    Binding* bindings;
    s32 bindingCount;
    s32 bindingSize;

    const LangLib* libs;
    s32 language; // Language of the open file
    s32 textSize; // of the open file when it was read
};

typedef enum
{
    LangOther,
    LangLua,
    LangJs, // and TypeScript
    LangPython,
    LangRuby,
    LangMoon,
    LangC,
    LangRust,
    LangSquirrel,
    LangWren,

} Language;

// The letters of a name, in the texts of every language.
static inline bool isBlank(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static inline bool wordStart(char c)
{
    return isalpha((u8)c) || c == '_' || c == '$';
}

static inline bool wordChar(char c)
{
    return isalnum((u8)c) || c == '_' || c == '$';
}

Language members_language(const struct tic_script* script);

// The hash of a name, with which the graph and the texts are compared.
u32 members_hash(const char* name, s32 size);
u32 members_hash_text(const char* name);

// Room in `data` for the item `count`, up to `max`. False when there is none.
bool members_grow(void** data, s32* size, s32 count, s32 max, size_t item);

// An object of its own; 0 when the graph is full, which every function here takes.
s32 members_node(Members* members, s32 parent, u32 name);

// The object `name` in `parent`: the one there is, or 0; and one made for it.
s32 members_find(const Members* members, s32 parent, u32 name);
s32 members_child(Members* members, s32 parent, u32 name);

// The object of a path of the library: "vec().norm()".
s32 members_library(Members* members, const char* path);

// `from` has what `to` has.
void members_link(Members* members, s32 from, s32 to);

// A list's filter() gives the same kind of list, and its pop() an item.
typedef enum
{
    StepNone,
    StepSame,
    StepItem,

} Step;

Step members_step(const char* name, s32 size);

// Reads one text into the graph.
void members_read(Members* members, const struct tic_script* script, const SuggestSource* source, s32 file);
