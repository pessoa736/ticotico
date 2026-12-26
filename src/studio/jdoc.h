#pragma once

#include "tic.h"

#include <stdbool.h>
#include <stddef.h>

// JSON as the two protocols of the studio read and write it: the language
// server client (lsp.c) and the server an assistant talks to (mcp.c). A value
// is the index of its token, and -1 is no value, so lookups chain. The small
// reader of ext/json.h keeps one document for the whole program and finds a key
// wherever it is; this one takes any number of them, on any thread.

typedef struct
{
    const char* text;
    struct jsmntok* tokens;
    s32 count;
} JDoc;

// False when it is not JSON, or without memory. The text stays the caller's.
bool jdoc_parse(JDoc* json, const char* text, size_t size);
void jdoc_free(JDoc* json);

typedef enum
{
    JDocNone,
    JDocObject,
    JDocArray,
    JDocString,
    JDocNumber,
    JDocBool,
    JDocNull,
} JDocKind;

JDocKind jdoc_kind(const JDoc* json, s32 value);

// The bytes of a value: a string's without its quotes and as it was written.
const char* jdoc_raw(const JDoc* json, s32 value, s32* size);

// The value of `key` in an object.
s32 jdoc_member(const JDoc* json, s32 object, const char* key);

// How many values an array has, or keys an object, and the `index`-th of an
// array.
s32 jdoc_size(const JDoc* json, s32 value);
s32 jdoc_item(const JDoc* json, s32 array, s32 index);

// The index after a value, its children and all.
s32 jdoc_skip(const JDoc* json, s32 value);

// A string with its escapes undone, for the caller to free; NULL when the
// value is not a string.
char* jdoc_string(const JDoc* json, s32 value);

// A number cut to a whole one, or `fallback` when the value is not one.
s32 jdoc_int(const JDoc* json, s32 value, s32 fallback);
bool jdoc_true(const JDoc* json, s32 value);

// The text as a string of JSON, with its quotes, for the caller to free.
char* jdoc_quote(const char* text);
