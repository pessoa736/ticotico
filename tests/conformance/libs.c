#include "core/core.h"
#include "defines.h"
#include "script.h"
#include "studio/editors/code/langlibs.h"
#include "traps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Asks each language whether it has every name the code editor offers of its
// library: a small cart looks for them all and traces the ones it lacks.

// How a language asks for a name and says it is not there. In the questions `$o`
// is the object and `$n` the name.
typedef struct
{
    const char* script;
    const char* start;
    const char* function; // is `$n` of the object a function?
    const char* value;    // has it a `$n`?
    const char* alone;    // is `$n` there without an object?

} Asker;

#define ASK_LUA                                                     \
    "function TIC() end\n",                                         \
        "if type(($o).$n) ~= 'function' then trace('$o.$n') end\n", \
        "if ($o).$n == nil then trace('$o.$n') end\n",              \
        "if $n == nil then trace('$n') end\n"

#define ASK_JS                                                  \
    "function TIC() {}\n",                                      \
        "if(typeof ($o).$n != 'function') trace(\"$o.$n\");\n", \
        "if(($o).$n === undefined) trace(\"$o.$n\");\n",        \
        "if(!('$n' in globalThis)) trace('$n');\n"

static const Asker Askers[] = {
    {"lua", ASK_LUA},
    {"lua55", ASK_LUA},
    {"js", ASK_JS},
    {"python",
     "import math\nimport random\ndef TIC():\n  pass\n",
     "if not hasattr($o, '$n'): trace(\"$o.$n\")\n",
     "if not hasattr($o, '$n'): trace(\"$o.$n\")\n",
     "try:\n  $n\nexcept NameError:\n  trace('$n')\n"},
    {"ruby",
     "def TIC; end\ndef has(o, n) = o.respond_to?(n, true) || (n.to_s[0].between?('A', 'Z') && o.const_defined?(n))\n",
     "trace \"$o.$n\" unless has($o, :$n)\n",
     "trace \"$o.$n\" unless has($o, :$n)\n",
     "trace '$n' unless has(Object, :$n)\n"},
};

// One of each object the library's names are of, when its path does not make one.
static const char* sampleOf(const char* owner)
{
    static const char* const Samples[][2] = {
        {"vec()", "vec(1,2,3,4)"},
        {"Vec()", "new Vec(1,2,3,4)"},
        {"Array()", "[]"},
        {"String()", "''"},
        {"Number()", "(1)"},
        {"Map()", "new Map()"},
        {"Set()", "new Set()"},
        {"Promise()", "Promise.resolve(1)"},
        {"Date()", "new Date()"},
        {"str()", "''"},
        {"list()", "[]"},
        {"dict()", "{}"},
        {"Array.new()", "[]"},
        {"String.new()", "''"},
        {"Hash.new()", "{}"},
        {"io.open()", NULL}, // the cart here has no files
    };

    for(s32 i = 0; i < COUNT_OF(Samples); i++)
        if(strcmp(Samples[i][0], owner) == 0)
            return Samples[i][1];

    return owner;
}

typedef struct
{
    const char* script;
    s32 missing;

} Run;

static void onTrace(void* data, const char* text, u8 color)
{
    Run* run = data;
    (void)color;

    printf("%s has no %s, which the editor offers\n", run->script, text);
    run->missing++;
}

static void onError(void* data, const char* info)
{
    Run* run = data;

    printf("the library of %s was not read: %s\n", run->script, info);
    run->missing++;
}

static void onExit(void* data)
{
    (void)data;
}

static u64 onCounter(void* data)
{
    (void)data;
    return 0;
}

static u64 onFreq(void* data)
{
    (void)data;
    return 1;
}

// Adds the question to the cart, with its `$o` and `$n` filled in.
static char* ask(char* at, const char* end, const char* question, const char* object, const char* name, s32 size)
{
    for(; *question && at < end; question++)
    {
        if(question[0] == '$' && (question[1] == 'o' || question[1] == 'n'))
        {
            const bool isObject = *++question == 'o';
            const s32 length = isObject ? (s32)strlen(object) : size;

            if(length < end - at)
            {
                memcpy(at, isObject ? object : name, (size_t)length);
                at += length;
            }
        }
        else
            *at++ = *question;
    }

    *at = '\0';

    return at;
}

static s32 askScript(const tic_script* script, const Asker* asker)
{
    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    Run run = {.script = script->name};
    char* at = tic->cart.code.data;
    const char* end = at + sizeof tic->cart.code.data - 1;
    s32 names = 0;

    at = ask(at, end, asker->start, "", "", 0);

    for(const LangLib* lib = lang_libs(script); lib->names || lib->same; lib++)
    {
        const char* object = lib->owner ? sampleOf(lib->owner) : "";

        for(const char* const* name = lib->names; object && name && *name; name++, names++)
        {
            const s32 size = lang_lib_size(*name);

            at = ask(at, end, !lib->owner ? asker->alone : (*name)[size] ? asker->function
                                                                         : asker->value,
                     object, *name, size);
        }
    }

    tic->cart.lang = script->id;

    tic_tick_data data = {.error = onError, .trace = onTrace, .exit = onExit, .counter = onCounter, .freq = onFreq, .data = &run};

    tic_core_tick_start(tic);
    tic_core_tick(tic, &data);
    tic_core_tick_end(tic);
    tic_core_close(tic);

    printf("%s: %i of the %i library names the editor offers are there\n", script->name, names - run.missing, names);

    return run.missing;
}

s32 libs_check(void)
{
    s32 missing = 0;

    printf("\n");

    for(s32 i = 0; i < COUNT_OF(Askers); i++)
        FOREACH_LANG(script)
        {
            if(strcmp(script->name, Askers[i].script) == 0)
                missing += askScript(script, &Askers[i]);
        }

    return missing;
}
