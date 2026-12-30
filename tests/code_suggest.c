/* The suggestion box's model links with nothing else: this file builds
 * suggest.c alone, so the index, the ranking and the API names are driven
 * without the editor, the studio or a screen.
 *
 * Target code-suggest-test in cmake/tests.cmake.
 */
#include "studio/editors/code/suggest.h"
#include "studio/editors/code/suggestjob.h"
#include "script.h"

#include <assert.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static Suggest S;

static bool isAlnum(char c)
{
    return isalnum((u8)c) || c == '_';
}

static const char* LuaKeywords[] = {"function", "local", "end", "if", "then", "return", "for", "do"};
static const char* TsKeywords[] = {"function", "const", "let", "class", "interface", "enum", "return", "if"};

static const tic_script Lua = {
    .name = "lua",
    .singleComment = "--",
    .blockCommentStart = "--[[",
    .blockCommentEnd = "]]",
    .blockStringStart = "[[",
    .blockStringEnd = "]]",
    .stdStringStartEnd = "\"'",
    .keywords = LuaKeywords,
    .keywordsCount = COUNT_OF(LuaKeywords),
    .lang_isalnum = isAlnum,
};

static const tic_script Ts = {
    .name = "ts",
    .singleComment = "//",
    .blockCommentStart = "/*",
    .blockCommentEnd = "*/",
    .stdStringStartEnd = "\"'",
    .keywords = TsKeywords,
    .keywordsCount = COUNT_OF(TsKeywords),
    .lang_isalnum = isAlnum,
};

// The index of one text, with `skip` left out as the caret's word.
static void indexOne(const tic_script* script, const char* text, const char* skip)
{
    SuggestSource source = {.text = text, .size = (s32)strlen(text)};

    if(skip)
    {
        // the last one: the caret's word is the one being typed
        const char* at = NULL;

        for(const char* p = strstr(text, skip); p; p = strstr(p + 1, skip))
            at = p;

        assert(at);
        source.skipStart = (s32)(at - text);
        source.skipEnd = source.skipStart + (s32)strlen(skip);
    }

    suggest_index(&S, script, &source, 1);
}

static const SuggestItem* find(const char* name)
{
    for(s32 i = 0; i < S.size; i++)
        if(strcmp(S.list[i].name, name) == 0)
            return &S.list[i];

    return NULL;
}

static s32 rank(const char* name)
{
    for(s32 i = 0; i < S.size; i++)
        if(strcmp(S.list[i].name, name) == 0)
            return i;

    return -1;
}

static void testNames(void)
{
    indexOne(&Lua,
             "local player_x = 10\n"
             "local function update_enemies(dt)\n  return dt\nend\n"
             "draw_enemy = function(e) end\n"
             "-- ghost_name in a comment\n"
             "local s = \"ghost_string\"\n"
             "function TIC() update_enemies(1) end\n",
             NULL);

    suggest_query(&S, &Lua, "upd", 3, false);
    assert(S.size >= 1);
    assert(strcmp(S.list[0].name, "update_enemies") == 0);
    assert(S.list[0].kind == SuggestFunc);

    suggest_query(&S, &Lua, "pla", 3, false);
    assert(strcmp(S.list[0].name, "player_x") == 0);
    assert(S.list[0].kind == SuggestVar);

    // `name = function` is a function too
    suggest_query(&S, &Lua, "dra", 3, false);
    assert(find("draw_enemy") && find("draw_enemy")->kind == SuggestFunc);

    // what a comment or a string holds is not a name of the cart
    suggest_query(&S, &Lua, "gho", 3, false);
    assert(S.size == 0);

    puts("names ok");
}

static void testSkip(void)
{
    // the word under the caret does not offer itself
    indexOne(&Lua, "local speed = 1\nlocal spe", "spe");
    suggest_query(&S, &Lua, "spe", 3, false);
    assert(find("speed"));
    assert(!find("spe"));

    // and a word the caret ends up alone in is not offered at all
    indexOne(&Lua, "local onlyone", "onlyone");
    suggest_query(&S, &Lua, "onl", 3, false);
    assert(S.size == 0);

    puts("skip ok");
}

static void testApi(void)
{
    indexOne(&Lua, "", NULL);

    suggest_query(&S, &Lua, "sp", 2, false);
    const SuggestItem* spr = find("spr");
    assert(spr);
    assert(spr->kind == SuggestApi);
    assert(spr->detail && strncmp(spr->detail, "spr(", 4) == 0);

    // the callbacks too
    suggest_query(&S, &Lua, "BO", 2, false);
    assert(find("BOOT") && find("BOOT")->kind == SuggestApi);

    // keywords
    suggest_query(&S, &Lua, "fun", 3, false);
    assert(find("function") && find("function")->kind == SuggestKeyword);

    // a name that is the API's own is not offered twice, nor as the cart's
    indexOne(&Lua, "local function spr_helper() end\nspr(1, 2, 3)\n", NULL);
    suggest_query(&S, &Lua, "sp", 2, false);
    s32 sprs = 0;

    for(s32 i = 0; i < S.size; i++)
        sprs += strcmp(S.list[i].name, "spr") == 0;

    assert(sprs == 1);
    assert(rank("spr_helper") >= 0);

    // the cart's own names come before the API's on a tie of the prefix
    assert(rank("spr_helper") < rank("sprites") || rank("sprites") < 0);

    puts("api ok");
}

static void testMembers(void)
{
    indexOne(&Lua,
             "local Enemy = {}\nfunction Enemy:hit(power) end\nfunction Enemy.new(x) end\n"
             "local e = Enemy.new(1)\ne.health = 3\nprint(e.health)\nlocal unrelated = 1\n",
             NULL);

    // after a dot, the names seen after one, and nothing else
    suggest_query(&S, &Lua, "", 0, true);
    assert(find("hit") && find("hit")->kind == SuggestFunc);
    assert(find("new") && find("new")->kind == SuggestFunc);
    assert(find("health") && find("health")->kind == SuggestVar);
    assert(!find("unrelated"));
    assert(!find("spr"));
    assert(!find("function"));

    suggest_query(&S, &Lua, "he", 2, true);
    assert(find("health"));
    assert(!find("hit")); // a prefix of two letters only

    puts("members ok");
}

static void testFiles(void)
{
    const char* main = "local e = enemy_make()\n";
    const char* other = "function enemy_make() end\nlocal enemy_count = 0\n";
    SuggestSource sources[] = {
        {.text = main, .size = (s32)strlen(main)},
        {.name = "enemy.lua", .text = other, .size = (s32)strlen(other)},
    };

    suggest_index(&S, &Lua, sources, 2);
    suggest_query(&S, &Lua, "enemy_", 6, false);

    const SuggestItem* count = find("enemy_count");
    assert(count && strcmp(count->file, "enemy.lua") == 0);
    assert(find("enemy_make") && find("enemy_make")->kind == SuggestFunc);

    // a name of this file has no other file
    indexOne(&Lua, "local mine_here = 1\n", NULL);
    suggest_query(&S, &Lua, "mine", 4, false);
    assert(find("mine_here") && find("mine_here")->file[0] == '\0');

    puts("files ok");
}

static void testTypes(void)
{
    indexOne(&Lua, "---@class Enemy\n---@alias Mode number\nlocal e = {}\n", NULL);
    suggest_query(&S, &Lua, "En", 2, false);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Lua, "Mod", 3, false);
    assert(find("Mode") && find("Mode")->kind == SuggestType);

    indexOne(&Ts,
             "interface Point { x: number }\nenum Dir { Up }\nclass Enemy {}\ntype Pair = [Point, Point];\n"
             "function update(p: Point): void {}\nconst helper = (a: number) => a;\nlet value = 1;\n",
             NULL);
    suggest_query(&S, &Ts, "Poi", 3, false);
    assert(find("Point") && find("Point")->kind == SuggestType);
    suggest_query(&S, &Ts, "Pai", 3, false);
    assert(find("Pair") && find("Pair")->kind == SuggestType);
    suggest_query(&S, &Ts, "Ene", 3, false);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Ts, "upd", 3, false);
    assert(find("update") && find("update")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "hel", 3, false);
    assert(find("helper") && find("helper")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "val", 3, false);
    assert(find("value") && find("value")->kind == SuggestVar);

    puts("types ok");
}

static void testRanking(void)
{
    indexOne(&Lua, "local move_player = 1\nlocal remove_item = 2\nlocal movement = 3\nlocal Move = 4\n", NULL);

    // a prefix beats a name that holds the letters, and a prefix of the same case beats another case
    suggest_query(&S, &Lua, "mov", 3, false);
    assert(rank("move_player") >= 0 && rank("movement") >= 0 && rank("remove_item") >= 0 && rank("Move") >= 0);
    assert(rank("move_player") < rank("remove_item"));
    assert(rank("movement") < rank("remove_item"));
    assert(rank("Move") < rank("remove_item"));
    assert(rank("move_player") < rank("Move"));

    // two letters: prefixes only
    suggest_query(&S, &Lua, "ov", 2, false);
    assert(!find("remove_item"));

    // the word as it is typed, whole, is not offered back
    suggest_query(&S, &Lua, "movement", 8, false);
    assert(!find("movement"));

    // the list is bounded
    char big[SUGGEST_ENTRIES * 24];
    big[0] = '\0';

    for(s32 i = 0; i < 200; i++)
        sprintf(big + strlen(big), "local item_%03d = %d\n", i, i);

    indexOne(&Lua, big, NULL);
    suggest_query(&S, &Lua, "ite", 3, false);
    assert(S.size == SUGGEST_LIST);

    puts("ranking ok");
}

static void testIndexReuse(void)
{
    indexOne(&Lua, "local alpha_name = 1\n", NULL);
    const u64 key = S.key;
    SuggestEntry* entries = S.entries;

    // the same text is not read again; another one is
    indexOne(&Lua, "local alpha_name = 1\n", NULL);
    assert(S.key == key && S.entries == entries);

    indexOne(&Lua, "local beta_name = 1\n", NULL);
    assert(S.key != key);
    suggest_query(&S, &Lua, "alp", 3, false);
    assert(S.size == 0);

    // the language is part of the key
    indexOne(&Ts, "local beta_name = 1\n", NULL);
    assert(S.key != key);

    puts("reuse ok");
}

static void testLimits(void)
{
    // more names than the index holds, and names too long for it
    static char many[SUGGEST_ENTRIES * 32 + 4096];
    many[0] = '\0';

    for(s32 i = 0; i < SUGGEST_ENTRIES + 500; i++)
        sprintf(many + strlen(many), "name_%05d = 1\n", i);

    strcat(many, "this_name_is_far_too_long_for_the_box_to_offer_it_at_all_ok = 1\n");

    indexOne(&Lua, many, NULL);
    assert(S.count <= SUGGEST_ENTRIES);
    suggest_query(&S, &Lua, "this_name", 9, false);
    assert(S.size == 0);

    // a text that ends in the middle of a string, a comment or a word
    indexOne(&Lua, "local s = \"never closed", NULL);
    indexOne(&Lua, "--[[ never closed", NULL);
    indexOne(&Lua, "local tail_wor", NULL);
    suggest_query(&S, &Lua, "tail", 4, false);
    assert(find("tail_wor"));

    puts("limits ok");
}

static void testSpeed(void)
{
    // a full 64 KB cart: the index is rebuilt on every keystroke, so it has to be cheap
    static char text[64 * 1024];
    size_t used = 0;

    for(s32 i = 0; used < sizeof text - 200; i++)
        used += (size_t)sprintf(text + used, "local function fn_%d(a, b)\n  local v_%d = a + b -- note\n  return v_%d\nend\n", i, i, i);

    SuggestSource source = {.text = text, .size = (s32)used};

    // The fastest of a few turns: a shared machine that stops for others now
    // and then makes a turn slower, and never one faster than the code is.
    enum
    {
        Turns = 20,
        Rounds = 10
    };

    double ms = 0;

    for(s32 turn = 0; turn < Turns; turn++)
    {
        const clock_t start = clock();

        for(s32 i = 0; i < Rounds; i++)
        {
            text[10] = (char)('a' + (turn * Rounds + i) % 20); // another text each round, so each one reads it
            suggest_index(&S, &Lua, &source, 1);
            suggest_query(&S, &Lua, "fn_", 3, false);
        }

        const double took = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC / Rounds;

        ms = turn ? MIN(ms, took) : took;
    }

    printf("index of %zu bytes and a query: %.3f ms\n", used, ms);

    // far under a frame (16 ms) even on a slow machine
    assert(ms < 8.0);

    puts("speed ok");
}

// The text from where `word` is made, asked from the `|` in the first file.
static const char* made(const tic_script* script, const char* open, const char* other, const char* word, bool member)
{
    static char text[1024];

    const char* bar = strchr(open, '|');
    const s32 caret = (s32)(bar - open);

    snprintf(text, sizeof text, "%.*s%s", caret, open, bar + 1);

    const SuggestSource sources[] =
        {
            {.text = text, .size = (s32)strlen(text)},
            {.name = "other", .script = script, .text = other, .size = other ? (s32)strlen(other) : 0},
        };

    s32 source, offset;

    if(!suggest_define(script, sources, other ? 2 : 1, word, (s32)strlen(word), member, caret, &source, &offset))
        return NULL;

    return (source ? other : text) + offset;
}

static bool madeAt(const char* at, const char* text)
{
    return at && strncmp(at, text, strlen(text)) == 0;
}

static void testDefine(void)
{
    // a function, before or after the call, in every form
    assert(madeAt(made(&Lua, "jump()|\nfunction jump() end\n", NULL, "jump", false), "jump() end"));
    assert(madeAt(made(&Lua, "local function jump() end\njump()|", NULL, "jump", false), "jump() end"));
    assert(madeAt(made(&Lua, "jump = function() end\njump()|", NULL, "jump", false), "jump = function"));
    assert(madeAt(made(&Lua, "function p:jump() end\np:jump()|", NULL, "jump", true), "jump() end"));

    // a variable: the first place that gives it a value
    assert(madeAt(made(&Lua, "print(x)\nx=1\nx=2|", NULL, "x", false), "x=1"));
    assert(!made(&Lua, "print(x) if x==1 then end|", NULL, "x", false));

    // of the locals, the nearest above, and a parameter is one
    assert(madeAt(made(&Lua, "local x=1\nlocal x=2\nx|\nlocal x=3", NULL, "x", false), "x=2"));
    assert(madeAt(made(&Lua, "x=0\nfunction f(a, x) x| end", NULL, "x", false), "x) x"));
    assert(madeAt(made(&Lua, "for i, item in pairs(t) do item| end", NULL, "item", false), "item in"));
    assert(madeAt(made(&Lua, "local a, b = 1, 2\nb|", NULL, "b", false), "b = 1"));
    assert(madeAt(made(&Lua, "f(x)\nx=1|", NULL, "x", false), "x=1"));

    // a member is not the variable of the same name
    assert(madeAt(made(&Lua, "p.x=1\nx=2\np.x|", NULL, "x", true), "x=1"));
    assert(madeAt(made(&Lua, "p.x=1\nx=2\nx|", NULL, "x", false), "x=2"));

    // comments and strings make nothing
    assert(madeAt(made(&Lua, "-- x=0\ns='x=1'\nx=2|", NULL, "x", false), "x=2"));

    // another file: its functions and globals, not its locals, and a function
    // there wins over a value here
    assert(madeAt(made(&Lua, "jump()|", "local y\nfunction jump() end", "jump", false), "jump() end"));
    assert(madeAt(made(&Lua, "print(score)|", "score = 10", "score", false), "score = 10"));
    assert(!made(&Lua, "print(score)|", "local score = 10", "score", false));
    assert(madeAt(made(&Lua, "function go() end go()|", "function go(n) end", "go", false), "go() end"));

    // classes, methods, arrows and C
    assert(madeAt(made(&Ts, "new Foe()|\nclass Foe {}", NULL, "Foe", false), "Foe {}"));
    assert(madeAt(made(&Ts, "class A { hit(n) { } }\na.hit(1)|", NULL, "hit", true), "hit(n)"));
    assert(madeAt(made(&Ts, "const hit = (n) => n\nhit(1)|", NULL, "hit", false), "hit = "));
    assert(madeAt(made(&Ts, "hit(1)|\nvoid hit(int n)\n{\n}", NULL, "hit", false), "hit(int n)"));
    assert(madeAt(made(&Ts, "#define SPEED 2\nSPEED|", NULL, "SPEED", false), "SPEED 2"));

    assert(suggest_api(&Lua, "spr", 3) && strncmp(suggest_api(&Lua, "spr", 3), "spr(", 4) == 0);
    assert(!suggest_api(&Lua, "sprx", 4));

    puts("define ok");
}

// The index made on a thread: of a copy of the text, the last one asked for,
// and of the language it is asked for.
static bool takeJob(SuggestJob* job, const tic_script* script)
{
    const time_t start = time(NULL);

    while(!suggest_job_ready(job))
        if(time(NULL) - start > 30)
            return false;

    return suggest_job_take(job, script, &S);
}

static void testJob(void)
{
    SuggestJob* job = suggest_job_new();

#if !defined(TIC_SUGGEST_JOB)
    assert(!job);
#else
    assert(job && !suggest_job_busy(job) && !suggest_job_take(job, &Lua, &S));

    // the text and the names change under it, and the sources go
    char text[64 * 1024] = "local first = 1\nlocal second = 2\nfi";
    char name[] = "other.lua";
    char other[] = "function third() end";
    {
        SuggestSource sources[] = {
            {.text = text, .size = (s32)strlen(text), .skipStart = (s32)strlen(text) - 2, .skipEnd = (s32)strlen(text)},
            {.name = name, .text = other, .size = (s32)strlen(other)},
        };

        assert(suggest_job_start(job, &Lua, sources, 2));
        memset(text, 'x', strlen(text));
        memset(other, 'x', strlen(other));
        memset(name, 'x', strlen(name));
    }

    assert(takeJob(job, &Lua) && !suggest_job_busy(job));
    assert(S.size == 0);
    suggest_query(&S, &Lua, "fi", 2, false);
    assert(find("first") && !find("fi"));
    suggest_query(&S, &Lua, "th", 2, false);
    assert(find("third") && strcmp(find("third")->file, "other.lua") == 0);

    // many in a row: the last one is what stays
    for(s32 i = 0; i < 200; i++)
    {
        const s32 size = sprintf(text, "local last_%d = 1", i);
        SuggestSource source = {.text = text, .size = size};
        assert(suggest_job_start(job, &Lua, &source, 1));
    }

    const time_t start = time(NULL);

    do
    {
        assert(time(NULL) - start < 30);
        suggest_job_take(job, &Lua, &S);
        suggest_query(&S, &Lua, "last_", 5, false);
    } while(!find("last_199"));

    assert(S.size == 1 && !suggest_job_busy(job));

    // another language's is not taken
    SuggestSource source = {.text = "let a = 1", .size = 9};
    assert(suggest_job_start(job, &Ts, &source, 1));
    assert(!takeJob(job, &Lua) && !suggest_job_busy(job));

    // and it ends with a text on its way
    memset(text, 'a', sizeof text);
    source = (SuggestSource){.text = text, .size = sizeof text};
    assert(suggest_job_start(job, &Lua, &source, 1));
#endif

    suggest_job_free(job);
    puts("job ok");
}

int main(void)
{
    suggest_init(&S);

    testNames();
    testSkip();
    testApi();
    testMembers();
    testFiles();
    testTypes();
    testRanking();
    testIndexReuse();
    testLimits();
    testDefine();
    testSpeed();
    testJob();

    suggest_free(&S);

    return 0;
}
