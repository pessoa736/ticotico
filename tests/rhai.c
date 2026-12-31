// Rhai (src/api/rhai.c and src/api/rhai): what is of its own, beside the
// console's functions, which the conformance probes measure. The cart's
// variables, its files, its vectors, the clock and where an error is.

#undef NDEBUG
#include "core/core.h"
#include "script.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static char Trace[4096];
static char Error[1024];

static void onTrace(void* data, const char* text, u8 color)
{
    (void)data;
    (void)color;
    strncat(Trace, text, sizeof Trace - strlen(Trace) - 2);
    strcat(Trace, "\n");
}

static void onError(void* data, const char* message)
{
    (void)data;

    if(!*Error)
        snprintf(Error, sizeof Error, "%s", message);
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

static void onExit(void* data)
{
    (void)data;
}

static tic_tick_data Data = {
    .error = onError,
    .trace = onTrace,
    .counter = onCounter,
    .freq = onFreq,
    .exit = onExit,
};

static void run(tic_mem* tic, const char* code, s32 frames)
{
    Trace[0] = Error[0] = '\0';

    tic_api_reset(tic);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);
    tic->cart.lang = 0;

    for(s32 i = 0; i < frames && !*Error; i++)
        tic_core_tick(tic, &Data);
}

static void expect(const char* trace)
{
    if(*Error || strcmp(Trace, trace) != 0)
    {
        fprintf(stderr, "error: %s\ntrace:\n%s\nexpected:\n%s\n", Error, Trace, trace);
        assert(false);
    }
}

static void expectError(const char* part, s32 line)
{
    const tic_script* script = NULL;

    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, "rhai") == 0)
            script = *it;

    assert(script);

    if(!strstr(Error, part) || script->errorLine(NULL, Error) != line)
    {
        fprintf(stderr, "error: %s\nexpected: %s at line %d\n", Error, part, line);
        assert(false);
    }
}

// A function sees the cart's variables, as in the other languages, to read
// and to change, and a variable of its own with the same name wins.
static void testVariables(tic_mem* tic)
{
    run(tic,
        "// script: rhai\n"
        "const SPEED = 3;\n"
        "let score = 1;\n"
        "let list = [1, 2];\n"
        "let hero = #{ x: 1, tags: [] };\n"
        "fn add(n) { score += n; }\n"
        "add(1);\n"
        "let late = score * 10;\n"
        "fn shadow() { let score = 100; score += 1; score }\n"
        "fn move() { this.x += SPEED; this.tags.push(\"moved\"); }\n"
        "fn fact(n) { if n < 2 { 1 } else { n * fact(n - 1) } }\n"
        "fn param(score) { score = 7; score }\n"
        "fn BOOT() { trace(`boot ${score} ${late}`); }\n"
        "fn TIC() {\n"
        "  add(5); list.push(score); list[0] = 9; hero.move(); hero.x *= 2;\n"
        "  let double = |v| v * SPEED;\n"
        "  for i in 0..2 { score += double.call(i); }\n"
        "  trace(`${score} ${late} ${list} ${hero.x} ${hero.tags.len()} ${shadow()} ${param(1)} ${fact(5)}`);\n"
        "}\n",
        2);
    expect("boot 2 20\n"
           "10 20 [9, 2, 7] 8 1 101 7 120\n"
           "18 20 [9, 2, 7, 15] 22 2 101 7 120\n");

    // a constant stays one
    run(tic, "// script: rhai\nconst A = 1;\nfn TIC() {\n  A = 2;\n}\n", 1);
    expectError("constant", 4);

    puts("variables ok");
}

static void testApi(tic_mem* tic)
{
    run(tic,
        "// script: rhai\n"
        "let remapped = 0;\n"
        "fn TIC() {\n"
        "  cls(0); pix(1, 1, 5); pix(2.7, 1.0, 6);\n"
        "  trace(`${pix(1, 1)} ${pix(2, 1)} ${print(\"HI\", 0, 50)} ${print(12, 0, 60)}`);\n"
        "  let m = mouse(); trace(`${m.len()} ${type_of(m[0])} ${m[2]}`);\n"
        "  mset(0, 0, 1);\n"
        "  map(0, 0, 2, 1, 0, 0, -1, 1, |tile, x, y| { remapped += 1; [tile + 1, 1, 0] });\n"
        "  map(0, 0, 1, 1, 0, 0, [0, 1, 2], 1, Fn(\"same\"));\n"
        "  spr(1, 0, 0, [0, 1], 1, 0, 0, 1, 1);\n"
        "  ttri(0, 0, 10, 0, 0, 10, 0, 0, 1, 0, 0, 1, 0, [4], 1, 1.5, 1);\n"
        "  sync(0, 0, false); poke(0x14404, 5); trace(peek(0x14404));\n"
        "  trace(remapped);\n"
        "  let t = max(1, 2) + min(3, 4) + floor(2.5); trace(t);\n"
        "  let a = [1, 2, 3].map(|v| v * 2); trace(a);\n"
        "}\n"
        "fn same(tile, x, y) { tile }\n",
        1);
    expect("5 6 11 11\n"
           "7 i64 false\n"
           "5\n"
           "2\n"
           "7.0\n"
           "[2, 4, 6]\n");

    run(tic, "// script: rhai\nfn TIC() {\n  rect(1, 2, 3);\n}\n", 1);
    expectError("rect", 3);

    run(tic, "// script: rhai\nfn TIC() {\n  circ(1, 2, [1], 3);\n}\n", 1);
    expectError("circ takes a number as argument 3", 3);

    run(tic, "// script: rhai\nfn TIC() {\n  map(0, 0, 9, 9, 0, 0, -1, 1, |t, x, y| nothing);\n}\n", 1);
    expectError("nothing", 3);

    puts("api ok");
}

static void testErrors(tic_mem* tic)
{
    run(tic, "// script: rhai\n\nlet x = ;\n", 1);
    expectError("Unexpected", 3);

    run(tic, "// script: rhai\nfn deep() {\n  missing + 1\n}\nfn TIC() {\n  deep();\n}\n", 1);
    expectError("Variable not found: missing", 3);

    run(tic, "// script: rhai\nlet a = 1;\n", 1);
    assert(strstr(Error, "TIC"));

    run(tic, "// script: rhai\nfn TIC() {\n  print(\"a\", \"b\", 1, 2, 3, 4, 5, 6, 7);\n}\n", 1);
    expectError("print", 3);
    assert(!strstr(Error, "print_"));

    // more calls inside of calls than there is stack for
    run(tic, "// script: rhai\nfn down(n) { down(n + 1) }\nfn TIC() { down(0); }\n", 1);
    assert(strstr(Error, "overflow"));

    run(tic, "// script: rhai\nfn down(n) { if n > 0 { let a = [n, #{ b: down(n - 1) }]; a[0] } else { 0 } }\nfn TIC() { trace(down(1000)); }\n", 1);
    expect("1000\n");

    // nothing of the disk
    run(tic, "// script: rhai\nimport \"/etc/hostname\" as h;\nfn TIC() {}\n", 1);
    expectError("no file '/etc/hostname'", 2);

    puts("errors ok");
}

static void testFiles(tic_mem* tic)
{
    run(tic,
        "// script: rhai\n"
        "import \"enemy\" as enemy;\n"
        "let mine = 1;\n"
        "fn TIC() {\n"
        "  enemy::hit(2); enemy::hit(mine);\n"
        "  trace(`${enemy::life()} ${enemy::MAX}`);\n"
        "  trace(read_file(\"levels.txt\").split(\"\\n\")[1]);\n"
        "  trace(type_of(read_file(\"nope.txt\")));\n"
        "}\n"
        "// @@@ file: enemy.rhai\n"
        "import \"deep\" as deep;\n"
        "export const MAX = 10;\n"
        "let life = MAX;\n"
        "let mine = 99;\n"
        "fn hit(n) { life -= deep::twice(n); }\n"
        "fn life() { life }\n"
        "// @@@ file: deep.rhai\n"
        "fn twice(n) { n * 2 }\n"
        "// @@@ file: levels.txt\n"
        "title\n"
        "3,4\n",
        2);
    expect("4 10\n3,4\n()\n-2 10\n3,4\n()\n");

    // an error in another file is on its line of the cart
    run(tic,
        "// script: rhai\n"
        "import \"enemy\" as enemy;\n"
        "fn TIC() { enemy::hit(); }\n"
        "// @@@ file: enemy.rhai\n"
        "fn hit() {\n"
        "  oops += 1;\n"
        "}\n",
        1);
    expectError("oops", 6);

    run(tic,
        "// script: rhai\n"
        "import \"a\" as a;\n"
        "fn TIC() {}\n"
        "// @@@ file: a.rhai\n"
        "import \"b\" as b;\n"
        "// @@@ file: b.rhai\n"
        "import \"a\" as a;\n",
        1);
    assert(strstr(Error, "import each other"));

    puts("files ok");
}

// Calls of files in other languages, both ways.
static void testBridge(tic_mem* tic)
{
    run(tic,
        "// script: rhai\n"
        "import \"phys\" as phys;\n"
        "fn TIC() {\n"
        "  trace(phys::add(2, 3) + 1);\n"
        "  trace(phys::half(3));\n"
        "  trace(phys::greet(\"davi\"));\n"
        "  trace(phys::yes());\n"
        "  let list = [10, 20, 30]; trace(list[phys::add(1, 1)]);\n"
        "  try { phys::boom(); } catch (e) { trace(`caught ${e}`.contains(\"bang\")); }\n"
        "}\n"
        "// @@@ file: phys.lua\n"
        "function add(a, b) return a + b end\n"
        "function half(a) return a / 2 end\n"
        "function greet(n) return 'hi ' .. n end\n"
        "function yes() return true end\n"
        "function boom() error('bang') end\n",
        1);
    expect("6\n1.5\nhi davi\ntrue\n30\ntrue\n");

    run(tic,
        "-- script: lua\n"
        "local r = require 'calc'\n"
        "function TIC()\n"
        "  trace(r.count(2))\n"
        "  trace(r.name())\n"
        "  trace(select(2, pcall(r.bad)):match('nope') ~= nil)\n"
        "end\n"
        "-- @@@ file: calc.rhai\n"
        "let total = 10;\n"
        "fn count(n) { total += n; total }\n"
        "fn name() { \"rhai\" }\n"
        "fn bad() { nope }\n",
        2);
    expect("12\nrhai\ntrue\n14\nrhai\ntrue\n");

    puts("bridge ok");
}

static void testVec(tic_mem* tic)
{
    run(tic,
        "// script: rhai\n"
        "let a = vec(1, 2);\n"
        "let b = vec([3, 4.0]);\n"
        "fn TIC() {\n"
        "  trace(`${a + b} ${a * 2} ${2 * a} ${-a} ${b / b} ${1.5 - a}`);\n"
        "  trace(`${(a + b).x} ${a.dim} ${a[1]} ${a == vec(1, 2)} ${a != b}`);\n"
        "  let same = a; same.x = 10; trace(`${a.x} ${a.copy() == a}`);\n"
        "  a[1] = 5; a.y += 1; trace(a);\n"
        "  trace(`${vec(3, 4).len()} ${vec(1, 0).dot(vec(0, 1))} ${vec(1, 0).cross(vec(0, 1))} ${vec(0, 0).dist(b)}`);\n"
        "  trace(`${vec(1, 0, 0).cross(vec(0, 1, 0))} ${vec(3, 4).mat(vec([[0, 1], [-1, 0]]))}`);\n"
        "  let r = vec(3, 4).rotate(PI() / 2); trace(`${(r * 100 + 0.5).floor() / 100} ${vec(1, 2).rotate(0)}`);\n"
        "  trace(`${vec(1, 0).rotate(1).gettheta()} ${vec([[1, 0], [2, 0]]).gettheta().list()}`);\n"
        "  try { vec(1, 2, 3).rotate(1); } catch (e) { trace(`${e}`.contains(\"2D\")); }\n"
        "  let p = vec::batch(1000, 2, 120, 68);\n"
        "  let v = vec::batch(1000, 2);\n"
        "  for i in 0..1000 { v[i] = vec((i + 1) % 7 - 3, (i + 1) % 5 - 2); }\n"
        "  for f in 0..60 { p.madd(v, 1).wrap(240, 136); }\n"
        "  trace(`${p.count}x${p.dim} ${p[0]} ${p[999]}`);\n"
        "  try { p.x } catch (e) { trace(`${e}`.contains(\"batch\")); }\n"
        "  let n = 0;\n"
        "  try { let big = []; loop { big.push(vec::batch(1000, 2)); n += 1; } } catch (e) { trace(`${`${e}`.contains(\"full\")} ${n >= 4}`); }\n"
        "  try { vec::batch(10, 2).madd(vec::batch(3, 2)); trace(\"fit\"); } catch (e) { trace(`${e}`.contains(\"go into\")); }\n"
        "  cls(0); pix(vec(3, 4), 5); pix(vec([[1, 1], [2, 2], [3, 3]]), 7); line(vec(0, 10), vec(4, 10), 9); rect(vec(20, 20), 2, 2, 6);\n"
        "  mset(vec(1, 2), 33); circ(vec::batch(2, 2, 50, 50), 1, 4);\n"
        "  trace(`${pix(3, 4)}${pix(1, 1)}${pix(3, 3)}${pix(2, 10)}${pix(vec(21, 21))}${mget(1, 2)}${pix(50, 51)}`);\n"
        "  try { line(vec([[0, 0], [1, 1]]), vec(1, 1), 1); } catch (e) { trace(`${e}`.contains(\"not a batch\")); }\n"
        "  trace(vec([[1, 2], [3, 4]]).list()); trace([vec(1, 2), #{ v: \"a\" }]);\n"
        "}\n",
        1);
    expect("vec(4.0, 6.0) vec(2.0, 4.0) vec(2.0, 4.0) vec(-1.0, -2.0) vec(1.0, 1.0) vec(0.5, -0.5)\n"
           "4.0 2 2.0 true true\n"
           "10.0 true\n"
           "vec(10.0, 6.0)\n"
           "5.0 0.0 1.0 5.0\n"
           "vec(0.0, 0.0, 1.0) vec(-4.0, 3.0)\n"
           "vec(-4.0, 3.0) vec(1.0, 2.0)\n"
           "1.0 [[0.0], [0.0]]\n"
           "true\n"
           "1000x2 vec(0.0, 8.0) vec(60.0, 84.0)\n"
           "true\n"
           "true true\n"
           "true\n"
           "57796334\n"
           "true\n"
           "[[1.0, 2.0], [3.0, 4.0]]\n"
           "[vec(1.0, 2.0), #{\"v\": \"a\"}]\n");

    // the vectors of a frame are gone after it
    assert(((tic_core*)tic)->vpu.batches == 2);

    puts("vec ok");
}

static u64 skippedFrames(tic_mem* tic, const char* code)
{
    run(tic, code, 20);
    assert(!*Error);

    const tic_core* core = (tic_core*)tic;
    assert(core->clock.budget == 5967);
    return core->clock.skipped;
}

// The clock slows Rhai down at the same point as Lua, and a host can stop it.
static void testClock(tic_mem* tic)
{
    const u64 lua = skippedFrames(tic,
                                  "-- script: lua\n-- clock: 0.358\nn = 0\n"
                                  "function TIC() n = n + 1 if n == 1 then local s = 0 for i = 1, 30000 do s = s + i end end end\n");
    const u64 rhai = skippedFrames(tic,
                                   "// script: rhai\n// clock: 0.358\nlet n = 0;\n"
                                   "fn TIC() { n += 1; if n == 1 { let s = 0; for i in 1..30001 { s += i; } } }\n");

    printf("clock: %u frames skipped, %u in Lua\n", (unsigned)rhai, (unsigned)lua);
    assert(rhai + 4 >= lua && rhai <= lua + 4);

    tic_core* core = (tic_core*)tic;
    static const volatile bool Stop = true;
    core->stop = &Stop;
    run(tic, "// script: rhai\nfn TIC() {\n  loop {}\n}\n", 1);
    core->stop = NULL;
    assert(strstr(Error, "erminated"));

    puts("clock ok");
}

int main(void)
{
    tic_mem* tic = tic_core_create(44100, TIC80_PIXEL_COLOR_RGBA8888);

    testVariables(tic);
    testApi(tic);
    testErrors(tic);
    testFiles(tic);
    testBridge(tic);
    testVec(tic);
    testClock(tic);

    tic_core_close(tic);

    puts("rhai tests passed");
    return 0;
}
