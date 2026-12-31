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

#include "membersgraph.h"

#include "defines.h"
#include "script.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --- The graph ------------------------------------------------------------------

Language members_language(const tic_script* script)
{
    static const struct
    {
        const char* name;
        Language language;

    } Names[] = {
        {"lua", LangLua},
        {"lua55", LangLua},
        {"js", LangJs},
        {"ts", LangJs},
        {"python", LangPython},
        {"ruby", LangRuby},
        {"moon", LangMoon},
        {"yue", LangMoon},
        {"c", LangC},
        {"rust", LangRust},
        {"rhai", LangRust}, // its words and its signs are Rust's
        {"squirrel", LangSquirrel},
        {"wren", LangWren},
    };

    for(s32 i = 0; script && script->name && i < (s32)COUNT_OF(Names); i++)
        if(strcmp(script->name, Names[i].name) == 0)
            return Names[i].language;

    return LangOther;
}

u32 members_hash(const char* name, s32 size)
{
    u32 hash = 2166136261u;

    for(s32 i = 0; i < size; i++)
        hash = (hash ^ (u8)name[i]) * 16777619u;

    return hash;
}

u32 members_hash_text(const char* name)
{
    return members_hash(name, (s32)strlen(name));
}

bool members_grow(void** data, s32* size, s32 count, s32 max, size_t item)
{
    if(count < *size)
        return true;

    if(count >= max)
        return false;

    const s32 bigger = *size ? MIN(*size * 2, max) : 256;
    void* grown = realloc(*data, item * (size_t)bigger);

    if(!grown)
        return false;

    *data = grown;
    *size = bigger;

    return true;
}

s32 members_node(Members* members, s32 parent, u32 name)
{
    if(!members_grow((void**)&members->nodes, &members->nodeSize, members->nodeCount, NodesMax, sizeof(Node)))
        return 0;

    const s32 node = members->nodeCount++;

    members->nodes[node] = (Node){.name = name, .parent = parent, .field = -1, .lib = -1};

    return node;
}

static u32 slotOf(s32 parent, u32 name)
{
    return (name ^ ((u32)parent * 2654435761u)) & (NodeSlots - 1);
}

s32 members_find(const Members* members, s32 parent, u32 name)
{
    if(!parent)
        return 0;

    for(s32 node = members->slots[slotOf(parent, name)]; node; node = members->nodes[node].hashNext)
        if(members->nodes[node].name == name && members->nodes[node].parent == parent)
            return node;

    return 0;
}

s32 members_child(Members* members, s32 parent, u32 name)
{
    if(!parent)
        return 0;

    s32 node = members_find(members, parent, name);

    if(node || !(node = members_node(members, parent, name)))
        return node;

    s32* slot = &members->slots[slotOf(parent, name)];

    members->nodes[node].hashNext = *slot;
    *slot = node;
    members->nodes[node].sibling = members->nodes[parent].child;
    members->nodes[parent].child = node;

    return node;
}

// `from` has what `to` has.
void members_link(Members* members, s32 from, s32 to)
{
    if(!from || !to || from == to || from == Root || to == Root)
        return;

    for(s32 i = members->nodes[from].link; i; i = members->links[i].next)
        if(members->links[i].to == to)
            return;

    if(!members_grow((void**)&members->links, &members->linkSize, members->linkCount, LinksMax, sizeof(Link)))
        return;

    members->links[members->linkCount] = (Link){.to = to, .next = members->nodes[from].link};
    members->nodes[from].link = members->linkCount++;
}

// The object of a library path as it is written in the list: "vec().norm()".
s32 members_library(Members* members, const char* path)
{
    s32 node = Root;

    while(*path)
    {
        s32 size = (s32)strcspn(path, ".(");

        if(size)
            node = members_child(members, node, members_hash(path, size));
        else if(*path == '(')
        {
            node = members_child(members, node, members_hash_text("()"));
            size = 2;
        }
        else
            size = 1;

        path += size;
    }

    return node;
}

static void addLibraries(Members* members)
{
    for(s32 i = 0; members->libs[i].names || members->libs[i].same; i++)
    {
        const LangLib* lib = &members->libs[i];

        if(!lib->owner)
            continue;

        const s32 node = members_library(members, lib->owner);

        if(node && lib->names)
            members->nodes[node].lib = i;

        if(lib->same)
            members_link(members, node, members_library(members, lib->same));
    }
}

static bool isOneOf(const char* at, s32 size, const char* const* names)
{
    for(; *names; names++)
        if((s32)strlen(*names) == size && memcmp(*names, at, (size_t)size) == 0)
            return true;

    return false;
}

Step members_step(const char* name, s32 size)
{
    static const char* const Same[] = {"filter", "slice", "concat", "reverse", "sort", "iter", "iter_mut", "into_iter", "unwrap", "borrow",
                                       "borrow_mut", "clone", "as_ref", "as_mut", "reject", "select", "copy", NULL};
    static const char* const Items[] = {"pop", "shift", "find", "at", "findLast", "get_mut", "first", "last", "sample", NULL};

    return isOneOf(name, size, Same) ? StepSame : isOneOf(name, size, Items) ? StepItem
                                                                             : StepNone;
}

// --- The outside ---------------------------------------------------------------------

Members* members_new(void)
{
    Members* members = calloc(1, sizeof(Members));

    if(!members)
        return NULL;

    members->slots = malloc(NodeSlots * sizeof(s32));

    if(!members->slots)
    {
        members_free(members);
        return NULL;
    }

    return members;
}

void members_free(Members* members)
{
    if(!members)
        return;

    free(members->nodes);
    free(members->slots);
    free(members->links);
    free(members->fields);
    free(members->bindings);
    free(members);
}

void members_index(Members* members, const tic_script* script, const SuggestSource* sources, s32 count)
{
    if(!members)
        return;

    memset(members->slots, 0, NodeSlots * sizeof(s32));
    members->nodeCount = 0;
    members->linkCount = 1;
    members->fieldCount = 0;
    members->bindingCount = 0;
    members->language = members_language(script);
    members->libs = lang_libs(script);
    members->textSize = count ? sources[0].size : 0;

    if(!members_grow((void**)&members->links, &members->linkSize, 1, LinksMax, sizeof(Link)))
        return;

    members_node(members, 0, 0);
    members_node(members, 0, 0); // Root

    addLibraries(members);

    for(s32 i = 0; i < count; i++)
        if(sources[i].script || script)
            members_read(members, sources[i].script ? sources[i].script : script, &sources[i], i);
}

enum
{
    ReachMax = 48,     // the objects one is followed to
    ReachDepth = 6,    // through how many names of a path
    ReachSteps = 4000, // and how long it looks

    PathMax = 12,
};

// The objects one is, the nearest first.
typedef struct
{
    s32 nodes[ReachMax];
    s32 count;

} Reach;

static void reachAdd(Reach* reach, s32 node)
{
    if(!node || node == Root)
        return;

    for(s32 i = 0; i < reach->count; i++)
        if(reach->nodes[i] == node)
            return;

    if(reach->count < ReachMax)
        reach->nodes[reach->count++] = node;
}

// Adds what the ones already there also are: by their links, and by those of
// what they are in, as `game.player.pos` is Player's pos.
static void reachAll(const Members* members, Reach* reach, s32 depth, s32* steps)
{
    for(s32 i = 0; i < reach->count; i++)
    {
        const Node* node = &members->nodes[reach->nodes[i]];

        if(++*steps > ReachSteps)
            return;

        // the last link was the first one made: that one is the nearest
        s32 made[ReachMax];
        s32 count = 0;

        for(s32 l = node->link; l && count < ReachMax; l = members->links[l].next)
            made[count++] = members->links[l].to;

        while(count > 0)
            reachAdd(reach, made[--count]);

        if(node->parent > Root && depth < ReachDepth)
        {
            Reach around = {.nodes = {node->parent}, .count = 1};

            reachAll(members, &around, depth + 1, steps);

            for(s32 n = 1; n < around.count; n++)
                reachAdd(reach, members_find(members, around.nodes[n], node->name));
        }
    }
}

typedef enum
{
    PartName,
    PartCall,
    PartItem,

} PartType;

typedef struct
{
    PartType type;
    const char* at;
    s32 size;

} Part;

static bool isQuote(char c)
{
    return c == '"' || c == '\'' || c == '`';
}

// From a closing bracket back to the one that opens it.
static const char* openOf(const char* text, const char* pos)
{
    s32 depth = 0;

    for(; pos >= text; pos--)
    {
        if(isQuote(*pos))
        {
            const char* quote = pos - 1;

            while(quote >= text && *quote != *pos && *quote != '\n')
                quote--;

            if(quote >= text && *quote == *pos)
                pos = quote;
        }
        else if(strchr(")]}", *pos))
            depth++;
        else if(strchr("([{", *pos) && --depth == 0)
            return pos;
    }

    return NULL;
}

static const char* skipBack(const char* text, const char* pos)
{
    while(pos > text && isBlank(pos[-1]))
        pos--;

    return pos;
}

// The path that ends at `pos`, its parts from the last to the first. The first
// part of all is a name, or a string: `string` is then true. `own` is for `@x`.
static s32 pathBefore(const char* text, const char* pos, Part parts[PathMax], bool* string, bool* own)
{
    s32 count = 0;

    *string = *own = false;

    while(count < PathMax)
    {
        const char* before = skipBack(text, pos);
        const char last = before > text ? before[-1] : '\0';

        if((last == '?' || last == '!') && count == 0 && before == pos)
        {
            pos--;
            continue;
        }

        if(last == ')' || last == ']')
        {
            const char* open = openOf(text, before - 1);

            if(!open)
                return 0;

            // ("text"):rep(2)
            const char* called = skipBack(text, open);

            if(last == ')' && !(called > text && (wordChar(called[-1]) || called[-1] == ')' || called[-1] == ']') && called == open))
            {
                *string = isQuote(open[1]) && isQuote(before[-2]);
                return *string ? count : 0;
            }

            const bool key = last == ']' && isQuote(open[1]) && isQuote(before[-2]) && before - open > 4;

            parts[count++] = key ? (Part){PartName, open + 2, (s32)(before - open) - 4} : (Part){.type = last == ')' ? PartCall : PartItem};
            pos = open;
            continue;
        }

        if(isQuote(last))
        {
            *string = true;
            return count;
        }

        const char* name = before;

        while(name > text && wordChar(name[-1]))
            name--;

        if(name == before || isdigit((u8)*name))
            return 0;

        parts[count++] = (Part){PartName, name, (s32)(before - name)};

        if(name > text && name[-1] == '@')
        {
            *own = true;
            return count;
        }

        before = skipBack(text, name);

        const char sign = before > text ? before[-1] : '\0';
        const char more = before - 1 > text ? before[-2] : '\0';

        if(sign == '.' && more != '.')
            pos = before - 1 - (more == '?' || more == '!');
        else if(sign == ':' && before == name && wordChar(more == ':' && before - 2 > text ? before[-3] : more))
            pos = before - (more == ':' ? 2 : 1);
        else if(sign == '>' && more == '-')
            pos = before - 2;
        else
            return count;
    }

    return 0;
}

static s32 bindingAt(const Members* members, u32 name, s32 word, s32 grown)
{
    const Binding* best = NULL;

    for(s32 i = 0; i < members->bindingCount; i++)
    {
        const Binding* binding = &members->bindings[i];

        if(binding->name == name && binding->start <= word && (binding->end == INT32_MAX || (s64)binding->end + grown >= word) &&
           (!best || binding->start > best->start))
            best = binding;
    }

    return best ? best->node : 0;
}

static void tell(const Members* members, s32 node, s32 distance, bool functions, MemberFound found, void* data)
{
    for(s32 child = members->nodes[node].child; child; child = members->nodes[child].sibling)
    {
        if(members->nodes[child].field < 0)
            continue;

        const Field* field = &members->fields[members->nodes[child].field];

        if(functions && field->kind != SuggestFunc)
            continue;

        found(data, &(Member){.name = field->name, .size = (s32)strlen(field->name), .kind = (SuggestKind)field->kind, .file = field->file, .distance = distance});
    }

    if(members->nodes[node].lib < 0)
        return;

    for(const char* const* name = members->libs[members->nodes[node].lib].names; name && *name; name++)
    {
        const s32 size = lang_lib_size(*name);
        const bool function = (*name)[size] == '(';

        if(!functions || function)
            found(data, &(Member){.name = *name, .size = size, .kind = function ? SuggestFunc : SuggestVar, .detail = function ? *name : NULL, .file = -1, .distance = distance});
    }
}

bool members_at(Members* members, const char* text, s32 size, s32 word, MemberFound found, void* data)
{
    if(!members || members->nodeCount <= Root || word <= 0)
        return false;

    const Language language = (Language)members->language;
    const char* pos = text + word - 1;
    const bool method = *pos == ':' && language == LangLua;

    // the letters of `::`, `->` and `?.`
    if((*pos == ':' && language == LangRust) || *pos == '>')
        pos--;

    Part parts[PathMax];
    bool string = false;
    bool own = false;
    s32 count = pathBefore(text, pos, parts, &string, &own);

    if(!count && !string)
        return false;

    const s32 grown = size - members->textSize;
    Reach reach = {.count = 0};
    s32 steps = 0;

    if(string)
    {
        const char* path = language == LangLua || language == LangMoon ? "string" : language == LangJs   ? "String()"
                                                                                : language == LangPython ? "str()"
                                                                                : language == LangRuby   ? "String.new()"
                                                                                                         : NULL;
        reachAdd(&reach, path ? members_library(members, path) : 0);
    }
    else
    {
        const Part* first = &parts[--count];
        const u32 name = members_hash(first->at, first->size);
        const s32 bound = bindingAt(members, own ? members_hash_text("self") : name, word, grown);

        if(own)
            reachAdd(&reach, members_find(members, bound, name));
        else
            reachAdd(&reach, bound ? bound : members_find(members, Root, name));
    }

    reachAll(members, &reach, 0, &steps);

    while(count > 0 && reach.count)
    {
        const Part* part = &parts[--count];
        const u32 name = part->type == PartCall ? members_hash_text("()") : part->type == PartItem ? members_hash_text("[]")
                                                                                                   : members_hash(part->at, part->size);

        if(part->type == PartName && part->size == 9 && memcmp(part->at, "prototype", 9) == 0)
            continue;

        Reach next = {.count = 0};

        for(s32 i = 0; i < reach.count; i++)
            reachAdd(&next, members_find(members, reach.nodes[i], name));

        // a list's filter() and pop(), also before the text with them is read
        const bool called = count > 0 && parts[count - 1].type == PartCall;
        const Step step = part->type == PartName && (called || language == LangRuby) ? members_step(part->at, part->size) : StepNone;

        if(step != StepNone)
        {
            Reach given = {.count = 0};

            count -= called;

            for(s32 i = 0; i < next.count; i++)
                reachAdd(&given, members_find(members, next.nodes[i], members_hash_text("()")));

            for(s32 i = 0; i < reach.count; i++)
                reachAdd(&given, step == StepSame ? reach.nodes[i] : members_find(members, reach.nodes[i], members_hash_text("[]")));

            next = given;
        }

        reachAll(members, &next, 0, &steps);
        reach = next;
    }

    for(s32 i = 0; i < reach.count; i++)
        tell(members, reach.nodes[i], i, method, found, data);

    return reach.count > 0;
}

void members_all(const Members* members, MemberFound found, void* data)
{
    for(s32 i = 0; members && i < members->fieldCount; i++)
        found(data, &(Member){.name = members->fields[i].name, .size = (s32)strlen(members->fields[i].name), .kind = (SuggestKind)members->fields[i].kind, .file = members->fields[i].file});
}
