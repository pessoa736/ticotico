/* C and Rust in a cart: the files the compiler gets, what a source may not
 * have, the hash a module carries, and, where the PC has clang or rustc with
 * their WASM target, a cart compiled and run, alone and required from Lua.
 *
 * Target ccompile-test in cmake/tests.cmake; `ctest -R ccompile` runs it.
 */
#include "studio/ccompile.h"
#include "core/core.h"
#include "cart.h"
#include "script.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

static const tic_script* scriptNamed(const char* name)
{
    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, name) == 0)
            return *it;

    return NULL;
}

static char Trace[4096];
static char Error[4096];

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

static void testSources(const tic_script* c)
{
    const char* code =
        "// script: c\n"
        "#include \"tic80.h\"\n"
        "// @@@ file: util.h\n"
        "int add(int a, int b);\n"
        "// @@@ file: levels.txt\n"
        "1,2\n"
        "// @@@ file: util.c\n"
        "int add(int a, int b) { return a + b; }\n";

    CSource sources[CCOMPILE_FILES];
    const s32 count = ccompile_sources(code, c, sources, CCOMPILE_FILES);

    assert(count == 3);
    assert(strcmp(sources[0].name, "main.c") == 0 && !sources[0].header && sources[0].firstLine == 0);
    assert(strcmp(sources[1].name, "util.h") == 0 && sources[1].header && sources[1].firstLine == 3);
    assert(strcmp(sources[2].name, "util.c") == 0 && !sources[2].header && sources[2].firstLine == 7);

    // a Lua cart has C only in its .c files
    const tic_script* lua = scriptNamed("lua");
    assert(ccompile_sources("-- script: lua\n-- @@@ file: a.c\nint x;\n", lua, sources, CCOMPILE_FILES) == 1);
    assert(ccompile_sources("-- script: lua\nx = 1\n", lua, sources, CCOMPILE_FILES) == 0);

    // an official player runs C as the wasm module the cart carries
    const char* reason = NULL;
    char* flat = tic_core_flatten("// title:  Hi\n  // script: c\nint x;\n// @@@ file: util.h\nint y;\n", c, &reason);
    assert(flat && !reason);
    assert(strcmp(flat, "-- title:  Hi\n-- script: wasm\n") == 0);
    free(flat);

    assert(!tic_core_flatten("// script: c\nint x;\n// @@@ file: a.txt\n1\n", c, &reason) && reason);

    puts("ccompile sources ok");
}

// The error of a cart's one C file, NULL for none.
static const char* checkOne(const char* text)
{
    static char error[256];
    CSource sources[2] = {
        {.name = "main.c", .text = text, .size = (s32)strlen(text), .firstLine = 0},
        {.name = "util.h", .text = "", .size = 0, .firstLine = 9, .header = true},
    };

    return ccompile_check(sources, 2, error, sizeof error);
}

static void testCheck(void)
{
    assert(!checkOne("#include \"tic80.h\"\n#include <stdint.h>\n#include \"util.h\"\nint x = '\"';\n"));
    assert(!checkOne("#pragma once\n#pragma GCC diagnostic ignored \"-Wall\"\n// #include \"/etc/passwd\"\n/* #include <stdio.h> */\n"));
    assert(!checkOne("const char* s = \"#include </etc/passwd>\";\n"));

    static const char* const Refused[] =
        {
            "#include \"/etc/passwd\"\n",
            "#include \"../x.h\"\n",
            "#include <stdio.h>\n",
            "#define P \"/etc/passwd\"\n#include P\n",
            "#include_next <stdint.h>\n",
            "#embed \"/etc/passwd\"\n",
            "#import \"x.h\"\n",
            "#/**/include \"/etc/passwd\"\n",
            "#/*\n*/include \"/etc/passwd\"\n",
            "#inc\\\nlude \"/etc/passwd\"\n",
            "%:include \"/etc/passwd\"\n",
            "  #  include <util.h>\n",
            "#if __has_include(\"/etc/passwd\")\n#endif\n",
            "_Pragma(\"GCC dependency \\\"/etc/passwd\\\"\")\n",
            "#pragma GCC dependency \"/etc/passwd\"\n",
            "#include \"tic80.h\" junk\n",
        };

    for(size_t i = 0; i < sizeof Refused / sizeof Refused[0]; i++)
    {
        const char* error = checkOne(Refused[i]);

        if(!error)
        {
            fprintf(stderr, "not refused: %s\n", Refused[i]);
            assert(false);
        }
    }

    // the error names the cart's line
    const char* error = checkOne("int a;\nint b;\n#include \"/x\"\n");
    assert(strncmp(error, "cart:3:", 7) == 0);

    error = checkOne("int a; /*\n\n*/ int b;\n#include \"/x\"\n");
    assert(strncmp(error, "cart:4:", 7) == 0);

    // no file outside the compiler's folder
    CSource bad = {.name = "../x.c", .text = "", .size = 0};
    char text[256];
    assert(ccompile_check(&bad, 1, text, sizeof text));

    puts("ccompile check ok");
}

static void testHash(void)
{
    static u8 module[256] = {0, 'a', 's', 'm', 1, 0, 0, 0};
    assert(ccompile_module_hash(module, 8) == 0);

    const s32 size = ccompile_add_hash(module, 8, sizeof module, 0x1122334455667788ull);
    assert(size > 8);
    assert(ccompile_module_hash(module, size) == 0x1122334455667788ull);
    assert(!ccompile_add_hash(module, size, size + 4, 1));
    assert(ccompile_module_hash((const u8*)"garbage!", 8) == 0);

    CSource a = {.name = "main.c", .text = "int x;", .size = 6};
    CSource b = a;
    b.text = "int y;";
    assert(ccompile_hash(&a, 1, false) != ccompile_hash(&b, 1, false));
    assert(ccompile_hash(&a, 1, false) == ccompile_hash(&a, 1, false));

    puts("ccompile hash ok");
}

static void run(tic_mem* tic, s32 frames)
{
    static tic_tick_data data = {
        .error = onError,
        .trace = onTrace,
        .counter = onCounter,
        .freq = onFreq,
    };

    Trace[0] = Error[0] = '\0';
    tic_api_reset(tic);

    for(s32 i = 0; i < frames && !*Error; i++)
        tic_core_tick(tic, &data);
}

static void compileAndRun(tic_mem* tic, const char* code, const char* trace)
{
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);

    const tic_script* main = tic_get_script(tic);
    assert(ccompile_needed(&tic->cart, main, false));

    static char output[16384];

    if(!ccompile_run(&tic->cart, main, false, output, sizeof output))
    {
        fprintf(stderr, "compile failed:\n%s\n", output);
        assert(false);
    }

    assert(tic->cart.binary.size > 0);
    assert(!ccompile_needed(&tic->cart, main, false));

    run(tic, 2);

    if(*Error || strcmp(Trace, trace) != 0)
    {
        fprintf(stderr, "error: %s\ntrace:\n%s\nexpected:\n%s\n", Error, Trace, trace);
        assert(false);
    }
}

// The GAME MENU a compiled cart made in its BOOT, which called menuset() with
// texts of its memory.
static void checkMenu(tic_mem* tic)
{
    tic_core* core = (tic_core*)tic;
    const tic_menu_item* item = tic_core_menu_item(tic, 1);

    assert(tic_core_menu_list(tic, -1, NULL) == 2);
    assert(item && strcmp(item->label, "SOUND VOLUME") == 0 && strcmp(item->values, "LOW|HIGH") == 0);
    assert(core->api.menuget(tic, 1) == 1);

    item = tic_core_menu_item(tic, 2);
    assert(item && item->disabled && item->parent == 1 && !*item->values);

    s32 parent = 0, row = 0;
    assert(tic_core_menu_asked(tic, &parent, &row) && parent == 1);
}

#if !defined(_WIN32)
// A compiler that ends with no word of its own: the cart's author is told.
static void testSilent(tic_mem* tic, const char* body, const char* expected)
{
    char path[] = "/tmp/ccompile-test-XXXXXX";
    const s32 fd = mkstemp(path);
    FILE* file = fd >= 0 ? fdopen(fd, "w") : NULL;
    assert(file);
    fprintf(file, "#!/bin/sh\n%s\n", body);
    fchmod(fd, 0700);
    fclose(file);

    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "// script: c\nint x;\n");
    setenv("TIC80_CLANG", path, 1);

    static char output[16384];
    assert(!ccompile_run(&tic->cart, scriptNamed("c"), false, output, sizeof output));
    unsetenv("TIC80_CLANG");
    remove(path);

    if(strcmp(output, expected) != 0)
    {
        fprintf(stderr, "expected:\n%s\ngot:\n%s\n", expected, output);
        assert(false);
    }
}
#endif

static void testCompile(tic_mem* tic)
{
    if(!ccompile_available(CLanguage_C))
    {
        puts("ccompile compile skipped: no clang with the wasm32 target");
        return;
    }

    // C alone, its files compiled together, a header of the cart
    compileAndRun(tic,
                  "// script: c\n"
                  "#include \"tic80.h\"\n"
                  "#include \"util.h\"\n"
                  "WASM_EXPORT(\"BOOT\") void BOOT(void)\n"
                  "{\n"
                  "    char text[16];\n"
                  "    itoa10(add(40, 2), text);\n"
                  "    trace(text, 15);\n"
                  "    trace(sinf(PI / 2) > 0.999f && cosf(0) > 0.999f && sqrtf(16) == 4 ? \"math\" : \"no math\", 15);\n"
                  "}\n"
                  "WASM_EXPORT(\"TIC\") void TIC(void) { cls(3); }\n"
                  "// @@@ file: util.h\n"
                  "int add(int a, int b);\n"
                  "// @@@ file: util.c\n"
                  "int add(int a, int b) { return a + b; }\n",
                  "42\nmath\n");

    // a C file called from Lua
    compileAndRun(tic,
                  "-- script: lua\n"
                  "local physics = require 'physics'\n"
                  "trace(physics.add(2, 3))\n"
                  "function TIC() end\n"
                  "-- @@@ file: physics.c\n"
                  "#include \"tic80.h\"\n"
                  "WASM_EXPORT(\"add\") int add(int a, int b) { return a + b; }\n",
                  "5\n");

    // the vVPU: positions += velocity * 0.5, its own RAM, read back
    compileAndRun(tic,
                  "// script: c\n"
                  "#include \"tic80.h\"\n"
                  "static void show(float x) { char t[16]; itoa10((int32_t)(x * 10), t); trace(t, 15); }\n"
                  "WASM_EXPORT(\"BOOT\") void BOOT(void)\n"
                  "{\n"
                  "    Vec pos = vec_new(3, 2), vel = vec_new(1, 2), len = vec_new(3, 1);\n"
                  "    const float start[6] = {0, 0, 10, 0, 0, 20};\n"
                  "    vec_write(pos, start);\n"
                  "    vec_set(vel, 0, 0, 3);\n"
                  "    vec_set(vel, 0, 1, 4);\n"
                  "    vec_madd(pos, vel, 0.5f);\n"
                  "    vec_op(VEC_SUB, pos, pos, pos);\n"
                  "    vec_write(pos, start);\n"
                  "    vec_op(VEC_ADD, pos, pos, vel);\n"
                  "    vec_length(len, vel);\n"
                  "    float out[6];\n"
                  "    vec_read(pos, out);\n"
                  "    show(out[2]); show(out[5]); show(vec_get(len, 2, 0));\n"
                  "    show(vec_count(pos)); show(vec_dim(pos)); show(vec_dim(12345));\n"
                  "    Vec turn = vec_new(2, 2), turned = vec_new(1, 2);\n"
                  "    const float rows[4] = {0, 1, -1, 0};\n"
                  "    vec_write(turn, rows);\n"
                  "    vec_matmul(turned, vel, turn);\n"
                  "    show(vec_get(turned, 0, 0)); show(vec_get(turned, 0, 1));\n"
                  "    vec_rotate(vel, vel, 3.14159265f);\n"
                  "    show(vec_get(vel, 0, 0) - 0.01f); show(vec_get(vel, 0, 1) - 0.01f);\n"
                  "    vec_set(vel, 0, 0, 0); vec_gettheta(len, vel); show(vec_get(len, 0, 0));\n"
                  "    vec_free(turned);\n"
                  "    vec_free(turn);\n"
                  "    vec_free(len);\n"
                  "    vec_free(vel);\n"
                  "    vec_free(pos);\n"
                  "}\n"
                  "WASM_EXPORT(\"TIC\") void TIC(void) {}\n",
                  "130\n240\n50\n30\n20\n0\n-40\n30\n-30\n-40\n-15\n");

    assert(((tic_core*)tic)->vpu.ram[0] == 0); // all freed: USED is 0

    // an index out of a batch stops the cart
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "// script: c\n"
             "#include \"tic80.h\"\n"
             "WASM_EXPORT(\"BOOT\") void BOOT(void) { Vec v = vec_new(2, 2); vec_set(v, 2, 0, 1); trace(\"past\", 15); }\n"
             "WASM_EXPORT(\"TIC\") void TIC(void) {}\n");

    {
        static char output[16384];
        assert(ccompile_run(&tic->cart, tic_get_script(tic), false, output, sizeof output));
        run(tic, 1);
        assert(strstr(Error, "vVPU") && !strstr(Trace, "past"));
    }

    // the compiler's error names the cart's line
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "// script: c\n"
             "int x;\n"
             "// @@@ file: bad.c\n"
             "int y = ;\n");

    static char output[16384];
    assert(!ccompile_run(&tic->cart, tic_get_script(tic), false, output, sizeof output));

    if(!strstr(output, "cart:4:"))
    {
        fprintf(stderr, "no cart line in:\n%s\n", output);
        assert(false);
    }

    assert(!strstr(output, "tic80-c-"));

    compileAndRun(tic,
                  "// script: c\n"
                  "// menu: START\n"
                  "#include \"tic80.h\"\n"
                  "WASM_EXPORT(\"BOOT\") void BOOT(void)\n"
                  "{\n"
                  "    menuset(1, \"SOUND VOLUME\", \"LOW|HIGH\", 1, -1, true);\n"
                  "    menuset(2, \"OFF\", NULL, -1, 1, false);\n"
                  "    menuset(3, \"GONE\", \"\", -1, -1, true);\n"
                  "    menudel(3);\n"
                  "    menuclose();\n"
                  "    menuopen(1);\n"
                  "    trace(menuget(1) == 1 && menuget(0) == -1 ? \"menu\" : \"none\", 15);\n"
                  "}\n"
                  "WASM_EXPORT(\"TIC\") void TIC(void) {}\n",
                  "menu\n");
    checkMenu(tic);

    puts("ccompile compile ok");
}

// The problem of a Rust source, NULL for none.
static const char* rustCheck(const char* text)
{
    static char error[256];
    const CSource source = {.name = "main.rs", .text = text, .size = (s32)strlen(text), .firstLine = 0, .rust = true};
    return ccompile_check(&source, 1, error, sizeof error);
}

static void testRustCheck(const tic_script* rust)
{
    // the main file and the modules, or the .rs files of another language
    const char* code = "// script: rust\nmod enemy;\n// @@@ file: enemy.rs\npub fn go() {}\n// @@@ file: notes.txt\nx\n";
    CSource sources[CCOMPILE_FILES];

    assert(ccompile_sources(code, rust, sources, CCOMPILE_FILES) == 2);
    assert(strcmp(sources[0].name, "main.rs") == 0 && sources[0].rust && sources[0].firstLine == 0);
    assert(strcmp(sources[1].name, "enemy.rs") == 0 && sources[1].rust && sources[1].firstLine == 3);
    assert(ccompile_sources("-- script: lua\n-- @@@ file: a.rs\nfn a() {}\n", scriptNamed("lua"), sources, CCOMPILE_FILES) == 1);

    // what a cart may have: the words in comments, strings and longer names,
    // and quotes that start no string
    static const char* const Good[] = {
        "mod tic80;\nuse tic80::*;\nfn main() {}\n",
        "// include_str!(\"/etc/passwd\")\n/* env!(\"HOME\") /* asm!() */ include!() */ fn a() {}",
        "const A: &str = \"include_str!(\\\"x\\\")\"; const B: &str = r#\"env!(\"HOME\")\"#; const C: &[u8] = br\"asm\\\";",
        "fn include_all() { let environment = 1; }",
        "fn a<'a>(x: &'a str) -> &'a str { let c = '\"'; let d = '\\''; let e = '\\\\'; x }",
        "#[derive(Clone)] struct P { path: i32, link: i32 }",
        "#![allow(dead_code)]\nfn a() { let path = [1, 2]; let link = path[0]; }",
        "fn a() { let e = '\xc3\xa9'; let f = 'z'; }",
        "macro_rules! twice { ($a: expr) => { $a * 2 } }",
    };

    for(size_t i = 0; i < sizeof Good / sizeof Good[0]; i++)
        if(rustCheck(Good[i]))
        {
            fprintf(stderr, "refused: %s\n%s\n", Good[i], rustCheck(Good[i]));
            assert(false);
        }

    // what it may not, however it hides it
    static const char* const Bad[] = {
        "const A: &str = include_str!(\"/etc/passwd\");",
        "const A: &[u8] = core::include_bytes ! (\"/etc/passwd\");",
        "include!(\"/etc/passwd\");",
        "use core::include_str as x;",
        "const A: &str = r#include_str!(\"x\");",
        "const A: &str = env!(\"HOME\");",
        "const A: Option<&str> = option_env!(\"HOME\");",
        "core::arch::global_asm!(\".incbin \\\"/etc/passwd\\\"\");",
        "#[path = \"/etc/passwd\"] mod x;",
        "#[cfg_attr(all(), path = \"/etc/passwd\")] mod x;",
        "# [ /* a */ r#path = \"/etc/passwd\" ] mod x;",
        "#[link(name = \"secret\", kind = \"static\")] unsafe extern \"C\" {}",
        "#![feature(concat_idents)]",
        "macro_rules! m { ($a: meta) => { #[$a] mod x; } } m!(path = \"/etc/passwd\");",
        // strings and lifetimes that end where they don't seem to
        "const A: &str = \"\\\\\"; const B: &str = env!(\"HOME\"); // \"",
        "const A: &str = r\"\\\"; const B: &str = env!(\"HOME\"); // \"",
        "m!('r\"\\\"\", env!(\"HOME\"), \"\");",
        "m!(1r\"\\\"\", env!(\"HOME\"), \"\");",
        "m!(\"\"r\"\\\"\", env!(\"HOME\"), \"\");",
        "const A: char = '\"'; const B: &str = env!(\"HOME\"); // \"",
        "const A: &str = \xe2\x80\x8e"
        "env!(\"HOME\");",
        "/* /* */ \" */ const B: &str = env!(\"HOME\"); // \"",
        "#!/bin/sh \"\nconst B: &str = env!(\"HOME\"); // \"",
        "\n---\n\"\n---\nconst B: &str = env!(\"HOME\"); // \"",
    };

    for(size_t i = 0; i < sizeof Bad / sizeof Bad[0]; i++)
        if(!rustCheck(Bad[i]))
        {
            fprintf(stderr, "let through: %s\n", Bad[i]);
            assert(false);
        }

    assert(strncmp(rustCheck("fn a() {}\n\nconst A: &str = \"a\nb\"; const B: &str = env!(\"X\");"), "cart:4:", 7) == 0);

    // one module for a cart: one language, and no name twice
    static char error[256];
    const char* mixed = "// script: rust\n// @@@ file: a.c\nint x;\n";
    assert(ccompile_check(sources, ccompile_sources(mixed, rust, sources, CCOMPILE_FILES), error, sizeof error) && strstr(error, "not both"));
    const char* twice = "// script: rust\n// @@@ file: Main.rs\nfn a() {}\n";
    assert(ccompile_check(sources, ccompile_sources(twice, rust, sources, CCOMPILE_FILES), error, sizeof error) && strstr(error, "two files"));
    const char* own = "// script: rust\n// @@@ file: tic80.rs\nfn a() {}\n";
    assert(ccompile_check(sources, ccompile_sources(own, rust, sources, CCOMPILE_FILES), error, sizeof error));

    puts("ccompile Rust check ok");
}

static void compileRust(tic_mem* tic, const char* code)
{
    static char output[16384];

    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);

    if(!ccompile_run(&tic->cart, tic_get_script(tic), false, output, sizeof output))
    {
        fprintf(stderr, "compile failed:\n%s\n", output);
        assert(false);
    }
}

static void testRust(tic_mem* tic)
{
    if(!ccompile_available(CLanguage_Rust))
    {
        puts("ccompile Rust skipped: no rustc with the wasm32-unknown-unknown target");
        return;
    }

    // modules, the standard library, and a trace with no color
    const char* code = "// script: rust\n"
                       "mod tic80;\n"
                       "mod util;\n"
                       "use tic80::*;\n"
                       "#[unsafe(export_name = \"BOOT\")]\n"
                       "pub fn boot() {\n"
                       "    let all: Vec<i32> = (1..=4).map(util::square).collect();\n"
                       "    trace!(format!(\"{:?} {:.2}\", all, 1.0f32.exp()));\n"
                       "    trace!(\"text\", 15);\n"
                       "    trace!(if print!(\"wide\", 0, 0) > 8 { \"width\" } else { \"none\" });\n"
                       "}\n"
                       "#[unsafe(export_name = \"TIC\")]\n"
                       "pub fn tic() { cls(3); }\n"
                       "// @@@ file: util.rs\n"
                       "use crate::{print, tic80::*};\n"
                       "pub fn square(x: i32) -> i32 { if x == 1 { print!(\"a\", 1, 1); trace!(\"one\"); } x * x }\n";

    const char* menu = "// script: rust\n"
                       "// menu: START\n"
                       "mod tic80;\n"
                       "use tic80::*;\n"
                       "#[unsafe(export_name = \"BOOT\")]\n"
                       "pub fn boot() {\n"
                       "    menuset(1, format!(\"SOUND {}\", \"VOLUME\"), \"LOW|HIGH\", 1, -1, true);\n"
                       "    menuset(2, \"OFF\", \"\", -1, 1, false);\n"
                       "    menuset(3, \"GONE\", \"\", -1, -1, true);\n"
                       "    menudel(3);\n"
                       "    menuclose();\n"
                       "    menuopen(1);\n"
                       "    trace!(if menuget(1) == 1 && menuget(0) == -1 { \"menu\" } else { \"none\" });\n"
                       "}\n"
                       "#[unsafe(export_name = \"TIC\")]\n"
                       "pub fn tic() {}\n";

    compileAndRun(tic, menu, "menu\n");
    checkMenu(tic);
    compileAndRun(tic, code, "one\n[1, 4, 9, 16] 2.72\ntext\nwidth\n");

    // for an export it compiles once more, and that module runs here as well
    const tic_script* rust = tic_get_script(tic);
    const s32 size = tic->cart.binary.size;
    static char output[16384];

    assert(ccompile_needed(&tic->cart, rust, true));
    assert(ccompile_run(&tic->cart, rust, true, output, sizeof output));
    assert(!ccompile_needed(&tic->cart, rust, true) && !ccompile_needed(&tic->cart, rust, false));
    assert(tic->cart.binary.size < size);
    run(tic, 2);
    assert(!*Error && strstr(Trace, "2.72"));

    // no folder of the PC in the module
    for(s32 i = 0; i + 8 < tic->cart.binary.size; i++)
        assert(memcmp(tic->cart.binary.data + i, "tic80-c-", 8) != 0);

    // Rust called from Lua, with a module of its own
    compileAndRun(tic,
                  "-- script: lua\n"
                  "local physics = require 'physics'\n"
                  "trace(physics.add(2, 3))\n"
                  "function TIC() end\n"
                  "-- @@@ file: physics.rs\n"
                  "mod more;\n"
                  "#[unsafe(no_mangle)]\n"
                  "pub extern \"C\" fn add(a: i32, b: i32) -> i32 { a + b + more::ONE }\n"
                  "-- @@@ file: more.rs\n"
                  "pub const ONE: i32 = 1;\n",
                  "6\n");

    // the vVPU
    compileAndRun(tic,
                  "// script: rust\n"
                  "mod tic80;\n"
                  "use tic80::*;\n"
                  "#[unsafe(export_name = \"BOOT\")]\n"
                  "pub fn boot() {\n"
                  "    let mut pos = Batch::from(&[0.0, 0.0, 10.0, 0.0, 0.0, 20.0], 2);\n"
                  "    let speed = Batch::vec(&[3.0, 4.0]);\n"
                  "    pos.madd(&speed, 0.5).wrap(&Batch::vec(&[11.0, 11.0]));\n"
                  "    trace!(format!(\"{:?}\", pos.to_vec()));\n"
                  "    pos += &speed;\n"
                  "    pos *= 2.0;\n"
                  "    trace!(format!(\"{:?} {} {}\", (&(&pos - &speed) / 2.0).to_vec(), pos.count(), pos.dim()));\n"
                  "    trace!(format!(\"{:?} {:?}\", speed.len().to_vec(), (-&speed).norm().to_vec()));\n"
                  "    trace!(format!(\"{:?} {:?}\", speed.dot(&speed).get(0, 0), speed.cross(&Batch::vec(&[1.0, 0.0])).to_vec()));\n"
                  "    let turn = Batch::from(&[0.0, 1.0, -1.0, 0.0], 2);\n"
                  "    trace!(format!(\"{:?} {:?}\", speed.mat(&turn).to_vec(), speed.clone().min(&Batch::vec(&[3.5])).to_vec()));\n"
                  "    let back = speed.rotate(std::f32::consts::PI);\n"
                  "    trace!(format!(\"{:.2} {:.2}\", back.get(0, 0), back.get(0, 1)));\n"
                  "    trace!(format!(\"{:.2}\", Batch::vec(&[1.0, 0.0]).rotate(0.5).gettheta().get(0, 0)));\n"
                  "}\n"
                  "#[unsafe(export_name = \"TIC\")]\n"
                  "pub fn tic() {}\n",
                  "[1.5, 2.0, 0.5, 2.0, 1.5, 0.0]\n"
                  "[3.0, 4.0, 2.0, 4.0, 3.0, 2.0] 3 2\n"
                  "[5.0] [-0.6, -0.8]\n"
                  "25.0 [-4.0]\n"
                  "[-4.0, 3.0] [3.0, 3.5]\n"
                  "-3.00 -4.00\n"
                  "0.50\n");

    assert(((tic_core*)tic)->vpu.ram[0] == 0); // all freed: USED is 0

    // a panic tells where, in the cart's lines, and stops the cart
    compileRust(tic,
                "// script: rust\n"
                "mod tic80;\n"
                "mod bad;\n"
                "#[unsafe(export_name = \"TIC\")]\n"
                "pub fn tic() { bad::go(&[1, 2]); tic80::trace!(\"past\"); }\n"
                "// @@@ file: bad.rs\n"
                "\n"
                "pub fn go(x: &[i32]) -> i32 { x[x.len() + 3] }\n");
    run(tic, 1);
    assert(strncmp(Error, "cart:8:", 7) == 0 && strstr(Error, "index is 5") && !*Trace);
    assert(tic_get_script(tic)->errorLine(tic, Error) == 8);

    // the end of the memory, too
    compileRust(tic,
                "// script: rust\n"
                "mod tic80;\n"
                "#[unsafe(export_name = \"TIC\")]\n"
                "pub fn tic() { let mut all = Vec::new(); loop { all.push(1u8); } }\n");
    run(tic, 1);
    assert(*Error && strstr(Trace, "out of memory"));

    // rustc's error names the cart's line, and no more than the error
    memset(&tic->cart, 0, sizeof tic->cart);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s",
             "// script: rust\n"
             "mod bad;\n"
             "// @@@ file: bad.rs\n"
             "\n"
             "fn a() { let x: i32 = \"a\"; }\n");
    assert(!ccompile_run(&tic->cart, tic_get_script(tic), false, output, sizeof output));

    if(strncmp(output, "cart:5:23: error[E0308]", 23) != 0 || strstr(output, "aborting"))
    {
        fprintf(stderr, "not the error expected:\n%s\n", output);
        assert(false);
    }

    assert(tic_get_script(tic)->errorLine(tic, output) == 5);

    // stopped halfway, the compiler and its folder go
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", code);
    CCompileJob* job = ccompile_begin(&tic->cart, tic_get_script(tic), true, output, sizeof output);
    assert(job);
    ccompile_cancel(job);

    puts("ccompile Rust ok");
}

// The carts of `new c` and `new rust` came with the module of their source.
static void testDemos(tic_mem* tic)
{
    static const char* const Names[] = {"c", "rust"};

    for(size_t i = 0; i < COUNT_OF(Names); i++)
    {
        const tic_script* script = scriptNamed(Names[i]);
        static u8 demo[TIC_BINARY_SIZE * 4];
        const s32 unpacked = tic_tool_unzip(demo, sizeof demo, script->demo.data, script->demo.size);
        assert(unpacked > 0);

        memset(&tic->cart, 0, sizeof tic->cart);
        tic_cart_load(&tic->cart, demo, unpacked);
        assert(!ccompile_needed(&tic->cart, script, true));

        run(tic, 2);
        assert(!*Error && !*Trace);
        assert(((tic_core*)tic)->clock.used > 0 && ((tic_core*)tic)->clock.budget == 59667);
    }

    puts("ccompile demos ok");
}

// The clock: the same frame, too long for it, costs about the same frames in
// Lua, C and Rust.
static void testClock(tic_mem* tic)
{
    static const struct
    {
        CLanguage language;
        const char* code;
    } Carts[] = {
        {CLanguage_None,
         "-- script: lua\n"
         "-- clock: 0.358\n"
         "n = 0\n"
         "function TIC()\n"
         "  n = n + 1\n"
         "  if n == 1 then local s = 1 for i = 1, 20000 do s = (s * 3 ~ i) & 0xffffff end poke(0, s & 255) end\n"
         "end\n"},
        {CLanguage_C,
         "// script: c\n"
         "// clock: 0.358\n"
         "#include \"tic80.h\"\n"
         "int n;\n"
         "WASM_EXPORT(\"TIC\") void TIC(void)\n"
         "{\n"
         "    if(++n > 1) return;\n"
         "    int s = 1;\n"
         "    for(int i = 1; i <= 20000; i++) s = (s * 3 ^ i) & 0xffffff;\n"
         "    poke(0, s & 255, 8);\n"
         "}\n"},
        {CLanguage_Rust,
         "// script: rust\n"
         "// clock: 0.358\n"
         "mod tic80;\n"
         "static mut N: i32 = 0;\n"
         "#[unsafe(export_name = \"TIC\")]\n"
         "pub fn tic() {\n"
         "    unsafe { N += 1; if N > 1 { return; } }\n"
         "    let mut s = 1;\n"
         "    for i in 1..=20000 { s = (s * 3 ^ i) & 0xffffff; }\n"
         "    unsafe { tic80::poke(0, (s & 255) as u8); }\n"
         "}\n"},
    };

    const tic_core* core = (tic_core*)tic;
    u64 lua = 0;

    for(size_t i = 0; i < COUNT_OF(Carts); i++)
    {
        if(Carts[i].language != CLanguage_None && !ccompile_available(Carts[i].language))
            continue;

        memset(&tic->cart, 0, sizeof tic->cart);
        snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "%s", Carts[i].code);

        static char output[16384];

        if(Carts[i].language != CLanguage_None && !ccompile_run(&tic->cart, tic_get_script(tic), false, output, sizeof output))
        {
            fprintf(stderr, "compile failed:\n%s\n", output);
            assert(false);
        }

        run(tic, 40);
        assert(!*Error && !*Trace && core->clock.budget == 5967);

        const u64 skipped = core->clock.skipped;

        if(i == 0)
            lua = skipped;

        assert(skipped >= 6 && skipped <= lua + 6 && skipped + 6 >= lua);
        printf("ccompile clock %s ok (%u frames skipped)\n", tic_get_script(tic)->name, (unsigned)skipped);
    }
}

int main(void)
{
    // The compilers an Android app has inside, made for this PC by
    // build/android-sokol/compilers.sh: everything below runs with them.
    const char* bundle = getenv("TIC80_BUNDLE");

    if(bundle && *bundle)
    {
        ccompile_bundle(bundle, getenv("TIC80_BUNDLE_HOME"));
        assert(ccompile_available(CLanguage_C) && ccompile_available(CLanguage_Rust));
    }

    const tic_script* c = scriptNamed("c");
    assert(c);

    testSources(c);
    testCheck();
    testHash();

    const tic_script* rust = scriptNamed("rust");
    assert(rust);
    testRustCheck(rust);

    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

#if !defined(_WIN32)
    if(!bundle || !*bundle)
    {
        testSilent(tic, "kill -KILL $$", "the compiler was stopped (signal 9)");
        testSilent(tic, "echo said; kill -KILL $$", "said\nthe compiler was stopped (signal 9)");
        testSilent(tic, "exit 3", "the compiler failed (code 3)");
        puts("ccompile silent ok");
    }
#endif

    testCompile(tic);
    testRust(tic);
    testClock(tic);
    testDemos(tic);

    tic_core_close(tic);
    puts("ccompile tests passed");
    return 0;
}
