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

// Reads a text into the graph of members.h, in one pass over its words. It
// follows brackets, blocks and scopes, and takes what it can not follow as
// nothing: a text being typed is always half wrong.

enum
{
    TokensMax = 400000,
    NamesMax = 8,
    DepthMax = 128,
};

typedef enum
{
    TokenEnd,
    TokenWord,
    TokenNumber,
    TokenString,
    TokenSign,
    TokenNote, // a comment with an annotation
    TokenGap,  // the word being typed

} TokenType;

typedef struct
{
    const char* at;
    s32 size;
    u32 hash;
    s32 match;  // of a bracket or a block, the token that ends it
    s32 node;   // of the `(` of a call, what is called
    s32 target; // of what starts a value, the object it goes to
    s32 column;
    u8 type;
    u8 word;    // Word
    bool line;  // the first of its line
    bool tight; // no space before it

} Token;

// --- Reading the words ------------------------------------------------------------

typedef enum
{
    WordName,
    WordFunction,
    WordLocal,
    WordClass,
    WordImpl,
    WordType,
    WordEnd,
    WordDo,
    WordThen,
    WordElse,
    WordRepeat,
    WordFor,
    WordIn,
    WordReturn,
    WordOr,
    WordBefore,   // before a value: new, await
    WordModifier, // before the name of a field: static, pub
    WordExport,
    WordExtends,
    WordValue, // true, nil
    WordOther, // no name of the cart

} Word;

#define LUA      (1 << LangLua)
#define JS       (1 << LangJs)
#define PYTHON   (1 << LangPython)
#define RUBY     (1 << LangRuby)
#define MOON     (1 << LangMoon)
#define C        (1 << LangC)
#define RUST     (1 << LangRust)
#define SQUIRREL (1 << LangSquirrel)
#define WREN     (1 << LangWren)
#define ALL      (-1)

static const struct
{
    const char* name;
    Word word;
    s32 languages;

} Words[] = {
    {"function", WordFunction, LUA | JS | SQUIRREL},
    {"fn", WordFunction, RUST},
    {"def", WordFunction, PYTHON | RUBY},
    {"local", WordLocal, LUA | SQUIRREL | MOON},
    {"let", WordLocal, JS | RUST},
    {"const", WordLocal, JS | RUST},
    {"var", WordLocal, JS | WREN},
    {"static", WordLocal, RUST},
    {"class", WordClass, JS | PYTHON | RUBY | MOON | SQUIRREL | WREN},
    {"interface", WordClass, JS},
    {"enum", WordClass, JS | C | RUST | SQUIRREL},
    {"namespace", WordClass, JS},
    {"struct", WordClass, C | RUST},
    {"union", WordClass, C},
    {"trait", WordClass, RUST},
    {"impl", WordImpl, RUST},
    {"type", WordType, JS},
    {"end", WordEnd, LUA | RUBY},
    {"until", WordEnd, LUA},
    {"do", WordDo, LUA | RUBY | MOON},
    {"then", WordThen, LUA | RUBY | MOON},
    {"else", WordElse, LUA},
    {"elseif", WordElse, LUA},
    {"repeat", WordRepeat, LUA},
    {"for", WordFor, ALL & ~RUBY},
    {"in", WordIn, ALL},
    {"of", WordIn, JS},
    {"return", WordReturn, ALL},
    {"or", WordOr, LUA | PYTHON | RUBY | MOON},
    {"and", WordOr, LUA | PYTHON | RUBY | MOON},
    {"new", WordBefore, JS},
    {"await", WordBefore, JS | PYTHON},
    {"mut", WordBefore, RUST},
    {"static", WordModifier, JS | SQUIRREL | WREN | C},
    {"public", WordModifier, JS},
    {"private", WordModifier, JS},
    {"protected", WordModifier, JS},
    {"readonly", WordModifier, JS},
    {"abstract", WordModifier, JS},
    {"declare", WordModifier, JS},
    {"async", WordModifier, JS | PYTHON},
    {"foreign", WordModifier, WREN},
    {"construct", WordModifier, WREN},
    {"pub", WordModifier, RUST},
    {"const", WordModifier, C},
    {"extern", WordModifier, C},
    {"inline", WordModifier, C},
    {"export", WordExport, JS},
    {"extends", WordExtends, JS | MOON | SQUIRREL},
    {"implements", WordExtends, JS},
    {"is", WordExtends, WREN},
    {"true", WordValue, ALL},
    {"false", WordValue, ALL},
    {"nil", WordValue, LUA | RUBY | MOON},
    {"null", WordValue, JS | WREN | SQUIRREL},
    {"undefined", WordValue, JS},
    {"None", WordValue, PYTHON},
    {"True", WordValue, PYTHON},
    {"False", WordValue, PYTHON},
};

#undef LUA
#undef JS
#undef PYTHON
#undef RUBY
#undef MOON
#undef C
#undef RUST
#undef SQUIRREL
#undef WREN
#undef ALL

enum
{
    WordSlots = 256, // a power of two, over twice the words

    ContextRoot = 0,
};

typedef enum
{
    InBlock,
    InFunction,
    InClass,
    InTable, // of named fields
    InList,
    InCall,
    InGroup, // plain parentheses

} ContextType;

// Where the reading is: a block, a function, a class, a table... and up to where.
typedef struct
{
    ContextType type;
    s32 end;    // the token after it
    s32 active; // the names that were known when it began
    s32 node;   // the class, the table, the list or what is called
    s32 made;   // of a call, where what it gives goes
    s32 index;  // which argument
    s32 value;  // where the value being read goes, for the other side of an `or`
    s32 resume; // in a class, the token where the next field can begin

    s32 names[NamesMax]; // `local a, b = x, y`: the ones that wait for a value
    s32 nameCount;
    s32 nameAt;

} Context;

typedef struct
{
    Members* members;
    const tic_script* script;
    Language language;
    bool typed;
    const char* text;
    const char* end;
    s32 file;
    s32 module;

    u8 wordSlots[WordSlots];

    Token* tokens;
    s32 count;
    s32 tokenSize;

    Context contexts[DepthMax];
    s32 depth;

    Binding* active; // the names known here, the last one first
    s32 activeCount;
    s32 activeSize;

    s32 function; // the function around, or 0
    s32 functions[DepthMax];

    // what an annotation says of the next name or function
    s32 noteType;
    s32 noteClass;
    s32 noteReturn;
    s32 noteCount;
    u32 noteNames[NamesMax];
    s32 noteNodes[NamesMax];

    // the names a `for` makes, for its block at `loopAt`
    s32 loopAt;
    s32 loopCount;
    u32 loopNames[NamesMax];
    s32 loopNodes[NamesMax];

    bool exporting;

    u32 call;   // "()"
    u32 item;   // "[]"
    u32 self;   // "self"
    u32 this;   // "this"
    s32 string; // what a string is
    s32 array;  // and a list
    s32 requires;
    s32 setmetatable;
    s32 tableInsert;
    s32 tableRemove;
    s32 tableSort;

} Reader;

static bool isTypescript(const tic_script* script)
{
    return script && script->name && strcmp(script->name, "ts") == 0;
}

static u32 parameterHash(s32 index)
{
    char name[16];

    snprintf(name, sizeof name, "#%i", index);

    return members_hash_text(name);
}

static void setField(Members* members, s32 node, const char* name, s32 size, SuggestKind kind, s32 file)
{
    // a name longer than the box holds is not offered
    if(!node || size <= 0 || size >= SUGGEST_NAME || members->nodes[node].parent == Root)
        return;

    if(members->nodes[node].field >= 0)
    {
        Field* field = &members->fields[members->nodes[node].field];

        if(kind == SuggestFunc)
            field->kind = SuggestFunc;

        return;
    }

    if(!members_grow((void**)&members->fields, &members->fieldSize, members->fieldCount, FieldsMax, sizeof(Field)))
        return;

    Field* field = &members->fields[members->fieldCount];

    memcpy(field->name, name, (size_t)size);
    field->name[size] = '\0';
    field->kind = (u8)kind;
    field->file = (u8)file;
    members->nodes[node].field = members->fieldCount++;
}

static s32 childNamed(Members* members, s32 parent, const char* name)
{
    return members_child(members, parent, members_hash_text(name));
}

static bool startsWith(const char* pos, const char* end, const char* token)
{
    // asked at every letter of the cart: most answers are in the first one
    if(!token || !*token || pos >= end || *pos != *token)
        return false;

    const size_t size = strlen(token);

    return (size_t)(end - pos) >= size && memcmp(pos, token, size) == 0;
}

static const char* findToken(const char* pos, const char* end, const char* token)
{
    for(; pos < end; pos++)
        if(startsWith(pos, end, token))
            return pos;

    return end;
}

static void fillWords(Reader* reader)
{
    memset(reader->wordSlots, 0xFF, sizeof reader->wordSlots);

    for(s32 i = 0; i < (s32)COUNT_OF(Words); i++)
    {
        if(!(Words[i].languages & (1 << reader->language)))
            continue;

        u32 slot = members_hash_text(Words[i].name) & (WordSlots - 1);

        while(reader->wordSlots[slot] != 0xFF)
            slot = (slot + 1) & (WordSlots - 1);

        reader->wordSlots[slot] = (u8)i;
    }
}

static Word wordOf(const Reader* reader, const char* at, s32 size, u32 hash)
{
    for(u32 slot = hash & (WordSlots - 1); reader->wordSlots[slot] != 0xFF; slot = (slot + 1) & (WordSlots - 1))
    {
        const s32 i = reader->wordSlots[slot];

        if(Words[i].name[0] == *at && (s32)strlen(Words[i].name) == size && memcmp(Words[i].name, at, (size_t)size) == 0)
            return Words[i].word;
    }

    // the language's other words; the ones that name an object are names here
    static const char* const Names[] = {"self", "this", "super", "require", "string", "type"};
    const tic_script* script = reader->script;

    for(s32 i = 0; i < script->keywordsCount; i++)
        if(script->keywords[i][0] == *at && (s32)strlen(script->keywords[i]) == size && memcmp(script->keywords[i], at, (size_t)size) == 0)
        {
            for(s32 n = 0; n < (s32)COUNT_OF(Names); n++)
                if(strcmp(script->keywords[i], Names[n]) == 0)
                    return WordName;

            return WordOther;
        }

    return WordName;
}

static bool pushToken(Reader* reader, TokenType type, const char* at, s32 size)
{
    if(!members_grow((void**)&reader->tokens, &reader->tokenSize, reader->count, TokensMax, sizeof(Token)))
        return false;

    const char* line = at;

    while(line > reader->text && (line[-1] == ' ' || line[-1] == '\t'))
        line--;

    Token* token = &reader->tokens[reader->count++];

    *token = (Token){.at = at, .size = size, .type = (u8)type, .match = -1};
    token->line = line == reader->text || line[-1] == '\n' || line[-1] == '\r';
    token->tight = at > reader->text && !isBlank(at[-1]);
    token->column = token->line ? (s32)(at - line) : -1;

    if(type == TokenWord)
    {
        token->hash = members_hash(at, size);
        token->word = (u8)wordOf(reader, at, size, token->hash);
    }

    return true;
}

// The end of a comment or a string that starts at `pos`, or `pos` when none does.
static const char* skipText(const Reader* reader, const char* pos, TokenType* type)
{
    const tic_script* script = reader->script;
    const char* end = reader->end;
    const struct
    {
        const char* start;
        const char* stop;
        TokenType type;

    } Blocks[] = {
        {script->blockCommentStart, script->blockCommentEnd, TokenNote},
        {script->blockCommentStart2, script->blockCommentEnd2, TokenNote},
        {script->blockStringStart, script->blockStringEnd, TokenString},
        {script->singleComment, "\n", TokenNote},
    };

    for(s32 i = 0; i < (s32)COUNT_OF(Blocks); i++)
        if(startsWith(pos, end, Blocks[i].start))
        {
            const char* stop = findToken(pos + strlen(Blocks[i].start), end, Blocks[i].stop);

            *type = Blocks[i].type;

            return stop < end && *stop != '\n' ? stop + strlen(Blocks[i].stop) : stop;
        }

    const char quote = *pos;

    if(!tic_script_quote_at(script, pos) && !(quote == '`' && reader->language == LangJs))
        return pos;

    *type = TokenString;

    // a quote being typed ends with its line
    for(pos++; pos < end && *pos != quote && (*pos != '\n' || quote == '`'); pos++)
        if(*pos == '\\' && pos + 1 < end && pos[1] != '\n')
            pos++;

    return pos < end && *pos == quote ? pos + 1 : pos;
}

static void readTokens(Reader* reader, const SuggestSource* source)
{
    const char* pos = reader->text;
    const char* skipStart = reader->text + source->skipStart;
    const char* skipEnd = reader->text + source->skipEnd;
    const bool skips = source->skipEnd > 0;
    bool skipped = false;
    bool openers[256];

    tic_script_openers(reader->script, openers);

    if(reader->language == LangJs)
        openers['`'] = true;

    while(pos < reader->end && *pos)
    {
        if(skips && !skipped && pos >= skipStart)
        {
            skipped = true;

            if(!pushToken(reader, TokenGap, pos, 0))
                break;

            pos = MAX(pos, skipEnd);
            continue;
        }

        if(isBlank(*pos))
        {
            pos++;
            continue;
        }

        TokenType type = TokenSign;
        const char* next = openers[(u8)*pos] ? skipText(reader, pos, &type) : pos;

        if(next > pos)
        {
            const bool noted = type != TokenNote || memchr(pos, '@', (size_t)(next - pos));

            if(noted && !pushToken(reader, type, pos, (s32)(next - pos)))
                break;

            pos = next;
            continue;
        }

        next = pos + 1;

        if(isdigit((u8)*pos))
        {
            type = TokenNumber;

            while(next < reader->end && (isalnum((u8)*next) || *next == '_' || (*next == '.' && next + 1 < reader->end && isdigit((u8)next[1]))))
                next++;
        }
        else if(wordStart(*pos))
        {
            type = TokenWord;

            while(next < reader->end && wordChar(*next))
                next++;

            // empty?, map!
            if(reader->language == LangRuby && next + 1 < reader->end && (*next == '?' || *next == '!') && next[1] != '=')
                next++;
        }

        if(!pushToken(reader, type, pos, (s32)(next - pos)))
            break;

        pos = next;
    }

    if(skips && !skipped)
        pushToken(reader, TokenGap, reader->end, 0);
}

static const Token* tokenAt(const Reader* reader, s32 i)
{
    static const Token End = {.at = "", .type = TokenEnd, .match = -1};

    return i >= 0 && i < reader->count ? &reader->tokens[i] : &End;
}

static bool isSign(const Reader* reader, s32 i, char sign)
{
    const Token* token = tokenAt(reader, i);

    return token->type == TokenSign && *token->at == sign;
}

static bool isTight(const Reader* reader, s32 i, char sign)
{
    return isSign(reader, i, sign) && tokenAt(reader, i)->tight;
}

static bool isWord(const Reader* reader, s32 i)
{
    return tokenAt(reader, i)->type == TokenWord;
}

static bool isName(const Reader* reader, s32 i)
{
    return isWord(reader, i) && tokenAt(reader, i)->word == WordName;
}

static bool isThe(const Reader* reader, s32 i, Word word)
{
    return isWord(reader, i) && tokenAt(reader, i)->word == word;
}

static bool isText(const Reader* reader, s32 i, const char* text)
{
    const Token* token = tokenAt(reader, i);

    return token->size == (s32)strlen(text) && memcmp(token->at, text, (size_t)token->size) == 0;
}

static bool isArrow(const Reader* reader, s32 i)
{
    return isSign(reader, i, '=') && isTight(reader, i + 1, '>');
}

// Just an `=`: not `==`, `<=`, `!=`, `+=` nor `=>`.
static bool isAssign(const Reader* reader, s32 i)
{
    if(!isSign(reader, i, '='))
        return false;

    const Token* before = tokenAt(reader, i - 1);

    return !isTight(reader, i + 1, '=') && !isTight(reader, i + 1, '>') &&
           !(before->type == TokenSign && tokenAt(reader, i)->tight && strchr("=<>!~+-*/%&|^.", *before->at));
}

static bool isBetween(const Reader* reader, s32 i)
{
    return isSign(reader, i, '.') || isSign(reader, i, ':');
}

// Where each bracket and each block of Lua ends. A text being typed has one
// that is not closed: `again` is for that, and starts over at a function
// written at the margin.
static bool matchTokens(Reader* reader, bool again)
{
    enum
    {
        OpenMax = 256
    };

    s32 open[OpenMax];
    s32 count = 0;
    bool closed = true;

    for(s32 i = 0; i < reader->count; i++)
    {
        Token* token = &reader->tokens[i];
        const bool block = token->type == TokenWord && reader->language == LangLua && !isBetween(reader, i - 1);
        char opener = '\0';

        token->match = -1;

        if(again && token->column == 0 && token->type == TokenWord &&
           (token->word == WordFunction || token->word == WordClass || token->word == WordExport || token->word == WordImpl ||
            (token->word == WordLocal && isThe(reader, i + 1, WordFunction))) &&
           !(token->word == WordFunction && !isWord(reader, i + 1)))
        {
            while(count > 0)
                reader->tokens[open[--count]].match = i;
        }

        // nor does a parenthesis go past a new statement
        if(again && token->line && token->type == TokenWord &&
           (token->word == WordLocal || token->word == WordReturn || token->word == WordFor || token->word == WordEnd))
            while(count > 0 && reader->tokens[open[count - 1]].type == TokenSign && *reader->tokens[open[count - 1]].at == '(')
                reader->tokens[open[--count]].match = i;

        if(token->type == TokenSign)
            opener = *token->at == ')' ? '(' : *token->at == ']' ? '['
                                           : *token->at == '}'   ? '{'
                                                                 : '\0';
        else if(block && (token->word == WordEnd || token->word == WordElse))
            opener = 'w';

        if(opener)
        {
            s32 at = count - 1;

            while(at >= 0 && (opener == 'w' ? reader->tokens[open[at]].type != TokenWord : *reader->tokens[open[at]].at != opener))
                at--;

            if(at >= 0)
            {
                closed = closed && at == count - 1;

                while(count > at)
                    reader->tokens[open[--count]].match = i;
            }
        }

        const bool opens = (token->type == TokenSign && strchr("([{", *token->at)) ||
                           (block && (token->word == WordFunction || token->word == WordDo || token->word == WordThen ||
                                      token->word == WordRepeat || (token->word == WordElse && token->size == 4)));

        if(opens && count < OpenMax)
            open[count++] = i;
    }

    closed = closed && count == 0;

    while(count > 0)
        reader->tokens[open[--count]].match = reader->count;

    return closed;
}

static s32 afterMatch(const Reader* reader, s32 i)
{
    const s32 match = tokenAt(reader, i)->match;

    return match > i ? MIN(match + 1, reader->count) : i + 1;
}

// The end of what is indented under the line of `i`: Python's blocks, and
// Ruby's as they are written.
static s32 indentEnd(const Reader* reader, s32 i)
{
    s32 first = i;

    while(first > 0 && !reader->tokens[first].line)
        first--;

    const s32 column = reader->tokens[first].column;

    for(s32 at = i + 1; at < reader->count; at++)
        if(reader->tokens[at].line && reader->tokens[at].column <= column && reader->tokens[at].type != TokenGap)
            return at;

    return reader->count;
}

// --- Names and where they are known -------------------------------------------------

static Context* top(Reader* reader)
{
    return &reader->contexts[reader->depth];
}

static s32 offsetOf(const Reader* reader, s32 token)
{
    return token < reader->count ? (s32)(reader->tokens[token].at - reader->text) : INT32_MAX;
}

static bool isScope(ContextType type)
{
    return type == InBlock || type == InFunction || type == InClass;
}

static void forget(Reader* reader, s32 count, s32 token)
{
    Members* members = reader->members;

    while(reader->activeCount > count)
    {
        Binding binding = reader->active[--reader->activeCount];

        binding.end = offsetOf(reader, token);

        if(reader->file == 0 && members_grow((void**)&members->bindings, &members->bindingSize, members->bindingCount, NodesMax, sizeof(Binding)))
            members->bindings[members->bindingCount++] = binding;
    }
}

static Context* enter(Reader* reader, ContextType type, s32 end, s32 node)
{
    // too deep: what is inside is read as if it were around
    if(reader->depth + 1 < DepthMax)
        reader->depth++;

    Context* context = top(reader);

    *context = (Context){.type = type, .end = end, .active = reader->activeCount, .node = node};
    reader->functions[reader->depth] = reader->function;

    return context;
}

static void leave(Reader* reader, s32 token)
{
    if(isScope(top(reader)->type))
        forget(reader, top(reader)->active, token);

    reader->function = reader->functions[reader->depth];
    reader->depth--;
}

static void bind(Reader* reader, u32 name, s32 node, s32 token)
{
    if(!node || !members_grow((void**)&reader->active, &reader->activeSize, reader->activeCount, NodesMax, sizeof(Binding)))
        return;

    reader->active[reader->activeCount++] = (Binding){.name = name, .node = node, .start = offsetOf(reader, token)};
}

static s32 findName(const Reader* reader, u32 name)
{
    for(s32 i = reader->activeCount - 1; i >= 0; i--)
        if(reader->active[i].name == name)
            return reader->active[i].node;

    return 0;
}

static s32 lookName(Reader* reader, u32 name)
{
    const s32 node = findName(reader, name);

    return node ? node : members_child(reader->members, Root, name);
}

// A new variable. Those of a JavaScript file outside its functions are seen by
// the other files, as its globals.
static s32 declare(Reader* reader, s32 token)
{
    const u32 name = tokenAt(reader, token)->hash;
    s32 node = 0;

    if(!reader->function && reader->language != LangLua && reader->language != LangMoon)
        node = members_child(reader->members, Root, name);
    else
    {
        node = members_node(reader->members, 0, name);
        bind(reader, name, node, token);
    }

    if(reader->exporting && node)
    {
        const s32 field = members_child(reader->members, reader->module, name);

        setField(reader->members, field, tokenAt(reader, token)->at, tokenAt(reader, token)->size, SuggestVar, reader->file);
        members_link(reader->members, field, node);
        reader->exporting = false;
    }

    return node;
}

static bool isOneOf(const char* at, s32 size, const char* const* names)
{
    for(; *names; names++)
        if((s32)strlen(*names) == size && memcmp(*names, at, (size_t)size) == 0)
            return true;

    return false;
}

// What a call gives: a new object when the name says so.
static s32 callOf(Members* members, s32 callee, s32 owner, const char* name, s32 size)
{
    static const char* const Makers[] = {"new", "create", "make", "init", "spawn", "from", "default", NULL};
    const s32 node = members_child(members, callee, members_hash_text("()"));

    if(!node || size <= 0)
        return node;

    if(isupper((u8)*name) && members->nodes[callee].lib < 0)
        members_link(members, node, callee);

    if(owner && owner != Root && members->nodes[owner].lib < 0 && isOneOf(name, size, Makers))
        members_link(members, node, owner);

    return node;
}

// --- Paths and values ---------------------------------------------------------------

static s32 moduleNode(Members* members, const char* name, s32 size)
{
    // "./enemy.js", "levels/enemy": the file's name
    for(s32 i = size - 1; i >= 0; i--)
        if(name[i] == '/')
        {
            name += i + 1;
            size -= i + 1;
            break;
        }

    const char* dot = memchr(name, '.', (size_t)size);
    char path[SUGGEST_FILE_NAME + 2];

    snprintf(path, sizeof path, "@%.*s", dot ? (s32)(dot - name) : size, name);

    return childNamed(members, Root, path);
}

// `a.b[1]:c()`: the object it is and the token after it. With `use`, what it
// names becomes a field, and the parentheses know what they call.
static s32 readPath(Reader* reader, s32* at, bool use)
{
    Members* members = reader->members;
    const Language language = reader->language;
    s32 i = *at;
    s32 owner = 0;
    s32 node = 0;
    const Token* last = tokenAt(reader, i);

    if(last->type == TokenString)
        node = reader->string;
    else if(isSign(reader, i, '@') && isWord(reader, i + 1))
    {
        // Ruby's and MoonScript's own fields
        owner = findName(reader, reader->self);

        while(isSign(reader, i + 1, '@'))
            i++;

        last = tokenAt(reader, ++i);
        node = members_child(members, owner, last->hash);

        if(use && language == LangMoon)
            setField(members, node, last->at, last->size, SuggestVar, reader->file);
    }
    else
        node = lookName(reader, last->hash);

    for(i++;;)
    {
        const Token* token = tokenAt(reader, i);
        s32 name = 0;

        if(token->type == TokenSign)
        {
            if(*token->at == '.' && !isTight(reader, i + 1, '.'))
                name = i + 1;
            else if(*token->at == '?' && isTight(reader, i + 1, '.'))
                name = i + 2;
            else if(*token->at == ':' && language == LangLua)
                name = i + 1;
            else if(*token->at == ':' && language == LangRust && isTight(reader, i + 1, ':'))
                name = i + 2;
            else if(*token->at == '-' && language == LangC && isTight(reader, i + 1, '>'))
                name = i + 2;
            else if(*token->at == '!' && language == LangJs && isTight(reader, i + 1, '.'))
                name = i + 2;
        }

        if(name && isWord(reader, name) && !(tokenAt(reader, name)->line && !token->line && language == LangLua))
        {
            last = tokenAt(reader, name);
            i = name + 1;

            const bool called = isSign(reader, i, '(');
            const bool ruby = language == LangRuby;
            const Step step = called || ruby ? members_step(last->at, last->size) : StepNone;

            if(language == LangJs && isText(reader, name, "prototype"))
                continue;

            owner = node;

            const s32 child = members_child(members, node, last->hash);

            if(use)
            {
                const bool function = called || (language == LangLua && (tokenAt(reader, i)->type == TokenString || isSign(reader, i, '{')));

                setField(members, child, last->at, last->size, function ? SuggestFunc : SuggestVar, reader->file);
            }

            if(step != StepNone)
            {
                if(use && called)
                    reader->tokens[i].node = child;

                // what the cart itself defines under that name still counts
                const s32 given = step == StepSame ? node : members_child(members, node, reader->item);
                const s32 result = callOf(members, child, node, last->at, last->size);

                members_link(members, result, given);
                node = result;
                i = called ? afterMatch(reader, i) : i;
                last = tokenAt(reader, -1);
                continue;
            }

            // Enemy.new, without parentheses
            if(ruby && !called && isText(reader, name, "new"))
                members_link(members, child, callOf(members, child, node, last->at, last->size));

            node = child;
            continue;
        }

        if(isSign(reader, i, '[') && (!token->line || language != LangJs))
        {
            const s32 match = token->match;

            if(match == i + 2 && tokenAt(reader, i + 1)->type == TokenString && tokenAt(reader, i + 1)->size > 2)
            {
                const Token* key = tokenAt(reader, i + 1);
                node = members_child(members, node, members_hash(key->at + 1, key->size - 2));
            }
            else
                node = members_child(members, node, reader->item);

            last = tokenAt(reader, -1);
            i = afterMatch(reader, i);
            continue;
        }

        const bool bare = language == LangLua && (token->type == TokenString || isSign(reader, i, '{')) && !token->line;

        if((isSign(reader, i, '(') && (!token->line || language == LangLua)) || bare)
        {
            if(use && !bare)
                reader->tokens[i].node = node;

            const Token* argument = tokenAt(reader, bare ? i : i + 1);

            if(node == reader->requires && argument->type == TokenString && argument->size > 2)
                node = moduleNode(members, argument->at + 1, argument->size - 2);
            else if(node == reader->tableRemove && argument->type == TokenWord)
            {
                s32 list = i + 1;
                node = members_child(members, readPath(reader, &list, false), reader->item);
            }
            else
                node = callOf(members, node, owner, last->at, last->size);

            last = tokenAt(reader, -1);
            i = afterMatch(reader, i);
            continue;
        }

        break;
    }

    *at = i;

    return node;
}

static bool startsValue(const Reader* reader, s32 i)
{
    const Token* token = tokenAt(reader, i);

    return token->type == TokenString || (token->type == TokenWord && token->word != WordValue && token->word != WordOther && token->word != WordEnd) ||
           (token->type == TokenSign && strchr("{[(&*@|", *token->at));
}

// A sign after a path that makes it another thing: `a.b + 1` is not `a.b`.
static bool isChanged(const Reader* reader, s32 i)
{
    const Token* token = tokenAt(reader, i);

    if(token->type != TokenSign)
        return false;

    if(*token->at == '|' || *token->at == '&')
        return !isTight(reader, i + 1, *token->at);

    if(*token->at == '?')
        return !isTight(reader, i + 1, '?');

    // the next line's `*p = 1` or `-x`
    return strchr("+-*/%<>=~^.", *token->at) && !(token->line && reader->language != LangLua);
}

// The value that starts at `i` goes to `target`: a name, a table, a call.
static void readValue(Reader* reader, s32 target, s32 i)
{
    if(!target)
        return;

    Members* members = reader->members;
    Context* context = top(reader);

    context->value = target;

    // new Enemy(), await load(), &mut enemy
    bool made = false;

    while(isThe(reader, i, WordBefore) || (isSign(reader, i, '&') && reader->language != LangJs) || (isSign(reader, i, '*') && reader->language != LangJs))
    {
        made = made || isText(reader, i, "new");
        i++;
    }

    const Token* token = tokenAt(reader, i);

    if(token->type == TokenString)
    {
        if(!isBetween(reader, i + 1) && !isChanged(reader, i + 1))
            members_link(members, target, reader->string);

        return;
    }

    if(isSign(reader, i, '{') || isSign(reader, i, '[') || isSign(reader, i, '(') || isSign(reader, i, '|') || isThe(reader, i, WordFunction))
    {
        // a list that a `for` already goes through
        if(reader->tokens[i].target)
            members_link(members, target, reader->tokens[i].target);
        else
            reader->tokens[i].target = target;

        return;
    }

    if(!isName(reader, i) && !isSign(reader, i, '@'))
        return;

    // x => x.y
    if(isArrow(reader, i + 1))
    {
        reader->tokens[i].target = target;
        return;
    }

    s32 next = i;
    const s32 node = readPath(reader, &next, false);

    if(node == Root || !node)
        return;

    if(isName(reader, i) && lookName(reader, token->hash) == reader->setmetatable && isSign(reader, i + 1, '('))
    {
        reader->tokens[i + 1].target = target;
        return;
    }

    if(isChanged(reader, next))
        return;

    members_link(members, target, node);

    // new enemy(): the class has a small letter
    if(made && members->nodes[node].name == reader->call)
    {
        const s32 class = members->nodes[node].parent;

        if(class && members->nodes[class].lib < 0)
            members_link(members, node, class);
    }

    // Enemy { x: 1 }
    if(reader->language == LangRust && isSign(reader, next, '{'))
        reader->tokens[next].target = target;
}

// --- Types --------------------------------------------------------------------------

// `node` is of the type written from `at` on: `Enemy`, `Enemy[]`, `Vec<Enemy>`.
// It gives the letters after it.
static const char* readTypeText(Reader* reader, s32 node, const char* at, const char* end)
{
    static const char* const Through[] = {"Option", "Box", "Rc", "RefCell", "Cell", "Promise", "Partial", "Readonly", "Required", NULL};
    static const char* const Skipped[] = {"const", "mut", "dyn", "struct", "unsigned", "static", "enum", "union", NULL};
    Members* members = reader->members;

    for(;;)
    {
        while(at < end && (*at == ' ' || *at == '\t' || *at == '&' || *at == '*' || *at == '(' || *at == '{' || *at == '?'))
            at++;

        const char* name = at;

        // [Enemy; 8]
        if(at < end && *at == '[' && reader->language == LangRust)
        {
            readTypeText(reader, members_child(members, node, reader->item), at + 1, end);
            return at + 1;
        }

        // 'a
        if(at < end && *at == '\'')
        {
            for(at++; at < end && wordChar(*at); at++)
                ;
            continue;
        }

        while(at < end && (wordChar(*at) || (*at == '.' && at + 1 < end && wordStart(at[1]))))
            at++;

        if(at == name || !wordStart(*name))
            return at;

        const s32 size = (s32)(at - name);

        if(isOneOf(name, size, Skipped))
            continue;

        s32 type = 0;

        if(size == 6 && memcmp(name, "string", 6) == 0)
            type = reader->string;
        else
            type = lookName(reader, members_hash(name, size));

        const char* next = at;

        while(next < end && *next == ' ')
            next++;

        if(next < end && *next == '<')
        {
            const bool through = isOneOf(name, size, Through);
            const char* inner = next + 1;

            do
            {
                // the last of them: Map<string, Enemy>
                const char* comma = inner;
                s32 depth = 0;

                for(; comma < end && *comma != '\n' && (depth || (*comma != ',' && *comma != '>')); comma++)
                    depth += *comma == '<' ? 1 : *comma == '>' ? -1
                                                               : 0;

                if(comma >= end || *comma != ',')
                {
                    readTypeText(reader, through ? node : members_child(members, node, reader->item), inner, comma);
                    at = comma < end ? comma + 1 : end;
                    break;
                }

                inner = comma + 1;
            } while(inner < end);

            if(!through)
                members_link(members, node, size == 5 && memcmp(name, "Array", 5) == 0 ? reader->array : type);

            return at;
        }

        s32 list = node;

        while(next + 1 < end && next[0] == '[' && next[1] == ']')
        {
            members_link(members, list, reader->array);
            list = members_child(members, list, reader->item);
            next += 2;
            at = next;
        }

        // an object of the class, which for the library is not the class itself
        if(type && members->nodes[type].lib >= 0 && type != reader->string)
            type = members_child(members, type, reader->call);

        members_link(members, list, type);

        while(next < end && *next == ' ')
            next++;

        // Enemy | nil
        if(next < end && *next == '|' && !(next + 1 < end && next[1] == '|'))
        {
            at = next + 1;
            continue;
        }

        return at;
    }
}

static void readType(Reader* reader, s32 node, s32 i)
{
    if(node && i < reader->count)
    {
        const char* at = reader->tokens[i].at;
        const char* end = at;

        while(end < reader->end && *end != '\n' && *end != ';' && *end != '=' && end - at < 200)
            end++;

        readTypeText(reader, node, at, end);
    }
}

static const char* nextWord(const char** at, const char* end, s32* size)
{
    while(*at < end && (**at == ' ' || **at == '\t'))
        (*at)++;

    const char* word = *at;

    while(*at < end && (wordChar(**at) || **at == '.'))
        (*at)++;

    *size = (s32)(*at - word);

    return word;
}

// ---@class, ---@field, ---@type, ---@param, ---@return, and JSDoc's.
static void readNote(Reader* reader, const Token* token)
{
    Members* members = reader->members;
    const char* stop = token->at + token->size;
    s32 size = 0;

    for(const char* at = memchr(token->at, '@', (size_t)token->size); at; at = memchr(at, '@', (size_t)(stop - at)))
    {
        const char* tag = ++at;

        while(at < stop && isalpha((u8)*at))
            at++;

        const s32 tagSize = (s32)(at - tag);
        const char* line = at;

        while(line < stop && *line != '\n')
            line++;

#define TAG(text) (tagSize == (s32)STRLEN(text) && memcmp(tag, text, (size_t)tagSize) == 0)

        if(TAG("class"))
        {
            const char* name = nextWord(&at, line, &size);

            if(size)
            {
                reader->noteClass = members_child(members, Root, members_hash(name, size));

                while(at < line && *at == ' ')
                    at++;

                if(at < line && *at == ':')
                    readTypeText(reader, reader->noteClass, at + 1, line);
            }
        }
        else if(TAG("field"))
        {
            static const char* const Access[] = {"public", "private", "protected", "package", NULL};
            const char* name = nextWord(&at, line, &size);

            if(isOneOf(name, size, Access))
                name = nextWord(&at, line, &size);

            if(size && reader->noteClass)
            {
                const s32 field = members_child(members, reader->noteClass, members_hash(name, size));

                while(at < line && (*at == ' ' || *at == '?'))
                    at++;

                const bool function = startsWith(at, line, "fun(") || startsWith(at, line, "function");

                setField(members, field, name, size, function ? SuggestFunc : SuggestVar, reader->file);

                if(!function)
                    readTypeText(reader, field, at, line);
            }
        }
        else if(TAG("type"))
        {
            reader->noteType = members_node(members, 0, 0);
            reader->noteClass = 0;
            readTypeText(reader, reader->noteType, at, line);
        }
        else if(TAG("return") || TAG("returns"))
        {
            reader->noteReturn = members_node(members, 0, 0);
            readTypeText(reader, reader->noteReturn, at, line);
        }
        else if(TAG("param") && reader->noteCount < NamesMax)
        {
            const char* type = NULL;

            while(at < line && *at == ' ')
                at++;

            if(at < line && *at == '{')
            {
                type = at;
                at = findToken(at, line, "}");
                at = at < line ? at + 1 : line;
            }

            const char* name = nextWord(&at, line, &size);

            if(size)
            {
                const s32 node = members_node(members, 0, 0);

                reader->noteNames[reader->noteCount] = members_hash(name, size);
                reader->noteNodes[reader->noteCount++] = node;
                readTypeText(reader, node, type ? type : at, line);
            }
        }

#undef TAG

        at = line;

        if(at >= stop)
            break;
    }
}

// What the annotation above says of this variable.
static void takeNote(Reader* reader, s32 node)
{
    members_link(reader->members, node, reader->noteType);

    if(reader->noteClass)
    {
        members_link(reader->members, node, reader->noteClass);
        members_link(reader->members, reader->noteClass, node);
    }

    reader->noteType = reader->noteClass = 0;
}

// --- Functions and classes ------------------------------------------------------------

// The parameters between the tokens `from` and `to`, known from there on.
static void readParameters(Reader* reader, s32 function, s32 self, s32 from, s32 to)
{
    Members* members = reader->members;
    s32 index = 0;

    for(s32 i = from; i < to;)
    {
        s32 stop = i;

        // to the comma: a type or a value can have its own brackets
        for(s32 depth = 0; stop < to && (depth > 0 || !isSign(reader, stop, ',')); stop++)
        {
            depth += isSign(reader, stop, '<') ? 1 : isSign(reader, stop, '>') ? -1
                                                                               : 0;

            if(tokenAt(reader, stop)->match > stop)
                stop = MIN(tokenAt(reader, stop)->match, to - 1);
        }

        s32 name = i;

        if(reader->language == LangC)
        {
            // the last word: `const Enemy* e`, `u8 pal[16]`
            for(s32 at = i; at < stop && !isSign(reader, at, '['); at++)
                if(isWord(reader, at))
                    name = at;
        }
        else
            while(name < stop && (!isWord(reader, name) || isThe(reader, name, WordModifier) || isThe(reader, name, WordBefore)))
                name++;

        if(name < stop && isWord(reader, name))
        {
            const u32 hash = tokenAt(reader, name)->hash;

            if(hash == reader->self)
                bind(reader, hash, self, name);
            else
            {
                const s32 node = members_child(members, function, parameterHash(index++));

                bind(reader, hash, node, name);

                for(s32 n = 0; n < reader->noteCount; n++)
                    if(reader->noteNames[n] == hash)
                        members_link(members, node, reader->noteNodes[n]);

                const s32 type = isSign(reader, name + 1, '?') ? name + 2 : name + 1;

                if(reader->language == LangC)
                {
                    if(name > i)
                        readType(reader, node, i);
                }
                else if(type < stop && isSign(reader, type, ':'))
                {
                    const char* at = tokenAt(reader, type + 1)->at;

                    if(type + 1 < stop)
                        readTypeText(reader, node, at, stop < reader->count ? tokenAt(reader, stop)->at : reader->end);
                }

                // constructor(private x: number)
                if(isThe(reader, i, WordModifier) && reader->typed && self)
                {
                    const s32 field = members_child(members, self, hash);

                    setField(members, field, tokenAt(reader, name)->at, tokenAt(reader, name)->size, SuggestVar, reader->file);
                    members_link(members, field, node);
                }
            }
        }

        i = stop + 1;
    }

    reader->noteCount = 0;
}

// Reads on inside a function: up to `end`, with its parameters and what `self` is.
static void enterFunction(Reader* reader, s32 function, s32 self, bool bound, s32 end, s32 from, s32 to)
{
    Members* members = reader->members;

    if(!function)
        function = members_node(members, 0, 0);

    enter(reader, InFunction, end, function);
    reader->function = function;

    if(self && bound)
    {
        bind(reader, reader->self, self, from);
        bind(reader, reader->this, self, from);
    }

    members_link(members, members_child(members, function, reader->call), reader->noteReturn);
    reader->noteReturn = 0;

    readParameters(reader, function, self, from, to);
}

static s32 parentOf(const Reader* reader, s32 node)
{
    const s32 parent = node ? reader->members->nodes[node].parent : 0;

    return parent == Root ? 0 : parent;
}

// Where a function's body ends, from the token after its parameters: a `{`, or
// the `;` of one that is only declared. `body` is where it starts.
static s32 braceEnd(const Reader* reader, s32 i, s32* body)
{
    for(s32 at = i; at < reader->count && at < i + 64; at++)
    {
        if(isSign(reader, at, '{'))
        {
            // `): { x: number } {`
            const s32 after = afterMatch(reader, at);

            if(isSign(reader, at - 1, ':') && isSign(reader, after, '{'))
                at = after;

            *body = at;
            return afterMatch(reader, at);
        }

        if(isSign(reader, at, ';') || isSign(reader, at, '}') || (tokenAt(reader, at)->line && at > i && isWord(reader, at)))
            return *body = at;
    }

    return *body = i;
}

// The end of an arrow's or a closure's expression.
static s32 expressionEnd(const Reader* reader, s32 i)
{
    if(isSign(reader, i, '{'))
        return afterMatch(reader, i);

    for(const s32 start = i; i < reader->count; i++)
    {
        const Token* token = tokenAt(reader, i);

        if(token->type == TokenSign && strchr(",;)]}", *token->at))
            break;

        if(i > start && token->line && token->type != TokenSign && token->type != TokenGap)
            break;

        if(token->match > i)
            i = MIN(token->match, reader->count - 1);
    }

    return i;
}

// function name(a, b), at the word `function`. Gives the token to go on from.
static s32 readFunction(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Language language = reader->language;
    const bool local = isThe(reader, i - 1, WordLocal);
    const Context* around = top(reader);
    s32 function = reader->tokens[i].target;
    s32 self = parentOf(reader, function);
    bool bound = language == LangJs && self;
    s32 name = i + 1;

    while(isSign(reader, name, '*'))
        name++;

    if(isWord(reader, name))
    {
        const Token* token = tokenAt(reader, name);

        if(around->type == InClass && around->node)
        {
            // Python's and Rust's methods; `def self.new`
            self = around->node;
            bound = language != LangRust && language != LangPython;

            if(isBetween(reader, name + 1) && isWord(reader, name + 2))
                token = tokenAt(reader, name += 2);

            function = members_child(members, self, token->hash);
            setField(members, function, token->at, token->size, SuggestFunc, reader->file);

            // a Ruby method is called without parentheses too
            if(language == LangRuby)
                members_link(members, function, members_child(members, function, reader->call));

            name++;
        }
        else if(isBetween(reader, name + 1) && isWord(reader, name + 2))
        {
            function = lookName(reader, token->hash);
            name++;

            while(isBetween(reader, name) && isWord(reader, name + 1))
            {
                while(isBetween(reader, name))
                    bound = isSign(reader, name++, ':');

                token = tokenAt(reader, name);
                self = function;
                function = members_child(members, function, token->hash);
                setField(members, function, token->at, token->size, isBetween(reader, ++name) ? SuggestVar : SuggestFunc, reader->file);
            }
        }
        else
        {
            const bool inside = local || (reader->function && language == LangJs);

            function = inside ? declare(reader, name) : lookName(reader, token->hash);
            self = language == LangJs ? function : 0;
            bound = self != 0;

            if(reader->exporting)
                declare(reader, name);

            name++;
        }
    }

    // fn max<T>(a: T)
    if(isSign(reader, name, '<'))
        while(name < reader->count && !isSign(reader, name, '('))
            name++;

    s32 from = name;
    s32 to = name;

    if(isSign(reader, name, '('))
    {
        from = name + 1;
        to = MIN(MAX(tokenAt(reader, name)->match, from), reader->count);
    }

    s32 end = 0;
    s32 body = to;

    if(language == LangLua)
        end = tokenAt(reader, i)->match;
    else if(language == LangPython || language == LangRuby || language == LangMoon)
        end = indentEnd(reader, i);
    else
        end = braceEnd(reader, to + 1, &body);

    // a function being typed has no end yet
    if(end <= i)
        end = reader->count;

    if(!function)
        function = members_node(members, 0, 0);

    // ): Enemy {   -> Enemy {
    if(isSign(reader, to + 1, ':') && language != LangLua)
        readType(reader, members_child(members, function, reader->call), to + 2);
    else if(isSign(reader, to + 1, '-') && isTight(reader, to + 2, '>'))
        readType(reader, members_child(members, function, reader->call), to + 3);

    enterFunction(reader, function, self, bound, end, from, to);

    if(body > to && isSign(reader, body, '{'))
        reader->tokens[body].node = -1;

    return to > from ? to : name;
}

// class Name extends Base {, at the word `class`.
static s32 readClass(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Language language = reader->language;
    s32 at = i + 1;
    s32 class = reader->tokens[i].target;
    const Token* name = NULL;

    // impl<T> Shape for Enemy
    if(isThe(reader, i, WordImpl))
    {
        if(isSign(reader, at, '<'))
            while(at < reader->count && !isSign(reader, at++, '>'))
                ;

        for(s32 n = at; n < reader->count && n < at + 24 && !isSign(reader, n, '{'); n++)
            if(isThe(reader, n, WordFor))
                at = n + 1;
    }

    // enum class, const enum
    while(isThe(reader, at, WordClass))
        at++;

    if(isWord(reader, at) && !isThe(reader, at, WordExtends))
    {
        name = tokenAt(reader, at++);

        if(reader->exporting && language == LangJs)
            declare(reader, at - 1);

        class = lookName(reader, name->hash);
    }
    else if(!class)
        class = members_node(members, 0, 0);

    if(!class)
        return i + 1;

    // a cart's own Vec is not the library's
    members->nodes[class].lib = -1;

    members_link(members, members_child(members, class, reader->call), class);

    s32 end = 0;
    s32 body = at;
    s32 base = 0;

    for(; body < reader->count && body < at + 48 && !isSign(reader, body, '{') && !isSign(reader, body, ';'); body++)
    {
        const bool extends = isThe(reader, body, WordExtends) || (language == LangRuby && isSign(reader, body, '<')) ||
                             (language == LangPython && isSign(reader, body, '('));

        if(tokenAt(reader, body)->line && language != LangC && !extends && !isSign(reader, body, '{'))
            break;

        if(extends && isName(reader, body + 1))
        {
            s32 next = body + 1;
            const s32 other = readPath(reader, &next, false);

            members_link(members, class, other);
            base = base ? base : other;
        }
    }

    if(isSign(reader, body, '{'))
        end = afterMatch(reader, body);
    else if(language == LangPython || language == LangRuby || language == LangMoon)
        end = indentEnd(reader, i);
    else
        // struct Enemy enemies[8];
        return i + 1;

    Context* context = enter(reader, InClass, end, class);

    context->resume = isSign(reader, body, '{') ? body + 1 : body;
    bind(reader, reader->self, class, i);
    bind(reader, reader->this, class, i);
    bind(reader, members_hash_text("super"), base, i);

    // typedef struct { ... } Enemy;
    if(language == LangC && end > body && end <= reader->count)
        for(s32 n = end; n < end + 8 && !isSign(reader, n, ';'); n++)
            if(isName(reader, n) && tokenAt(reader, n)->hash != (name ? name->hash : 0))
                members_link(members, members_child(members, Root, tokenAt(reader, n)->hash), class);

    reader->exporting = false;

    return context->resume;
}

// A field or a method at `i`, straight in a class. Gives the token to go on from.
static s32 readClassMember(Reader* reader, s32 i)
{
    Members* members = reader->members;
    Context* context = top(reader);
    const s32 class = context->node;
    const Language language = reader->language;
    const bool indented = language == LangPython || language == LangRuby || language == LangMoon;

    context->resume = i + 1;

    if(isThe(reader, i, WordFunction) || isThe(reader, i, WordClass) || isThe(reader, i, WordModifier) || !isWord(reader, i))
        return i;

    // attr_accessor :hp, :x
    if(language == LangRuby && tokenAt(reader, i)->size > 5 && memcmp(tokenAt(reader, i)->at, "attr_", 5) == 0)
    {
        for(i++; isSign(reader, i, ':') || isSign(reader, i, ','); i++)
            if(isWord(reader, i + 1))
            {
                const Token* token = tokenAt(reader, ++i);
                const s32 field = members_child(members, class, token->hash);

                setField(members, field, token->at, token->size, SuggestVar, reader->file);
            }

        context->resume = i;
        return i;
    }

    if(indented && (!tokenAt(reader, i)->line || !isName(reader, i)))
        return i;

    // int x, *y;
    if(language == LangC)
    {
        s32 stop = i;

        while(stop < reader->count && !isSign(reader, stop, ';') && !isSign(reader, stop, '}'))
            stop = isSign(reader, stop, '{') ? afterMatch(reader, stop) : stop + 1;

        for(s32 n = i; n < stop; n++)
        {
            const Token* token = tokenAt(reader, n);

            if(token->type == TokenWord && (isSign(reader, n + 1, ',') || isSign(reader, n + 1, ';') || isSign(reader, n + 1, '[') || isSign(reader, n + 1, '=') || isSign(reader, n + 1, '}')))
            {
                const s32 field = members_child(members, class, token->hash);

                setField(members, field, token->at, token->size, SuggestVar, reader->file);

                if(n > i)
                    readType(reader, isSign(reader, n + 1, '[') ? members_child(members, field, reader->item) : field, i);
            }
        }

        context->resume = stop + 1;
        return stop;
    }

    const Token* token = tokenAt(reader, i);
    const s32 field = members_child(members, class, token->hash);
    s32 at = i + 1;

    while(isSign(reader, at, '?') || isSign(reader, at, '!'))
        at++;

    const bool typeArguments = isSign(reader, at, '<') && reader->typed;

    if(typeArguments)
        while(at < reader->count && !isSign(reader, at, '('))
            at++;

    // hit(power) {
    if(isSign(reader, at, '(') && !indented)
    {
        const s32 to = MIN(MAX(tokenAt(reader, at)->match, at + 1), reader->count);
        s32 body = 0;
        const s32 end = braceEnd(reader, to + 1, &body);

        if(!isText(reader, i, "constructor"))
            setField(members, field, token->at, token->size, SuggestFunc, reader->file);

        if(isSign(reader, to + 1, ':'))
            readType(reader, members_child(members, field, reader->call), to + 2);

        context->resume = MAX(end, to + 1);
        enterFunction(reader, field, class, true, MAX(end, to + 1), at + 1, to);

        if(isSign(reader, body, '{'))
            reader->tokens[body].node = -1;

        return to;
    }

    // Wren's getter
    if(isSign(reader, at, '{') && language == LangWren)
    {
        setField(members, field, token->at, token->size, SuggestVar, reader->file);
        context->resume = afterMatch(reader, at);
        return at;
    }

    setField(members, field, token->at, token->size, SuggestVar, reader->file);

    if(isSign(reader, at, ':') && !indented)
    {
        const bool function = isSign(reader, at + 1, '(') && isArrow(reader, afterMatch(reader, at + 1));

        if(function)
            setField(members, field, token->at, token->size, SuggestFunc, reader->file);
        else if(isSign(reader, at + 1, '{'))
        {
            // pos: { x: number }
            context->resume = afterMatch(reader, at + 1);
            enter(reader, InClass, afterMatch(reader, at + 1), field)->resume = at + 2;
            return at + 2;
        }
        else
            readType(reader, field, at + 1);
    }

    // to the end of the field
    s32 stop = at;
    s32 angles = 0;

    for(; stop < reader->count && !isSign(reader, stop, ';') && !isSign(reader, stop, '}'); stop++)
    {
        if(stop > at && tokenAt(reader, stop)->line && isWord(reader, stop))
            break;

        if(isSign(reader, stop, ',') && angles <= 0)
            break;

        angles += isSign(reader, stop, '<') ? 1 : isSign(reader, stop, '>') ? -1
                                                                            : 0;

        if(isAssign(reader, stop) || (indented && isSign(reader, stop, ':') && stop == at))
        {
            readValue(reader, field, stop + 1);
            angles = -1000;
        }

        if(tokenAt(reader, stop)->match > stop)
            stop = MIN(tokenAt(reader, stop)->match, reader->count - 1);
    }

    context->resume = MAX(stop, i + 1);

    return i + 1;
}

// --- The whole text ------------------------------------------------------------------

// The function a list is sorted by: it gets two of the items.
static s32 comparerOf(Members* members, s32 list)
{
    const s32 function = members_node(members, 0, 0);

    for(s32 i = 0; i < 2; i++)
        members_link(members, members_child(members, function, parameterHash(i)), members_child(members, list, members_hash_text("[]")));

    return function;
}

// What a new item of a table, a list or a call can be, at its first token.
static void readItem(Reader* reader, s32 i)
{
    Members* members = reader->members;
    Context* context = top(reader);
    const Token* token = tokenAt(reader, i);

    if(i >= context->end)
        return;

    if(context->type == InGroup)
    {
        readValue(reader, context->node, i);
        return;
    }

    if(context->type == InList)
    {
        if(startsValue(reader, i))
            readValue(reader, members_child(members, context->node, reader->item), i);
        return;
    }

    if(context->type == InTable)
    {
        const bool lua = reader->language == LangLua || reader->language == LangSquirrel;

        // get x() {, async load() {
        while(!lua && isWord(reader, i) && isWord(reader, i + 1))
            token = tokenAt(reader, ++i);

        if(token->type == TokenWord || (!lua && token->type == TokenString && token->size > 2))
        {
            const bool quoted = token->type == TokenString;
            const char* name = quoted ? token->at + 1 : token->at;
            const s32 size = quoted ? token->size - 2 : token->size;
            const bool pair = lua ? isAssign(reader, i + 1) : isSign(reader, i + 1, ':');
            const bool method = !lua && !quoted && isSign(reader, i + 1, '(') && isSign(reader, afterMatch(reader, i + 1), '{');
            const bool same = !lua && !quoted && (isSign(reader, i + 1, ',') || i + 2 == context->end);

            if(pair || method || same)
            {
                const s32 field = members_child(members, context->node, members_hash(name, size));
                const bool function = method || (pair && (isThe(reader, i + 2, WordFunction) || isArrow(reader, i + 3) ||
                                                          (isSign(reader, i + 2, '(') && isArrow(reader, afterMatch(reader, i + 2)))));

                // the name of the field is not a variable here
                reader->tokens[i].node = -1;

                if(!quoted || (size && wordStart(*name)))
                    setField(members, field, name, size, function ? SuggestFunc : SuggestVar, reader->file);

                if(pair)
                    readValue(reader, field, i + 2);
                else if(same)
                    members_link(members, field, lookName(reader, token->hash));
                else
                {
                    const s32 to = tokenAt(reader, i + 1)->match;
                    const s32 body = to + 1;

                    reader->tokens[body].node = -1;
                    enterFunction(reader, field, context->node, true, afterMatch(reader, body), i + 2, to);
                }

                return;
            }
        }

        // ...base
        if(!lua && isSign(reader, i, '.') && isName(reader, i + 3))
        {
            readValue(reader, context->node, i + 3);
            return;
        }

        const bool keyed = lua && isSign(reader, i, '[') && isAssign(reader, afterMatch(reader, i));
        const s32 value = keyed ? afterMatch(reader, i) + 1 : i;

        if(lua && startsValue(reader, value))
            readValue(reader, members_child(members, context->node, reader->item), value);

        return;
    }

    if(context->type != InCall || !startsValue(reader, i))
        return;

    const s32 callee = context->node;
    const s32 owner = parentOf(reader, callee);
    s32 target = 0;

    if(callee == reader->setmetatable)
    {
        if(context->index == 0)
        {
            s32 object = members_node(members, 0, 0);

            members_link(members, context->made, object);
            readValue(reader, object, i);

            // the object itself, when it has a name
            if(isName(reader, i))
            {
                s32 next = i;
                object = readPath(reader, &next, false);
            }

            context->made = object;
            return;
        }

        if(isSign(reader, i, '{'))
        {
            const s32 meta = members_node(members, 0, 0);

            members_link(members, context->made, childNamed(members, meta, "__index"));
            readValue(reader, meta, i);
        }
        else if(isName(reader, i))
        {
            s32 next = i;
            const s32 class = readPath(reader, &next, false);

            members_link(members, context->made, class);

            // in a function it makes the class's objects, and the methods see their fields
            if(reader->function)
                members_link(members, class, context->made);
        }

        return;
    }

    if(callee == reader->tableInsert || callee == reader->tableSort)
    {
        if(context->index == 0 && isName(reader, i))
        {
            s32 next = i;
            context->made = readPath(reader, &next, false);
        }
        else if(context->index > 0 && callee == reader->tableInsert)
            readValue(reader, members_child(members, context->made, reader->item), i);
        else if(context->index > 0)
            readValue(reader, comparerOf(members, context->made), i);

        return;
    }

    static const char* const Adders[] = {"push", "unshift", "append", "add", "insert", "push_back", NULL};
    static const char* const Callers[] = {"forEach", "map", "filter", "find", "some", "every", "findIndex", "findLast", "flatMap",
                                          "for_each", "any", "all", "retain", "position", "each", NULL};
    const s32 field = members->nodes[callee].field;
    const char* name = field >= 0 ? members->fields[field].name : "";
    const s32 size = (s32)strlen(name);

    if(owner && isOneOf(name, size, Adders))
        target = members_child(members, owner, reader->item);
    else
        target = members_child(members, callee, parameterHash(context->index));

    if(owner && size == 4 && memcmp(name, "sort", 4) == 0)
        target = comparerOf(members, owner);

    if(owner && isOneOf(name, size, Callers) && context->index == 0)
    {
        // a function of its own for each call
        target = members_node(members, 0, 0);
        members_link(members, members_child(members, target, parameterHash(0)), members_child(members, owner, reader->item));
    }

    readValue(reader, target, i);
}

static bool isParen(const Reader* reader, s32 i, char open)
{
    return isSign(reader, i, open) && tokenAt(reader, i)->match > i;
}

static void takeLoop(Reader* reader, s32 i)
{
    if(reader->loopAt != i)
        return;

    for(s32 n = 0; n < reader->loopCount; n++)
        bind(reader, reader->loopNames[n], reader->loopNodes[n], i);

    reader->loopAt = -1;
}

// for i, e in ipairs(enemies) do; for e in enemies:; for(const e of enemies)
static s32 readFor(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Language language = reader->language;
    const bool parens = isParen(reader, i + 1, '(') && language != LangLua && language != LangPython && language != LangRust;
    const s32 first = parens ? i + 2 : i + 1;
    s32 in = first;

    // what the loop's parentheses declare is known in its body
    if(parens)
        enter(reader, InBlock, expressionEnd(reader, afterMatch(reader, i + 1)), 0);

    while(in < reader->count && in < first + 24 && !isThe(reader, in, WordIn) && !isAssign(reader, in) && !isSign(reader, in, ';'))
        in++;

    if(!isThe(reader, in, WordIn))
        return i + 1;

    s32 from = in + 1;

    while(isSign(reader, from, '&') || isThe(reader, from, WordBefore))
        from++;

    // ipairs(enemies): the list is in the parentheses
    if((isText(reader, from, "ipairs") || isText(reader, from, "pairs") || isText(reader, from, "enumerate") || isText(reader, from, "reversed")) &&
       isSign(reader, from + 1, '('))
        from += 2;

    s32 item = 0;
    s32 next = from;

    if(isName(reader, from) || isSign(reader, from, '@'))
        item = members_child(members, readPath(reader, &next, false), reader->item);
    else if((isSign(reader, from, '{') && language == LangLua) || isSign(reader, from, '['))
    {
        const s32 list = members_node(members, 0, 0);

        reader->tokens[from].target = list;
        item = members_child(members, list, reader->item);
    }

    reader->loopCount = 0;

    for(s32 n = first; n < in; n++)
        if(isName(reader, n) && reader->loopCount < NamesMax)
        {
            reader->loopNames[reader->loopCount] = tokenAt(reader, n)->hash;
            reader->loopNodes[reader->loopCount++] = members_node(members, 0, tokenAt(reader, n)->hash);
        }

    // the last one is the item, and the ones before it are its place
    if(reader->loopCount)
        members_link(members, reader->loopNodes[reader->loopCount - 1], item);

    if(parens || language == LangPython || language == LangMoon)
    {
        reader->loopAt = in;
        takeLoop(reader, in);
        return in + 1;
    }

    reader->loopAt = -1;

    // its block is near
    for(s32 n = in; n < reader->count && n < in + 400;)
    {
        if(language == LangLua ? isThe(reader, n, WordDo) : isSign(reader, n, '{'))
        {
            reader->loopAt = n;
            break;
        }

        n = afterMatch(reader, n);
    }

    return in + 1;
}

// local a, b = x, y; const {a, b} = x; let e: Enemy = x
static s32 readLocal(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Language language = reader->language;
    Context* context = top(reader);
    s32 at = i + 1;

    context->nameCount = context->nameAt = 0;

    while(isThe(reader, at, WordBefore) || isThe(reader, at, WordModifier))
        at++;

    if(isThe(reader, at, WordFunction) || isThe(reader, at, WordClass))
        return i + 1;

    // the names of a table's fields
    if(isParen(reader, at, '{') && language == LangJs)
    {
        const s32 end = tokenAt(reader, at)->match;
        s32 from = 0;

        if(isAssign(reader, end + 1) && isName(reader, end + 2))
        {
            s32 next = end + 2;
            from = readPath(reader, &next, false);
        }

        for(s32 n = at + 1; n < end; n++)
            if(isName(reader, n))
            {
                const s32 field = members_child(members, from, tokenAt(reader, n)->hash);

                setField(members, field, tokenAt(reader, n)->at, tokenAt(reader, n)->size, SuggestVar, reader->file);

                // { a: b }
                if(isSign(reader, n + 1, ':') && isName(reader, n + 2))
                    n += 2;

                members_link(members, declare(reader, n), field);
            }

        return end + 1;
    }

    s32 names[NamesMax];
    s32 count = 0;

    for(;;)
    {
        if(!isName(reader, at))
            break;

        if(count < NamesMax)
            names[count++] = at;

        at++;

        // <const>
        if(language == LangLua && isSign(reader, at, '<'))
            at += 3;

        if(!isSign(reader, at, ',') || (language != LangLua && language != LangMoon))
            break;

        at++;
    }

    if(!count)
        return i + 1;

    s32 nodes[NamesMax];
    s32 type = 0;

    while(isSign(reader, at, '!') || isSign(reader, at, '?'))
        at++;

    if(isSign(reader, at, ':') && language != LangLua)
    {
        type = members_node(members, 0, 0);
        readType(reader, type, ++at);

        for(s32 angles = 0; at < reader->count && !isAssign(reader, at) && !isSign(reader, at, ';') && !(tokenAt(reader, at)->line && isWord(reader, at)); at++)
        {
            if((isSign(reader, at, ',') || isSign(reader, at, ')')) && angles <= 0)
                break;

            angles += isSign(reader, at, '<') ? 1 : isSign(reader, at, '>') ? -1
                                                                            : 0;

            if(tokenAt(reader, at)->match > at)
                at = MIN(tokenAt(reader, at)->match, reader->count - 1);
        }
    }

    // the value is read before the names are known: local x = x
    s32 value = 0;

    if(isAssign(reader, at))
    {
        value = members_node(members, 0, 0);
        readValue(reader, value, at + 1);
    }

    for(s32 n = 0; n < count; n++)
        nodes[n] = declare(reader, names[n]);

    members_link(members, nodes[0], type);
    takeNote(reader, nodes[0]);

    if(value)
    {
        // what goes to the value goes to the name itself
        const s32 start = at + 1;

        for(s32 n = start; n < start + 4 && n < reader->count; n++)
            if(reader->tokens[n].target == value)
                reader->tokens[n].target = nodes[0];

        for(s32 l = members->nodes[value].link; l; l = members->links[l].next)
            members_link(members, nodes[0], members->links[l].to);

        context->value = nodes[0];

        for(s32 n = 0; n < count; n++)
            context->names[n] = nodes[n];

        context->nameCount = count;
        context->nameAt = 1;

        return at + 1;
    }

    return at;
}

// An arrow function at `i`: `e => ...`, `(a, b) => ...`, or Rust's `|e| ...`.
static bool readArrow(Reader* reader, s32 i, s32* next)
{
    const Token* token = tokenAt(reader, i);
    s32 from = i;
    s32 to = i + 1;
    s32 arrow = i + 1;

    // a => a => a...: each one would look for its end again
    if(reader->depth + 1 >= DepthMax)
        return false;

    if(isParen(reader, i, '('))
    {
        from = i + 1;
        to = token->match;
        arrow = to + 1;

        // (a: number): Enemy =>
        if(reader->typed && isSign(reader, arrow, ':'))
            for(s32 n = arrow + 1; n < arrow + 12; n++)
                if(isArrow(reader, n))
                {
                    arrow = n;
                    break;
                }
    }
    else if(isSign(reader, i, '|') && reader->language == LangRust && token->target)
    {
        for(from = to = i + 1; to < reader->count && to < i + 32 && !isSign(reader, to, '|'); to++)
            ;

        enterFunction(reader, token->target, 0, false, MAX(expressionEnd(reader, to + 1), to + 1), from, to);
        *next = to + 1;
        return true;
    }
    else if(token->type != TokenWord)
        return false;

    if(!isArrow(reader, arrow))
        return false;

    const s32 body = arrow + 2;
    s32 function = token->target;

    if(!function)
        function = members_node(reader->members, 0, 0);

    enterFunction(reader, function, 0, false, MAX(expressionEnd(reader, body), body), from, to);

    if(isSign(reader, body, '{'))
        reader->tokens[body].node = -1;
    else
        // what the expression is, it returns
        readValue(reader, members_child(reader->members, function, reader->call), body);

    *next = body;

    return true;
}

// In C, `Enemy* e = ...` and `Enemy spawn(int x) {`.
static bool readTyped(Reader* reader, s32 i, s32* next)
{
    if(isBetween(reader, i - 1) || isSign(reader, i - 1, '>'))
        return false;

    s32 name = i + 1;

    while(isSign(reader, name, '*') || isThe(reader, name, WordModifier))
        name++;

    if(!isName(reader, name))
        return false;

    const bool function = isSign(reader, name + 1, '(');

    if(!function && !isSign(reader, name + 1, '=') && !isSign(reader, name + 1, ';') && !isSign(reader, name + 1, ',') && !isSign(reader, name + 1, '['))
        return false;

    // return x; else f();
    if(isWord(reader, i) && (isThe(reader, i, WordReturn) || isText(reader, i, "else") || isText(reader, i, "goto")))
        return false;

    if(function)
    {
        const s32 to = tokenAt(reader, name + 1)->match;

        if(reader->function || to <= name || !isSign(reader, to + 1, '{'))
            return false;

        const s32 node = lookName(reader, tokenAt(reader, name)->hash);

        readType(reader, members_child(reader->members, node, reader->call), i);
        enterFunction(reader, node, 0, false, afterMatch(reader, to + 1), name + 2, to);
        reader->tokens[to + 1].node = -1;
        *next = to + 1;

        return true;
    }

    const s32 node = declare(reader, name);

    readType(reader, isSign(reader, name + 1, '[') ? members_child(reader->members, node, reader->item) : node, i);

    if(isAssign(reader, name + 1))
        readValue(reader, node, name + 2);

    *next = name + 1;

    return true;
}

static s32 openBracket(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Token* token = tokenAt(reader, i);
    const char sign = *token->at;
    const s32 end = token->match > i ? token->match : i + 1;
    const Language language = reader->language;
    s32 next = 0;

    if(sign == '(')
    {
        if(token->node > 0)
        {
            Context* context = enter(reader, InCall, end, token->node);
            context->made = token->target;
        }
        else if(language == LangJs && readArrow(reader, i, &next))
            return next;
        else
            enter(reader, InGroup, end, token->target);

        readItem(reader, i + 1);
        return i + 1;
    }

    if(sign == '[')
    {
        // a[1] is not a list
        if(!token->target && isBetween(reader, i - 1))
            return i + 1;

        if(token->target)
            members_link(members, token->target, reader->array);

        enter(reader, InList, end, token->target);

        if(token->target)
            readItem(reader, i + 1);

        return i + 1;
    }

    // the body of a function that is already open
    if(token->node == -1)
        return i + 1;

    const Token* before = tokenAt(reader, i - 1);
    const bool value = token->target || (before->type == TokenSign && strchr("(,[=:?|", *before->at)) || isThe(reader, i - 1, WordReturn);

    if(language == LangLua || ((language == LangJs || language == LangRust || language == LangSquirrel) && value))
    {
        enter(reader, InTable, end, token->target);
        readItem(reader, i + 1);
    }
    else if(language == LangPython || language == LangMoon || language == LangRuby)
        enter(reader, InGroup, end, 0);
    else
        enter(reader, InBlock, end, 0);

    takeLoop(reader, i);

    return i + 1;
}

static bool ownBlock(const Reader* reader, s32 i)
{
    return reader->language == LangLua && tokenAt(reader, i)->match > i;
}

// One word that is not a name. Gives the token to go on from.
static s32 readWord(Reader* reader, s32 i)
{
    const Token* token = tokenAt(reader, i);
    const Language language = reader->language;

    switch((Word)token->word)
    {
        case WordFunction:
            return readFunction(reader, i);

        case WordClass:
        case WordImpl:
            return readClass(reader, i);

        case WordType:
            // type Point = { x: number }
            if(reader->typed && isWord(reader, i + 1) && isAssign(reader, i + 2))
            {
                const s32 node = members_child(reader->members, Root, tokenAt(reader, i + 1)->hash);

                if(isSign(reader, i + 3, '{'))
                {
                    enter(reader, InClass, afterMatch(reader, i + 3), node)->resume = i + 4;
                    return i + 4;
                }

                readType(reader, node, i + 3);
                return i + 3;
            }

            return i;

        case WordLocal:
            return readLocal(reader, i);

        case WordFor:
            return readFor(reader, i);

        case WordDo:
        case WordThen:
        case WordElse:
        case WordRepeat:
            if(ownBlock(reader, i))
            {
                enter(reader, InBlock, token->match, 0);
                takeLoop(reader, i);
            }

            return i + 1;

        case WordReturn:
            if(startsValue(reader, i + 1))
            {
                const s32 given = reader->function ? members_child(reader->members, reader->function, reader->call) : reader->module;
                readValue(reader, given, i + 1);
            }

            return i + 1;

        case WordOr:
            readValue(reader, top(reader)->value, i + 1);
            return i + 1;

        case WordExport:
            reader->exporting = true;

            // export default Enemy
            if(isText(reader, i + 1, "default"))
            {
                reader->exporting = false;
                readValue(reader, reader->module, i + 2);

                if(isThe(reader, i + 2, WordClass))
                    reader->tokens[i + 2].target = reader->module;
            }

            return i + 1;

        default:
            break;
    }

    s32 next = 0;

    if(language == LangC && readTyped(reader, i, &next))
        return next;

    return i + 1;
}

// A name at `i`: what it is used for, and what it gets.
static s32 readUse(Reader* reader, s32 i)
{
    Members* members = reader->members;
    const Language language = reader->language;
    const Token* token = tokenAt(reader, i);
    s32 next = i;

    if(language == LangJs && token->type == TokenWord && readArrow(reader, i, &next))
        return next;

    if(language == LangC && readTyped(reader, i, &next))
        return next;

    // e = Enemy(): in a function of Python and Ruby it is a new variable
    if((language == LangPython || language == LangRuby) && isAssign(reader, i + 1) && reader->function && token->type == TokenWord && !findName(reader, token->hash))
        declare(reader, i);

    // import * as E from "./enemy"; import E from "./enemy"
    if(language == LangJs && isText(reader, i, "import"))
    {
        for(s32 n = i + 1; n < i + 40 && n < reader->count && !isSign(reader, n, ';'); n++)
            if(tokenAt(reader, n)->type == TokenString && tokenAt(reader, n)->size > 2 && isText(reader, n - 1, "from"))
            {
                const s32 module = moduleNode(members, tokenAt(reader, n)->at + 1, tokenAt(reader, n)->size - 2);
                const s32 name = isSign(reader, i + 1, '*') ? i + 3 : i + 1;

                if(isWord(reader, name))
                    members_link(members, lookName(reader, tokenAt(reader, name)->hash), module);

                return n + 1;
            }

        return i + 1;
    }

    const s32 node = readPath(reader, &next, true);

    if(isAssign(reader, next) && node)
    {
        const s32 value = next + 1;
        const bool function = isThe(reader, value, WordFunction) || isArrow(reader, value + 1) ||
                              (isSign(reader, value, '(') && isArrow(reader, afterMatch(reader, value)));

        if(function && members->nodes[node].field >= 0)
            members->fields[members->nodes[node].field].kind = SuggestFunc;

        takeNote(reader, node);
        top(reader)->nameCount = 0;

        if(startsValue(reader, value))
            readValue(reader, node, value);
        else
            top(reader)->value = node;
    }
    else if(language == LangPython && token->type == TokenWord && next == i + 1 && isSign(reader, next, ':') && isName(reader, next + 1) && token->line)
        readType(reader, node, next + 1);
    else if(language == LangSquirrel && isSign(reader, next, '<') && isTight(reader, next + 1, '-'))
        readValue(reader, node, next + 2);

    return i + 1;
}

// list.each do |e|, list.each { |e| ... }
static void readRubyBlock(Reader* reader, s32 i)
{
    Members* members = reader->members;

    if(!(isThe(reader, i - 1, WordDo) || isSign(reader, i - 1, '{')))
        return;

    s32 name = i - 2;
    s32 last = 0;

    for(s32 n = i + 1; n < i + 12 && !isSign(reader, n, '|'); n++)
        if(isName(reader, n))
        {
            // each_with_index { |e, i| }
            if(!last)
                last = n;
        }

    if(!last || !isWord(reader, name) || !isSign(reader, name - 1, '.'))
        return;

    // back to where the list's name starts
    s32 first = name - 2;

    while(first > 1 && isSign(reader, first - 1, '.') && isWord(reader, first - 2))
        first -= 2;

    if(isSign(reader, first - 1, '@'))
        first--;

    if(!isWord(reader, first) && !isSign(reader, first, '@'))
        return;

    // the list alone, without `.each`
    const s32 count = reader->count;
    s32 next = first;

    reader->count = name - 1;
    const s32 list = readPath(reader, &next, false);
    reader->count = count;

    const s32 node = members_node(members, 0, tokenAt(reader, last)->hash);

    bind(reader, tokenAt(reader, last)->hash, node, last);
    members_link(members, node, members_child(members, list, reader->item));
}

static void readText(Reader* reader)
{
    for(s32 i = 0; i < reader->count;)
    {
        while(reader->depth > ContextRoot && i >= top(reader)->end)
            leave(reader, i);

        Context* context = top(reader);
        const Token* token = &reader->tokens[i];

        if(token->type == TokenNote)
        {
            readNote(reader, token);
            i++;
            continue;
        }

        if(context->type == InClass && context->node && i >= context->resume && token->type != TokenGap)
        {
            const s32 next = readClassMember(reader, i);

            if(next != i)
            {
                i = next;
                continue;
            }
        }

        if(token->type == TokenSign)
        {
            const char sign = *token->at;
            const bool between = isWord(reader, i + 1);

            if(strchr("([{", sign))
            {
                i = openBracket(reader, i);
                continue;
            }

            if(sign == '@' && between && (reader->language == LangRuby || reader->language == LangMoon))
            {
                const s32 next = readUse(reader, i);
                i = MAX(next, i + 2);
                continue;
            }

            // the field after a dot was read with its object
            if(between && (sign == '.' || (sign == ':' && (reader->language == LangLua || (reader->language == LangRust && isTight(reader, i, ':')))) ||
                           (sign == '>' && reader->language == LangC && isSign(reader, i - 1, '-') && token->tight)))
            {
                i += 2;
                continue;
            }

            if(sign == '|' && reader->language == LangRuby)
                readRubyBlock(reader, i);

            s32 next = 0;

            if(sign == '|' && reader->language == LangRust && token->target && readArrow(reader, i, &next))
            {
                i = next;
                continue;
            }

            if(sign == ',' && context->nameAt < context->nameCount && isScope(context->type))
                readValue(reader, context->names[context->nameAt++], i + 1);
            else if(sign == ',' || (sign == ';' && context->type == InTable))
            {
                context->value = 0;
                context->index++;

                if(context->node || context->type == InTable)
                    if(!isScope(context->type))
                        readItem(reader, i + 1);
            }
            else if(sign == ';')
                context->value = context->nameCount = 0;
            else if((sign == '|' || sign == '&' || sign == '?') && isTight(reader, i + 1, sign))
            {
                readValue(reader, context->value, i + 2);
                i++;
            }
            else if(sign == '?' || (sign == ':' && reader->language == LangJs))
                readValue(reader, context->value, i + 1);

            i++;
            continue;
        }

        if(token->type != TokenWord)
        {
            i++;
            continue;
        }

        // a new line is a new statement
        if(token->line && token->word != WordOr && isScope(context->type) && tokenAt(reader, i - 1)->type != TokenSign)
            context->value = context->nameCount = 0;

        if(token->node == -1)
        {
            i++;
            continue;
        }

        const s32 next = token->word == WordName ? readUse(reader, i) : readWord(reader, i);
        i = MAX(next, i + 1);
    }

    while(reader->depth > ContextRoot)
        leave(reader, reader->count);

    forget(reader, 0, reader->count);
}

void members_read(Members* members, const tic_script* script, const SuggestSource* source, s32 file)
{
    Reader* reader = calloc(1, sizeof(Reader));

    if(!reader)
        return;

    *reader = (Reader){
        .members = members,
        .script = script,
        .language = members_language(script),
        .typed = isTypescript(script),
        .text = source->text,
        .end = source->text + source->size,
        .file = file,
        .loopAt = -1,
        .call = members_hash_text("()"),
        .item = members_hash_text("[]"),
        .self = members_hash_text("self"),
        .this = members_hash_text("this"),
        .requires = childNamed(members, Root, "require"),
    };

    const bool js = reader->language == LangJs;

    if(reader->language == LangLua || reader->language == LangMoon)
    {
        reader->string = members_library(members, "string");
        reader->setmetatable = childNamed(members, Root, "setmetatable");
        reader->tableInsert = members_library(members, "table.insert");
        reader->tableRemove = members_library(members, "table.remove");
        reader->tableSort = members_library(members, "table.sort");
    }
    else if(js || reader->language == LangPython || reader->language == LangRuby)
    {
        reader->string = members_library(members, js ? "String()" : reader->language == LangRuby ? "String.new()"
                                                                                                 : "str()");
        reader->array = members_library(members, js ? "Array()" : reader->language == LangRuby ? "Array.new()"
                                                                                               : "list()");
    }

    reader->module = source->name ? moduleNode(members, source->name, (s32)strlen(source->name)) : members_node(members, 0, 0);

    fillWords(reader);
    readTokens(reader, source);

    if(!matchTokens(reader, false))
        matchTokens(reader, true);

    reader->contexts[ContextRoot] = (Context){.type = InBlock, .end = INT32_MAX};

    if(js)
    {
        const s32 module = members_node(members, 0, 0);
        const s32 exports = childNamed(members, module, "exports");

        members_link(members, exports, reader->module);
        members_link(members, reader->module, exports);
        bind(reader, members_hash_text("module"), module, 0);
        bind(reader, members_hash_text("exports"), reader->module, 0);

        // from the first letter on
        for(s32 i = 0; i < reader->activeCount; i++)
            reader->active[i].start = 0;
    }

    readText(reader);

    free(reader->tokens);
    free(reader->active);
    free(reader);
}
