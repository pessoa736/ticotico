#include "jdoc.h"

#define JSMN_STATIC
#include <jsmn.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool jdoc_parse(JDoc* json, const char* text, size_t size)
{
    *json = (JDoc){.text = text};

    for(s32 capacity = 256;; capacity *= 2)
    {
        jsmntok_t* tokens = realloc(json->tokens, (size_t)capacity * sizeof *tokens);

        if(!tokens)
            break;

        json->tokens = tokens;

        jsmn_parser parser;
        jsmn_init(&parser);
        json->count = jsmn_parse(&parser, text, size, tokens, (unsigned)capacity);

        if(json->count > 0)
            return true;

        if(json->count != JSMN_ERROR_NOMEM)
            break;
    }

    jdoc_free(json);
    return false;
}

void jdoc_free(JDoc* json)
{
    free(json->tokens);
    *json = (JDoc){0};
}

static const jsmntok_t* token(const JDoc* json, s32 value)
{
    return value >= 0 && value < json->count ? &json->tokens[value] : NULL;
}

JDocKind jdoc_kind(const JDoc* json, s32 value)
{
    const jsmntok_t* t = token(json, value);

    if(!t)
        return JDocNone;

    switch(t->type)
    {
        case JSMN_OBJECT: return JDocObject;
        case JSMN_ARRAY: return JDocArray;
        case JSMN_STRING: return JDocString;
        case JSMN_PRIMITIVE:
            switch(json->text[t->start])
            {
                case 't':
                case 'f': return JDocBool;
                case 'n': return JDocNull;
                default: return JDocNumber;
            }
        default: return JDocNone;
    }
}

const char* jdoc_raw(const JDoc* json, s32 value, s32* size)
{
    const jsmntok_t* t = token(json, value);

    *size = t ? t->end - t->start : 0;
    return t ? json->text + t->start : NULL;
}

s32 jdoc_skip(const JDoc* json, s32 value)
{
    s32 pending = 1;

    while(pending > 0 && value < json->count)
    {
        pending += json->tokens[value].size - 1;
        value++;
    }

    return value;
}

static s32 hex4(const char* text, const char* end)
{
    s32 value = 0;

    if(end - text < 4)
        return -1;

    for(s32 i = 0; i < 4; i++)
    {
        const char c = text[i];
        const s32 digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                                       : c >= 'A' && c <= 'F'   ? c - 'A' + 10
                                                                                : -1;
        if(digit < 0)
            return -1;

        value = value * 16 + digit;
    }

    return value;
}

static char* putUtf8(char* out, u32 code)
{
    if(code < 0x80)
        *out++ = (char)code;
    else if(code < 0x800)
    {
        *out++ = (char)(0xc0 | code >> 6);
        *out++ = (char)(0x80 | (code & 0x3f));
    }
    else if(code < 0x10000)
    {
        *out++ = (char)(0xe0 | code >> 12);
        *out++ = (char)(0x80 | (code >> 6 & 0x3f));
        *out++ = (char)(0x80 | (code & 0x3f));
    }
    else
    {
        *out++ = (char)(0xf0 | code >> 18);
        *out++ = (char)(0x80 | (code >> 12 & 0x3f));
        *out++ = (char)(0x80 | (code >> 6 & 0x3f));
        *out++ = (char)(0x80 | (code & 0x3f));
    }

    return out;
}

// The bytes between two quotes into `out`, which has room for as many: an
// escape is never shorter than what it stands for.
static void unescape(const char* text, const char* end, char* out)
{
    while(text < end)
    {
        if(*text != '\\' || text + 1 >= end)
        {
            *out++ = *text++;
            continue;
        }

        const char c = text[1];
        text += 2;

        switch(c)
        {
            case 'n': *out++ = '\n'; break;
            case 'r': *out++ = '\r'; break;
            case 't': *out++ = '\t'; break;
            case 'b': *out++ = '\b'; break;
            case 'f': *out++ = '\f'; break;
            case 'u':
            {
                s32 code = hex4(text, end);

                if(code < 0)
                    break;

                text += 4;

                // two halves of a character beyond the first 65536
                if(code >= 0xd800 && code < 0xdc00 && end - text >= 6 && text[0] == '\\' && text[1] == 'u')
                {
                    const s32 low = hex4(text + 2, end);

                    if(low >= 0xdc00 && low < 0xe000)
                    {
                        code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
                        text += 6;
                    }
                }

                // a half on its own is no character, and a zero would cut the
                // text: both show as one that is missing
                if(code == 0 || (code >= 0xd800 && code < 0xe000))
                    code = '?';

                out = putUtf8(out, (u32)code);
                break;
            }
            default: *out++ = c; break;
        }
    }

    *out = '\0';
}

char* jdoc_string(const JDoc* json, s32 value)
{
    if(jdoc_kind(json, value) != JDocString)
        return NULL;

    s32 size = 0;
    const char* raw = jdoc_raw(json, value, &size);
    char* out = malloc((size_t)size + 1);

    if(out)
        unescape(raw, raw + size, out);

    return out;
}

static bool named(const JDoc* json, s32 value, const char* key)
{
    s32 size = 0;
    const char* raw = jdoc_raw(json, value, &size);

    if((size_t)size == strlen(key) && memcmp(raw, key, (size_t)size) == 0)
        return true;

    // some writers escape what they need not, as the "/" of a key
    if(!memchr(raw, '\\', (size_t)size))
        return false;

    char* text = jdoc_string(json, value);
    const bool same = text && strcmp(text, key) == 0;

    free(text);
    return same;
}

s32 jdoc_member(const JDoc* json, s32 object, const char* key)
{
    if(jdoc_kind(json, object) != JDocObject)
        return -1;

    s32 at = object + 1;

    for(s32 pair = 0; pair < json->tokens[object].size && at + 1 < json->count; pair++)
    {
        if(jdoc_kind(json, at) == JDocString && named(json, at, key))
            return at + 1;

        at = jdoc_skip(json, at + 1);
    }

    return -1;
}

s32 jdoc_size(const JDoc* json, s32 value)
{
    const JDocKind kind = jdoc_kind(json, value);

    return kind == JDocObject || kind == JDocArray ? json->tokens[value].size : 0;
}

s32 jdoc_item(const JDoc* json, s32 array, s32 index)
{
    if(jdoc_kind(json, array) != JDocArray || index < 0 || index >= json->tokens[array].size)
        return -1;

    s32 at = array + 1;

    while(index-- > 0)
        at = jdoc_skip(json, at);

    return at < json->count ? at : -1;
}

s32 jdoc_int(const JDoc* json, s32 value, s32 fallback)
{
    if(jdoc_kind(json, value) != JDocNumber)
        return fallback;

    const double number = strtod(json->text + json->tokens[value].start, NULL);

    return number >= -2147483647.0 && number <= 2147483647.0 ? (s32)number : fallback;
}

bool jdoc_true(const JDoc* json, s32 value)
{
    return jdoc_kind(json, value) == JDocBool && json->text[json->tokens[value].start] == 't';
}

char* jdoc_quote(const char* text)
{
    size_t size = 3;

    for(const char* c = text; *c; c++)
        size += *c == '"' || *c == '\\' || (u8)*c < 0x20 ? 6 : 1;

    char* out = malloc(size);

    if(!out)
        return NULL;

    char* at = out;
    *at++ = '"';

    for(const char* c = text; *c; c++)
    {
        switch(*c)
        {
            case '"':
                *at++ = '\\';
                *at++ = '"';
                break;
            case '\\':
                *at++ = '\\';
                *at++ = '\\';
                break;
            case '\n':
                *at++ = '\\';
                *at++ = 'n';
                break;
            case '\r':
                *at++ = '\\';
                *at++ = 'r';
                break;
            case '\t':
                *at++ = '\\';
                *at++ = 't';
                break;
            default:
                if((u8)*c < 0x20)
                    at += sprintf(at, "\\u%04x", (u8)*c);
                else
                    *at++ = *c;
        }
    }

    *at++ = '"';
    *at = 0;
    return out;
}
