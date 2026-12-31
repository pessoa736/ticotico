/* The suggestion box's model links with nothing else: this file builds
 * suggest.c alone, so the index, the ranking and the API names are driven
 * without the editor, the studio or a screen.
 *
 * Target code-suggest-test in cmake/tests.cmake.
 */
#include "studio/editors/code/langlibs.h"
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

    suggest_query(&S, &Lua, "upd", 3);
    assert(S.size >= 1);
    assert(strcmp(S.list[0].name, "update_enemies") == 0);
    assert(S.list[0].kind == SuggestFunc);

    suggest_query(&S, &Lua, "pla", 3);
    assert(strcmp(S.list[0].name, "player_x") == 0);
    assert(S.list[0].kind == SuggestVar);

    // `name = function` is a function too
    suggest_query(&S, &Lua, "dra", 3);
    assert(find("draw_enemy") && find("draw_enemy")->kind == SuggestFunc);

    // what a comment or a string holds is not a name of the cart
    suggest_query(&S, &Lua, "gho", 3);
    assert(S.size == 0);

    puts("names ok");
}

static void testSkip(void)
{
    // the word under the caret does not offer itself
    indexOne(&Lua, "local speed = 1\nlocal spe", "spe");
    suggest_query(&S, &Lua, "spe", 3);
    assert(find("speed"));
    assert(!find("spe"));

    // and a word the caret ends up alone in is not offered at all
    indexOne(&Lua, "local onlyone", "onlyone");
    suggest_query(&S, &Lua, "onl", 3);
    assert(S.size == 0);

    puts("skip ok");
}

static void testApi(void)
{
    indexOne(&Lua, "", NULL);

    suggest_query(&S, &Lua, "sp", 2);
    const SuggestItem* spr = find("spr");
    assert(spr);
    assert(spr->kind == SuggestApi);
    assert(spr->detail && strncmp(spr->detail, "spr(", 4) == 0);

    // the callbacks too
    suggest_query(&S, &Lua, "BO", 2);
    assert(find("BOOT") && find("BOOT")->kind == SuggestApi);

    // keywords
    suggest_query(&S, &Lua, "fun", 3);
    assert(find("function") && find("function")->kind == SuggestKeyword);

    // a name that is the API's own is not offered twice, nor as the cart's
    indexOne(&Lua, "local function spr_helper() end\nspr(1, 2, 3)\n", NULL);
    suggest_query(&S, &Lua, "sp", 2);
    s32 sprs = 0;

    for(s32 i = 0; i < S.size; i++)
        sprs += strcmp(S.list[i].name, "spr") == 0;

    assert(sprs == 1);
    assert(rank("spr_helper") >= 0);

    // the cart's own names come before the API's on a tie of the prefix
    assert(rank("spr_helper") < rank("sprites") || rank("sprites") < 0);

    puts("api ok");
}

// The fields offered at the last `|` of a text, with what is typed before it left
// out of the index, as the editor does.
static void membersIn(const tic_script* script, const char* open, const char* name, const char* other, bool all)
{
    static char text[4096];
    const char* bar = strrchr(open, '|');

    assert(bar);

    const s32 caret = (s32)(bar - open);
    s32 start = caret;

    while(start > 0 && isAlnum(open[start - 1]))
        start--;

    snprintf(text, sizeof text, "%.*s%s", caret, open, bar + 1);

    const SuggestSource sources[] = {
        {.text = text, .size = (s32)strlen(text), .skipStart = start, .skipEnd = caret},
        {.name = name, .text = other, .size = other ? (s32)strlen(other) : 0},
    };

    suggest_index(&S, script, sources, other ? 2 : 1);
    suggest_members(&S, text, start, caret - start, all);
}

// Whether they are these, in any order: the cart's own, without the library's.
static bool fieldsAre(const tic_script* script, const char* open, const char* names)
{
    char left[256];
    s32 own = 0;

    membersIn(script, open, NULL, NULL, false);
    snprintf(left, sizeof left, "%s", names);

    for(const char* name = strtok(left, " "); name; name = strtok(NULL, " "), own++)
        if(!find(name))
        {
            printf("no %s in: %s\n", name, open);
            return false;
        }

    s32 count = 0;

    for(s32 i = 0; i < S.size; i++)
        count += !S.list[i].detail;

    if(count != own)
    {
        for(s32 i = 0; i < S.size; i++)
            printf("%s ", S.list[i].name);

        printf("<- %s\n", open);
    }

    return count == own;
}

static void testMembers(void)
{
#define ENEMY                                                                                                \
    "local Enemy = {}\nEnemy.__index = Enemy\n"                                                              \
    "function Enemy.new(x)\n  local self = setmetatable({}, Enemy)\n  self.health = 3\n  return self\nend\n" \
    "function Enemy:hit(power)\n  self.health = self.health - power\nend\n"
#define BULLET "local Bullet = {speed = 4}\nfunction Bullet:fly() end\n"

    // an object has its own fields, and not those of another
    assert(fieldsAre(&Lua, ENEMY BULLET "Bullet.|", "speed fly"));
    assert(fieldsAre(&Lua, ENEMY BULLET "local e = Enemy.new(1)\ne.|", "health hit new __index"));
    assert(find("hit")->kind == SuggestFunc && find("health")->kind == SuggestVar);
    assert(strncmp(S.list[S.size - 1].name, "__", 2) == 0);

    // after a colon, the functions
    assert(fieldsAre(&Lua, ENEMY BULLET "local e = Enemy.new(1)\ne:|", "hit new"));

    // self is the object of the method around it
    assert(fieldsAre(&Lua, ENEMY BULLET "function Bullet:stop()\n  self.|\nend\n", "speed fly stop"));
    assert(fieldsAre(&Lua, ENEMY "function Enemy:die()\n  self.|\nend\n" BULLET, "health hit new die __index"));

    // what is typed filters them
    membersIn(&Lua, ENEMY "Enemy.he|", NULL, NULL, false);
    assert(S.size == 1 && find("health"));

    // nothing is known of this one: no box, and every field by hand
    assert(fieldsAre(&Lua, ENEMY "function f(a) a.| end", ""));
    membersIn(&Lua, ENEMY "function f(a) a.| end", NULL, NULL, true);
    assert(find("health") && find("hit"));

    // names in tables, one inside the other
    assert(fieldsAre(&Lua, "local p = {pos = {x = 1, y = 2}, hp = 3, draw = function(self) end}\np.|", "pos hp draw"));
    assert(find("draw")->kind == SuggestFunc);
    assert(fieldsAre(&Lua, "local p = {pos = {x = 1, y = 2}, hp = 3}\np.pos.|", "x y"));
    assert(fieldsAre(&Lua, "local p = {pos = {x = 1}, draw = function(self) self.| end}", "pos draw"));
    assert(fieldsAre(&Lua, "local p = {}\np.pos = {x = 1}\nlocal q = p.pos\nq.|", "x"));
    assert(fieldsAre(&Lua, "local p = {[\"a\"] = 1, [1] = {b = 2}, c = 3}\np.|", "c"));

    // the items of a list
    assert(fieldsAre(&Lua, "local all = {{x = 1}, {y = 2}}\nfor i, e in ipairs(all) do e.| end", "x y"));
    assert(fieldsAre(&Lua, ENEMY "local all = {}\ntable.insert(all, Enemy.new(1))\nall[1].|", "health hit new __index"));
    assert(fieldsAre(&Lua, ENEMY "local all = {}\nall[#all + 1] = Enemy.new(1)\nfor _, e in pairs(all) do\n  e:|\nend", "hit new"));
    assert(fieldsAre(&Lua, "local all = {}\ntable.insert(all, {x = 1})\nlocal last = table.remove(all)\nlast.|", "x"));
    assert(fieldsAre(&Lua, "for i, e in ipairs({{x = 1}}) do e.| end", "x"));
    assert(fieldsAre(&Lua, "local all = {{x = 1}}\ntable.sort(all, function(a, b) return b.| end)", "x"));

    // what a function gives, and what it is given
    assert(fieldsAre(&Lua, "local function make() return {x = 1} end\nlocal a = make()\na.|", "x"));
    assert(fieldsAre(&Lua, "local function make() local t = {} t.x = 1 return t end\nmake().|", "x"));
    assert(fieldsAre(&Lua, "local p = {hp = 1}\nlocal function show(who) who.| end\nshow(p)", "hp"));

    // a name in another function is another one
    assert(fieldsAre(&Lua, "function a() local t = {x = 1} end\nfunction b() local t = {y = 2} t.| end", "y"));
    assert(fieldsAre(&Lua, "local t = {x = 1}\nfunction b() local t = {y = 2} end\nt.|", "x"));
    assert(fieldsAre(&Lua, "local t = {x = 1}\ndo local t = {y = 2} end\nif t.| then end", "x"));

    // one or the other
    assert(fieldsAre(&Lua, "local a = {x = 1}\nlocal b = a or {y = 2}\nb.|", "x y"));
    assert(fieldsAre(&Lua, "local a = {x = 1}\nlocal n = a.x + 1\nn.|", ""));

    // a class made from another
    assert(fieldsAre(&Lua, "local Base = {hp = 1}\nlocal Boss = setmetatable({rage = 1}, {__index = Base})\nBoss.|", "hp rage"));

    // the function being typed has no end, and the ones below are still there
    assert(fieldsAre(&Lua, BULLET "function Bullet:stop()\n  self.|\n\nfunction TIC()\n  local t = {z = 1}\nend\n", "speed fly stop"));
    assert(fieldsAre(&Lua, "function f(\nlocal p = {x = 1}\np.|\nfoo()", "x"));

    // the types an annotation gives
    assert(fieldsAre(&Lua, "---@class Pos\n---@field x number\n---@field y number\n\n---@param p Pos\nfunction f(p) p.| end", "x y"));
    assert(fieldsAre(&Lua, "---@class Pos\n---@field x number\n---@type Pos[]\nlocal all = {}\nall[1].|", "x"));

    puts("members ok");
}

static void testMembersFiles(void)
{
    const char* enemy = "local Enemy = {}\nfunction Enemy.new() local e = {hp = 1} return e end\nlocal secret = {no = 1}\nreturn Enemy\n";

    membersIn(&Lua, "local E = require \"enemy\"\nE.|", "enemy.lua", enemy, false);
    assert(S.size == 1 && find("new") && strcmp(find("new")->file, "enemy.lua") == 0);

    membersIn(&Lua, "local E = require(\"enemy\")\nlocal e = E.new()\ne.h|", "enemy.lua", enemy, false);
    assert(find("hp"));

    // the other file's locals are its own
    membersIn(&Lua, "secret.|", "enemy.lua", enemy, false);
    assert(S.size == 0);

    membersIn(&Ts, "import * as E from \"./enemy\";\nE.|", "enemy.ts", "export function make() {}\nexport class Boss {}\nfunction hidden() {}\n", false);
    assert(find("make") && find("Boss") && !find("hidden"));

    membersIn(&Ts, "import { Boss } from \"./enemy\";\nconst b = new Boss();\nb.|", "enemy.ts", "export class Boss { hp = 1; hit() {} }\n", false);
    assert(S.size == 2 && find("hp") && find("hit"));

    puts("members in files ok");
}

static void testMembersJs(void)
{
#define PLAYER                                                                             \
    "class Actor { hp = 3; move(dx: number) { this.x += dx; } }\n"                         \
    "class Player extends Actor {\n  private name: string;\n  items: Item[] = [];\n"       \
    "  constructor(public x: number) { super(); this.jumps = 0; }\n  jump(): void {}\n}\n" \
    "interface Item { cost: number; use(): void; at?: { col: number } }\n"

    assert(fieldsAre(&Ts, PLAYER "const p = new Player(1);\np.|", "hp move name items x jumps jump"));
    assert(fieldsAre(&Ts, PLAYER "class Rock { size = 1; roll() { this.| } }", "size roll"));
    assert(fieldsAre(&Ts, PLAYER "function f(i: Item, n: number) { i.| }", "cost use at"));
    assert(fieldsAre(&Ts, PLAYER "function f(i: Item) { i.at.| }", "col"));
    assert(fieldsAre(&Ts, PLAYER "const p = new Player(1);\nfor (const i of p.items) { i.| }", "cost use at"));
    assert(fieldsAre(&Ts, PLAYER "const p = new Player(1);\np.items.forEach(i => i.|);", "cost use at"));
    assert(fieldsAre(&Ts, PLAYER "const all: Array<Item> = [];\nall.filter(i => i.cost > 1).pop().|", "cost use at"));

    assert(fieldsAre(&Ts, "const all = [{ x: 1 }];\nall.sort((a, b) => a.x - b.|);", "x"));

    // of a list, the list's
    membersIn(&Ts, PLAYER "const p = new Player(1);\np.items.for|", NULL, NULL, false);
    assert(find("forEach") && strcmp(find("forEach")->detail, "forEach(f)") == 0);

    assert(fieldsAre(&Ts, "const game = { t: 0, map: { w: 30 }, run() { this.| } };", "t map run"));
    assert(fieldsAre(&Ts, "const game = { t: 0, map: { w: 30 }, run() {} };\ngame.map.|", "w"));
    assert(fieldsAre(&Ts, "const { map } = { a: 1 };\nlet a = { x: 1 };\nlet b = a ? a : { y: 2 };\nb.|", "x y"));
    assert(fieldsAre(&Ts, "function Ball(x) { this.x = x; }\nBall.prototype.roll = function() { this.| };", "x roll"));
    assert(fieldsAre(&Ts, "const make = () => ({ x: 1 });\nconst m = make();\nm?.|", "x"));
    assert(fieldsAre(&Ts, "type P = { x: number, y: number };\nlet p: P;\np.|", "x y"));
    assert(fieldsAre(&Ts, "enum Dir { Up, Down = 4 }\nDir.|", "Up Down"));

    puts("members of js ok");
}

static void testMembersOthers(void)
{
    tic_script script = Ts;

    script.name = "python";
    script.singleComment = "#";
    script.blockCommentStart = script.blockCommentEnd = NULL;
    script.keywordsCount = 0;
    assert(fieldsAre(&script, "class Enemy:\n  kind = 1\n  def __init__(self, x):\n    self.hp = x\n  def hit(self):\n    pass\n\ndef TIC():\n  e = Enemy(1)\n  e.|\n", "kind hp hit __init__"));
    assert(fieldsAre(&script, "class Enemy:\n  def __init__(self):\n    self.hp = 1\n  def hit(self):\n    self.|\n\nother = 1\n", "hp hit __init__"));
    assert(fieldsAre(&script, "class Enemy:\n  def hit(self):\n    pass\nall = []\nall.append(Enemy())\nfor e in all:\n  e.|", "hit"));

    script.name = "ruby";
    assert(fieldsAre(&script, "class Enemy\n  attr_accessor :hp, :x\n  def hit\n    1\n  end\nend\ne = Enemy.new\ne.|", "hp x hit new"));
    assert(fieldsAre(&script, "class Enemy\n  attr_reader :hp\nend\nall = []\nall.push(Enemy.new)\nall.each do |e|\n  e.|\nend", "hp new"));

    script = Ts;
    script.keywordsCount = 0;
    script.name = "c";
    assert(fieldsAre(&script, "typedef struct { float x, y; int hp; } Enemy;\nEnemy all[8];\nvoid TIC() {\n  Enemy* e = &all[0];\n  e->|\n}", "x y hp"));
    assert(fieldsAre(&script, "struct Pos { int x; };\ntypedef struct Enemy { struct Pos pos; } Enemy;\nstatic void draw(const Enemy* e) { e->pos.| }", "x"));
    assert(fieldsAre(&script, "typedef struct { int hp; } Enemy;\nEnemy all[8];\nvoid TIC() { all[1].| }", "hp"));

    script.name = "rust";
    assert(fieldsAre(&script, "struct Enemy { hp: i32, pos: Pos }\nstruct Pos { x: f32 }\nimpl Enemy {\n  fn new() -> Self { Enemy { hp: 1 } }\n  fn hit(&mut self) { self.| }\n}", "hp pos new hit"));
    assert(fieldsAre(&script, "struct Enemy { hp: i32 }\nimpl Enemy { fn new() -> Enemy { } }\nfn f() { let mut e = Enemy::new(); e.| }", "hp new"));
    assert(fieldsAre(&script, "struct Enemy { hp: i32 }\nfn f(all: &mut Vec<Enemy>) { for e in all.iter_mut() { e.| } }", "hp"));

    // a closure's parameter
    assert(fieldsAre(&script, "struct Enemy { hp: i32 }\nfn f(all: &Vec<Enemy>) { all.iter().any(|e| e.|); }", "hp"));

    puts("members of the others ok");
}

// The language's own library.
static void testLibraries(void)
{
    membersIn(&Lua, "math.|", NULL, NULL, false);
    assert(S.size == SUGGEST_LIST && find("abs"));
    membersIn(&Lua, "math.flo|", NULL, NULL, false);
    assert(S.size == 1 && find("floor")->kind == SuggestFunc && strcmp(find("floor")->detail, "floor(x)") == 0);
    membersIn(&Lua, "math.p|", NULL, NULL, false);
    assert(find("pi") && find("pi")->kind == SuggestVar && !find("pi")->detail);

    // a string, however it came
    membersIn(&Lua, "local s = \"a\"\ns:up|", NULL, NULL, false);
    assert(find("upper"));
    membersIn(&Lua, "local s = tostring(1)\ns:up|", NULL, NULL, false);
    assert(find("upper"));
    membersIn(&Lua, "print((\"a\"):up|)", NULL, NULL, false);
    assert(find("upper"));

    // a vector of the vVPU
    membersIn(&Lua, "local v = vec(1, 2)\nlocal n = v:norm()\nn:le|", NULL, NULL, false);
    assert(find("len") && find("lerp"));
    membersIn(&Lua, "local v = vec(1, 2)\nv.|", NULL, NULL, false);
    assert(find("x") && find("dim"));
    membersIn(&Lua, "local v = vec(1, 2)\nv:ro|", NULL, NULL, false);
    assert(find("rotate") && strcmp(find("rotate")->detail, "rotate(angle)") == 0);
    membersIn(&Lua, "local v = vec(1, 2)\nv:get|", NULL, NULL, false);
    assert(find("gettheta"));
    membersIn(&Lua, "local v = vec(1, 2)\nlocal n = v:rotate(1)\nn:le|", NULL, NULL, false);
    assert(find("len"));

    // the cart's own table under a library's name is the cart's
    assert(fieldsAre(&Lua, "local math = {tau = 6}\nmath.|", "tau"));
    membersIn(&Lua, "local math = {tau = 6}\nmath.|", NULL, NULL, false);
    assert(S.size == 1);

    // and what the cart adds to the library comes first
    membersIn(&Lua, "function math.clamp(x) end\nmath.|", NULL, NULL, false);
    assert(rank("clamp") == 0 && find("abs"));

    membersIn(&Ts, "Math.flo|", NULL, NULL, false);
    assert(find("floor"));
    membersIn(&Ts, "const s = \"a\";\ns.toUp|", NULL, NULL, false);
    assert(find("toUpperCase"));
    membersIn(&Ts, "const v = new Vec(1, 2);\nv.no|", NULL, NULL, false);
    assert(find("norm"));
    membersIn(&Ts, "const v = new Vec(1, 2).rotate(1);\nv.ro|", NULL, NULL, false);
    assert(find("rotate"));

    // the vectors of Rhai, Rust and C
    tic_script script = Ts;
    script.keywordsCount = 0;
    script.name = "rhai";
    membersIn(&script, "let p = vec::batch(8, 2);\nfn TIC() { let q = p.rotate(1.0) * 2; p.ro| }", NULL, NULL, false);
    assert(find("rotate") && !find("batch"));
    membersIn(&script, "let p = vec(1, 2);\nfn TIC() { p.gett| }", NULL, NULL, false);
    assert(find("gettheta"));
    membersIn(&script, "fn TIC() {\n  let v = vec(1, 2);\n  let n = v.rotate(0.1);\n  n.le|\n}", NULL, NULL, false);
    assert(find("len") && find("lerp"));
    membersIn(&script, "vec::|", NULL, NULL, false);
    assert(S.size == 1 && find("batch"));

    script.name = "rust";
    membersIn(&script, "fn tic() {\n  let mut p = Batch::new(8, 2);\n  p.ro|\n}", NULL, NULL, false);
    assert(find("rotate") && !find("new"));
    membersIn(&script, "fn turn(p: &Batch) {\n  let q = p.rotate(0.1);\n  q.le|\n}", NULL, NULL, false);
    assert(find("len"));
    membersIn(&script, "fn tic() { let p = Batch::| }", NULL, NULL, false);
    assert(S.size == 3 && find("new") && find("from") && find("vec"));

    script.name = "c";
    indexOne(&script, "", NULL);
    suggest_query(&S, &script, "vec_gett", 8);
    assert(find("vec_gettheta"));
    suggest_query(&S, &script, "vec_ro", 6);
    assert(find("vec_rotate") && strcmp(find("vec_rotate")->detail, "vec_rotate(dst, a, angle)") == 0);
    membersIn(&Ts, "class Vec { a = 1 }\nconst v = new Vec(1, 2);\nv.|", NULL, NULL, false);
    assert(find("a"));

    // the names used alone
    indexOne(&Lua, "", NULL);
    suggest_query(&S, &Lua, "ma", 2);
    assert(find("math") && find("math")->kind == SuggestLib);
    suggest_query(&S, &Lua, "ipa", 3);
    assert(find("ipairs") && strcmp(find("ipairs")->detail, "ipairs(t)") == 0);
    suggest_query(&S, &Lua, "math", 4);
    assert(S.exact);

    puts("libraries ok");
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
    suggest_query(&S, &Lua, "enemy_", 6);

    const SuggestItem* count = find("enemy_count");
    assert(count && strcmp(count->file, "enemy.lua") == 0);
    assert(find("enemy_make") && find("enemy_make")->kind == SuggestFunc);

    // a name of this file has no other file
    indexOne(&Lua, "local mine_here = 1\n", NULL);
    suggest_query(&S, &Lua, "mine", 4);
    assert(find("mine_here") && find("mine_here")->file[0] == '\0');

    puts("files ok");
}

static void testTypes(void)
{
    indexOne(&Lua, "---@class Enemy\n---@alias Mode number\nlocal e = {}\n", NULL);
    suggest_query(&S, &Lua, "En", 2);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Lua, "Mod", 3);
    assert(find("Mode") && find("Mode")->kind == SuggestType);

    indexOne(&Ts,
             "interface Point { x: number }\nenum Dir { Up }\nclass Enemy {}\ntype Pair = [Point, Point];\n"
             "function update(p: Point): void {}\nconst helper = (a: number) => a;\nlet value = 1;\n",
             NULL);
    suggest_query(&S, &Ts, "Poi", 3);
    assert(find("Point") && find("Point")->kind == SuggestType);
    suggest_query(&S, &Ts, "Pai", 3);
    assert(find("Pair") && find("Pair")->kind == SuggestType);
    suggest_query(&S, &Ts, "Ene", 3);
    assert(find("Enemy") && find("Enemy")->kind == SuggestType);
    suggest_query(&S, &Ts, "upd", 3);
    assert(find("update") && find("update")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "hel", 3);
    assert(find("helper") && find("helper")->kind == SuggestFunc);
    suggest_query(&S, &Ts, "val", 3);
    assert(find("value") && find("value")->kind == SuggestVar);

    puts("types ok");
}

static void testRanking(void)
{
    indexOne(&Lua, "local move_player = 1\nlocal remove_item = 2\nlocal movement = 3\nlocal Move = 4\n", NULL);

    // a prefix beats a name that holds the letters, and a prefix of the same case beats another case
    suggest_query(&S, &Lua, "mov", 3);
    assert(rank("move_player") >= 0 && rank("movement") >= 0 && rank("remove_item") >= 0 && rank("Move") >= 0);
    assert(rank("move_player") < rank("remove_item"));
    assert(rank("movement") < rank("remove_item"));
    assert(rank("Move") < rank("remove_item"));
    assert(rank("move_player") < rank("Move"));

    // two letters: prefixes only
    suggest_query(&S, &Lua, "ov", 2);
    assert(!find("remove_item"));

    // the word as it is typed, whole, is not offered back
    suggest_query(&S, &Lua, "movement", 8);
    assert(!find("movement"));

    // the list is bounded
    char big[SUGGEST_ENTRIES * 24];
    big[0] = '\0';

    for(s32 i = 0; i < 200; i++)
        sprintf(big + strlen(big), "local item_%03d = %d\n", i, i);

    indexOne(&Lua, big, NULL);
    suggest_query(&S, &Lua, "ite", 3);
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
    suggest_query(&S, &Lua, "alp", 3);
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
    suggest_query(&S, &Lua, "this_name", 9);
    assert(S.size == 0);

    // a text that ends in the middle of a string, a comment or a word
    indexOne(&Lua, "local s = \"never closed", NULL);
    indexOne(&Lua, "--[[ never closed", NULL);
    indexOne(&Lua, "local tail_wor", NULL);
    suggest_query(&S, &Lua, "tail", 4);
    assert(find("tail_wor"));

    puts("limits ok");
}

// The time of an index and a query over a cart of about `size` letters.
static double indexTime(s32 size)
{
    static char text[64 * 1024];
    size_t used = 0;

    assert(size <= (s32)sizeof text);

    for(s32 i = 0; used < (size_t)size - 200; i++)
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
            suggest_query(&S, &Lua, "fn_", 3);
        }

        const double took = 1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC / Rounds;

        ms = turn ? MIN(ms, took) : took;
    }

    printf("index of %zu bytes and a query: %.3f ms\n", used, ms);

    return ms;
}

static void testSpeed(void)
{
    // up to this size the editor reads the cart between two letters, so it has
    // to be a small part of a frame (16 ms) even on a slow machine
    assert(indexTime(SUGGEST_DIRECT) < 4.0);

    // a full cart is read on a thread, where there are any: within a frame
    // still, for the builds that have none
    assert(indexTime(64 * 1024) < 16.0);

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
    suggest_query(&S, &Lua, "fi", 2);
    assert(find("first") && !find("fi"));
    suggest_query(&S, &Lua, "th", 2);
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
        suggest_query(&S, &Lua, "last_", 5);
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

// The names the editor offers of the vVPU in C, Rust and Rhai are in the files
// that give them; the other languages are asked themselves (conformance/libs.c).
static void testSources(const char* const* files)
{
    static const struct
    {
        const char* name;
        const char* owner; // NULL for all of them
        const char* forms[3];

    } Asked[] = {
        {"c", NULL, {" %s(", " %s;", " %s,"}},
        {"rust", "Batch", {"pub fn %s("}},
        {"rust", "Batch()", {"pub fn %s(", "    fn %s("}},
        {"rust", "VecOp", {"    %s,"}},
        {"rhai", "vec", {"\"%s\""}},
        {"rhai", "vec()", {"\"%s\""}},
    };

    static char text[256 * 1024];
    s32 names = 0;

    for(s32 i = 0; i < COUNT_OF(Asked); i++)
    {
        const tic_script script = {.name = Asked[i].name};
        const s32 at = strcmp(script.name, "c") == 0 ? 0 : strcmp(script.name, "rust") == 0 ? 1
                                                                                            : 2;
        FILE* file = fopen(files[at], "rb");
        assert(file);
        const size_t size = fread(text, 1, sizeof text - 1, file);
        fclose(file);
        assert(size > 0 && size < sizeof text - 1);
        text[size] = '\0';

        for(const LangLib* lib = lang_libs(&script); lib->names || lib->same; lib++)
        {
            if(!lib->names || (Asked[i].owner ? !lib->owner || strcmp(lib->owner, Asked[i].owner) != 0 : lib->owner != NULL))
                continue;

            for(const char* const* name = lib->names; *name; name++, names++)
            {
                bool there = false;

                for(s32 f = 0; f < COUNT_OF(Asked[i].forms) && Asked[i].forms[f]; f++)
                {
                    char alone[SUGGEST_NAME], form[SUGGEST_NAME * 2];

                    snprintf(alone, sizeof alone, "%.*s", lang_lib_size(*name), *name);
                    snprintf(form, sizeof form, Asked[i].forms[f], alone);
                    there = there || strstr(text, form);
                }

                if(!there)
                    printf("%s has no %s\n", files[at], *name);

                assert(there);
            }
        }
    }

    assert(names > 60);
    puts("sources ok");
}

int main(int argc, char** argv)
{
    suggest_init(&S);

    assert(argc == 4);
    testSources((const char* const*)argv + 1);

    testNames();
    testSkip();
    testApi();
    testMembers();
    testMembersFiles();
    testMembersJs();
    testMembersOthers();
    testLibraries();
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
