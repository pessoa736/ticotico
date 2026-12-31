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

#include "helptext.h"

const HelpNewsRow HelpNews[] = {
    {NULL, true, false, "The wiki in here", "`wiki` opens it, with a search. ALT+H in the code: what a name is."},
    {NULL, false, false, "Vectors turn", "`a:rotate(angle)` turns them, and `a:gettheta()` is their angle."},
    {NULL, false, false, "Vectors in the box", "In C, Rust and Rhai too, the editor offers what a vector has."},

    {"2026.12.31", true, false, "Help in short pages", "`help files`, `help git`, `help c`... GUIDES in the menu has them all."},

    {"2026.12.30", true, false, "A game's own menu", "`menuset` makes its items, with values, while it runs."},
#if defined(TIC_BUILD_WITH_RHAI)
    {NULL, false, false, "Rhai", "`new rhai` starts a cart in this small language, made in Rust."},
#endif
    {NULL, false, false, "A cart as a folder", "`project game` keeps it in text files, for any editor and git."},
    {NULL, false, true, "NO to a reload", "The answer keeps the changes you had not saved."},
    {NULL, false, false, "install typescript", "The console downloads what checks the types of a TypeScript cart."},
    {NULL, false, false, "The fields of each object", "After a dot, the code editor offers what that object has."},
    {NULL, false, false, "Your language's library", "`math.` and the others are in the box too, with parameters."},
    {NULL, false, false, "More kinds of warnings", "`-- check: undefined=error, nil=off` chooses each of them."},
    {NULL, false, false, "SHIFT, CTRL and ALT with one hand", "On a phone, a tap turns each on, and another turns it off."},
    {NULL, false, true, "The Lua checker answers", "LuaLS said nothing of the first cart, and now knows the API."},
    {NULL, false, false, "Memory next to the clock", "F10 in a game: how full RAM, VRAM and the vectors' RAM are."},
    {NULL, false, false, "A clock for C, Rust and WASM", "`// clock: 3.58` now counts their cycles too."},
    {NULL, false, false, "news", "This list. `news all` has the versions before."},
    {NULL, false, false, "Rust", "`new rust` starts a cart. It needs rustc on the computer."},
    {NULL, false, true, "Vectors without the error", "A few of them a frame no longer fill the vVPU RAM."},
    {NULL, false, true, "The background on Android", "It has Ticotico's color around the picture."},
    {NULL, false, true, "Linux with zlib-ng", "A crash it could cause, as on CachyOS."},

    {"2026.12.26", true, false, "Safety copies", "Work not saved comes back. `backup` lists the last saves."},
    {NULL, false, false, "Animation preview", "P in the sprite editor plays the next sprites."},
    {NULL, false, false, "Export with this player", "An exported game runs all that runs here."},
    {NULL, false, false, "Find and replace", "CTRL+H in the code. ALT+D goes to where a name is made."},
    {NULL, false, false, "Git in the studio", "ALT+7: commit, push and pull a cart."},
};

const s32 HelpNewsCount = COUNT_OF(HelpNews);

// The pages are paragraphs of one line, which the console wraps at its 40
// columns. A line that starts with two spaces is code and keeps its own: 39
// columns at most, or it wraps too.
static const char Page_files[] =
    "A cart can hold several files. A comment line starts each one:\n"
    "\n"
    "  -- @@@ file: enemy.lua\n"
    "\n"
    "with the comment mark of the language of the file before it. The "
    "text before the first such line is the main file: only it has TIC,"
    " BOOT, SCN, BDR and MENU.\n"
    "\n"
    "require \"enemy\" gives the file named enemy. In the main file's "
    "language it is a module, as in plain Lua or JS. In another one "
    "(.js .ts .lua .wasm .fnl .moon .yue .rhai) it is an object whose "
    "functions call the file's own, in a VM of its own. Numbers, "
    "booleans and strings cross; tables and objects don't. Each of C, "
    "Rust and Rhai has its own way: `help c`, `help rust`, `help rhai`.\n"
    "\n"
    "A file without a version line runs on the main file's version; \"--"
    " lua: 5.5\" on its own first lines picks Lua 5.5 for it. Errors "
    "name the line of the cart, whatever the file.\n"
    "\n"
    "Data files (.txt .json .csv) are read, not run. In Lua, io reads "
    "the cart's own files and nothing else:\n"
    "\n"
    "  for l in io.lines(\"map.csv\") do end\n"
    "  local f = io.open(\"map.csv\")\n"
    "  f:read(\"a\") f:close()\n"
    "\n"
    "read takes \"l\" \"L\" \"n\" \"a\" or a count, and there are seek and "
    "lines. They are read-only. os has time, clock, date and difftime "
    "only. In JS and TypeScript, readFile(\"map.csv\") gives the text, "
    "and in Rhai read_file(\"map.csv\").\n"
    "\n"
    "The card screen (ALT+6) shows the cart as a memory card: every "
    "file takes 1 KB blocks of its 64 (512 in PRO). INS makes a file "
    "and SHIFT+INS a data one, F2 renames, CTRL+D copies, DEL deletes "
    "and ENTER opens.\n"
    "\n"
    "The code editor shows one file at a time: CTRL+PGUP and CTRL+PGDN "
    "step through them, and ALL FILES in its menu shows the whole code.\n"
    "\n"
    "export html, win and mac join the files into one script when they "
    "are all Lua 5.3 or all JS, so official players run them.";

static const char Page_project[] =
    "`project game` puts the cart in a folder, game/, to edit it in "
    "other programs too: main.lua, one file for each other one, and the"
    " pictures and sounds as text in assets/.\n"
    "\n"
    "It is the open cart from then on. CTRL+S writes the files that "
    "changed, and what another program writes shows up here in a "
    "second.\n"
    "\n"
    "`project game`, `load game` or the folder's name after ticotico "
    "opens it again. `save game` makes one .tico of it.\n"
    "\n"
    "git works in the folder as in any other. A merge with conflicts "
    "has to be finished before the cart reads it.";

static const char Page_editor[] =
    "While typing, a small box under the caret offers names: the cart's"
    " own, also from its other files, the language's words and library,"
    " and the API with its parameters. After a dot it has what that "
    "object has.\n"
    "\n"
    "It opens after two letters or a dot, or with CTRL+SPACE. UP and "
    "DOWN choose, TAB or ENTER take the name, and ESC closes. ENTER "
    "breaks the line when the word is a name already. EDITOR > SUGGEST "
    "turns it off.\n"
    "\n"
    "CTRL+H finds and replaces. ALT+D goes to where a name is made, in "
    "any file of the cart, and again it goes back.\n"
    "\n"
    "Type names have a color of their own, light cyan (11) unless "
    "CODE_THEME has \"TYPE\". In TypeScript, C and Rust they are the "
    "built-in types and those the cart declares. In Lua and JS they "
    "come from comments, as LuaLS and JSDoc read them:\n"
    "\n"
    "  ---@class Enemy\n"
    "  ---@field hp number\n"
    "  ---@param e Enemy\n"
    "  /** @type {number|Foo} */\n"
    "\n"
    "The box reads the same comments. `help check` has the errors shown"
    " while you type, and `help hotkeys` all the keys.";

static const char Page_check[] =
    "The editor checks a TypeScript or a Lua cart after a pause in the "
    "typing. A line with a problem has a red bar beside it, and the "
    "message shows while the caret is on it. EDITOR > CHECK turns it "
    "off.\n"
    "\n"
    "TypeScript is checked by its own compiler, which is not part of "
    "Ticotico: type `install typescript` once, and it is downloaded. Or"
    " set TIC80_TYPESCRIPT to a typescript.js of yours.\n"
    "\n"
    "Lua is checked by LuaLS, the Lua language server, which is not "
    "part of Ticotico either. Unpack its release in the Ticotico folder"
    " as luals/ (luals/bin/lua-language-server), or set TIC80_LUALS to "
    "the program, or have it on the PATH. The first check takes a few "
    "seconds.\n"
    "\n"
    "Without them nothing is checked. A comment among the first ten "
    "lines sets the level of each kind of alert to error, warn or off:\n"
    "\n"
    "  // check: unused=warn, null=off\n"
    "\n"
    "- undefined: a name that nothing makes\n"
    "- fields: a field that the value does not have\n"
    "- nil or null: a value that can be nothing\n"
    "- types (Lua): a value of another type\n"
    "- implicit-any (TypeScript): a value with no type\n"
    "- unused and unreachable, which start off\n"
    "- returns and fallthrough (TypeScript), which start off too\n"
    "\n"
    "strict=off turns the compiler's strict mode off. The API's own "
    "functions have types: print, spr, btn...";

static const char Page_git[] =
    "The git screen (ALT+7, not on the web or the consoles) keeps the "
    "cart's versions in a repository. This line links the cart to it; "
    "the screen asks for the address and writes it:\n"
    "\n"
    "  -- repo: https://github.com/you/game\n"
    "\n"
    "In the repository the cart is text: each code file, the tiles, the"
    " map, the sounds. The module of a C or Rust cart stays out: a PC "
    "compiles it again.\n"
    "\n"
    "COMMIT keeps a version with a message, PUSH sends the commits, and"
    " PULL brings what is there and joins it with yours. What changed "
    "on both sides goes to CONFLICTS, where you KEEP one of the two. "
    "HISTORY opens an older version. COMMIT and PULL also save the "
    "cart, once it has a name; CTRL+S saves it without a commit.\n"
    "\n"
    "BRANCHES has the lines of versions. NEW starts one where you are, "
    "to try something in it. SWITCH goes to another, and its cart comes"
    " in place of this one. MERGE joins its commits to the branch in "
    "use. DELETE takes one out of this device, and out of the server "
    "the second time. COMMIT, PULL and PUSH are for the branch in use, "
    "which is the one the site opens the repository with until you "
    "choose another.\n"
    "\n"
    "To send, and for a private repository, the server asks who you "
    "are. On GitHub the screen shows a code: type it on the page it "
    "opens, here or on another device. It asks to write to public "
    "repositories only, unless the cart's is private. For another "
    "server, or with TOKEN, make a token on its site, with write access"
    " to the contents of that repository only, and paste it.\n"
    "\n"
    "LOGIN, beside PUSH, changes it or signs out; to take the "
    "permission back, see Settings, Applications on GitHub. The name, "
    "the email and the logins are in .local/git.txt in the Ticotico "
    "folder, as plain text. They never go in the cart.";

static const char Page_c[] =
    "`new c` starts a cart in C (// script: c, and .c and .h files). It"
    " is compiled to WASM by the clang of the PC when the cart runs and"
    " its C changed. It needs clang with the wasm32 target and wasm-ld;"
    " TIC80_CLANG names another one.\n"
    "\n"
    "The compiled module goes in the cart, so it also runs where there "
    "is no clang.\n"
    "\n"
    "#include takes tic80.h, the cart's .h files and headers like "
    "stdint.h, and nothing else. tic80.h has the API and a few "
    "functions of the C library: mem*, strlen, itoa10, sinf, cosf and "
    "atan2f.\n"
    "\n"
    "export joins a C cart into a wasm cart that official players run.";

static const char Page_rust[] =
    "`new rust` starts a cart in Rust (// script: rust, and .rs files)."
    " It is compiled to WASM by the rustc of the PC, without cargo. It "
    "needs https://rustup.rs and the WASM target; TIC80_RUSTC names "
    "another rustc.\n"
    "\n"
    "  rustup target add\n"
    "    wasm32-unknown-unknown\n"
    "\n"
    "The compiled module goes in the cart, so it also runs where there "
    "is no rustc.\n"
    "\n"
    "The main file has these two lines, which bring the API:\n"
    "\n"
    "  mod tic80;\n"
    "  use tic80::*;\n"
    "\n"
    "mod enemy; takes enemy.rs, where this one brings it:\n"
    "\n"
    "  use crate::{print, tic80::*};\n"
    "\n"
    "Vec, String and format! have about 140 KB for them. A panic shows "
    "its message and its line. A cart can't use include!, env! or asm!.\n"
    "\n"
    "export compiles it smaller, into a wasm cart that official players"
    " run.";

static const char Page_rhai[] =
    "`new rhai` starts a cart in Rhai (// script: rhai, and .rhai "
    "files), a small language made in Rust, with C's looks. It needs no"
    " compiler.\n"
    "\n"
    "  let hits = [];\n"
    "  fn TIC() {\n"
    "    if btnp(4) { hits.push(#{x: 9}); }\n"
    "    print(`${hits.len()} hits`);\n"
    "  }\n"
    "\n"
    "A function sees the cart's variables. This takes enemy.rhai, or a "
    "file in another language, and calls its function:\n"
    "\n"
    "  import \"enemy\" as enemy;\n"
    "  enemy::hit(2);\n"
    "\n"
    "read_file(\"map.csv\") gives the text of a data file.\n"
    "\n"
    "The programs for Windows, Linux and macOS have it. The web player "
    "and the Android app don't, so `export html` refuses a cart with "
    "Rhai.";

static const char Page_clock[] =
    "With this line, a cart runs on a clock like those of the consoles "
    "of the time:\n"
    "\n"
    "  -- clock: 3.58\n"
    "\n"
    "`new` writes it. Take it out and the cart runs as fast as the "
    "computer lets it.\n"
    "\n"
    "Each frame has 59667 cycles, and an instruction of the language's "
    "machine is one. A frame that spends more makes the next ones skip "
    "TIC, and the game slows down. Nothing stops and there is no error."
    " BOOT and the loading don't count.\n"
    "\n"
    "The vVPU has a clock of its own, 10.7 MHz: 178333 cycles a frame, "
    "and a number of a vector is one.\n"
    "\n"
    "F10 in a game shows how much of them it spends, and how full its "
    "memory is. Over 100% means skipped frames.\n"
    "\n"
    "Lua, Fennel, MoonScript, YueScript, JS, TypeScript, C, Rust, WASM "
    "and Rhai count. In the others the line is ignored, and the console"
    " says so.";

static const char Page_vpu[] =
    "The vVPU works on batches of vectors in C: count vectors of dim "
    "floats. A vector is a batch of one, and a matrix a batch whose "
    "vectors are its rows. In Lua:\n"
    "\n"
    "  local a = vec(1, 2)\n"
    "  local m = vec{{0, 1}, {-1, 0}}\n"
    "  -- 1000 of them at 120,68\n"
    "  local p = vec.batch(1000, 2, 120, 68)\n"
    "  a + b, a - b, a * 2, a / b, -a\n"
    "  a == b, #a, a.x, a[2], p[i]\n"
    "  p:madd(v, dt) p:lerp(to, t)\n"
    "  p:wrap(240, 136) p:clamp(0, 9)\n"
    "  a:dot(b) a:len() a:dist(b) a:norm()\n"
    "  a:cross(b) a:mat(m) a:min(b)\n"
    "  a:max(b) a:floor() a:copy()\n"
    "  a:unpack() a:rotate(t) a:gettheta()\n"
    "\n"
    "len is the magnitude. rotate turns 2D vectors around 0, 0 and "
    "gives new ones, and gettheta is their angle. Both are in radians, "
    "0 along x and clockwise on the screen.\n"
    "\n"
    "The draw and map functions take a vector where they take x, y, and"
    " a batch draws at each of its vectors:\n"
    "\n"
    "  spr(1, p) line(a, b, 12)\n"
    "  circ(vec(120, 68), 8, 2)\n"
    "  pix(stars, 12)\n"
    "\n"
    "In JS and TypeScript it is Vec, with methods for operators, and "
    "a.data is a Float32Array over it:\n"
    "\n"
    "  new Vec(1, 2)\n"
    "  new Vec([[0, 1], [-1, 0]])\n"
    "  Vec.batch(1000, 2, 120, 68)\n"
    "  a.add(b).mul(2) a.get(i) a.set(i, v)\n"
    "  p.madd(v, dt).wrap(240, 136)\n"
    "  a.x a.count a.dim a.data\n"
    "\n"
    "In Rhai it has Lua's operators and methods, and a[0] is the first:\n"
    "\n"
    "  vec(1, 2) vec([[0, 1], [-1, 0]])\n"
    "  vec::batch(1000, 2, 120, 68)\n"
    "\n"
    "In C (tic80.h), a Vec names a batch outside the cart's memory:\n"
    "\n"
    "  Vec p = vec_new(1000, 2);\n"
    "  vec_write(p, floats);\n"
    "  vec_madd(p, v, dt);\n"
    "  vec_op(VEC_ADD, p, p, v);\n"
    "  vec_get(p, i, j);\n"
    "  vec_length(len, p);\n"
    "  vec_rotate(p, p, angle);\n"
    "  vec_gettheta(t, p);\n"
    "  vec_read(p, floats);\n"
    "  vec_free(p);\n"
    "\n"
    "In Rust (tic80.rs) a Batch frees itself:\n"
    "\n"
    "  let p = Batch::new(1000, 2);\n"
    "  p.write(&floats);\n"
    "  p.madd(&v, dt).wrap(&size);\n"
    "  let q = &(&p + &v) * 2.0;\n"
    "  p.get(i, j) p.set(i, j, x) p.len()\n"
    "  p.dot(&v) p.to_vec()\n"
    "  p.rotate(angle) p.gettheta()\n"
    "\n"
    "Batches live in 64KB of their own. When they are full, a new one "
    "is an error. With a clock line the vVPU has a clock too: `help "
    "clock`. The other languages drive it by poke: `help vpuregs`.";

static const char Page_vpuregs[] =
    "Any language can drive the vVPU by poke, through its registers at "
    "0x18000 (bytes, little endian). Its 64KB go up to 0x27FFF, and "
    "peek, poke and memcpy reach them.\n"
    "\n"
    "  +12 STATUS  +13 CMD   +14 WHAT\n"
    "  +15 OP      +16 DST   +18 A\n"
    "  +20 B       +22 I     +24 J\n"
    "  +28 VALUE\n"
    "\n"
    "DST, A, B, I and J have 16 bits. VALUE has 32, 16.16: a number "
    "times 65536. Set them, then poke CMD:\n"
    "\n"
    "  1 NEW   DST = I vectors of J\n"
    "  2 FREE  DST\n"
    "  3 GET   VALUE = DST[I][J]\n"
    "  4 SET   DST[I][J] = VALUE\n"
    "  5 RUN   what WHAT says\n"
    "\n"
    "RUN puts in DST, from A and B:\n"
    "\n"
    "  0 A op B      1 A op VALUE\n"
    "  2 madd        3 lerp, by VALUE\n"
    "  4 wrap        5 clamp A B\n"
    "  6 floor       7 normalize\n"
    "  8 length      9 dot\n"
    "  10 distance   11 cross\n"
    "  12 matrix     13 rotate by VALUE\n"
    "  14 theta\n"
    "\n"
    "OP is 0 add, 1 sub, 2 mul, 3 div, 4 min or 5 max. STATUS is 0 ok, "
    "1 no batch, 2 shapes, 3 full, 4 index or 5 unknown.";

const HelpPage HelpPages[HELP_PAGES] =
    {
#define HELP_PAGE(name, label, about) {#name, label, about, Page_##name},
        HELP_PAGE_LIST(HELP_PAGE)
#undef HELP_PAGE
};

const HelpKey HelpKeys[HELP_KEYS] =
    {
        {1, "A"},
        {2, "B"},
        {3, "C"},
        {4, "D"},
        {5, "E"},
        {6, "F"},
        {7, "G"},
        {8, "H"},
        {9, "I"},
        {10, "J"},
        {11, "K"},
        {12, "L"},
        {13, "M"},
        {14, "N"},
        {15, "O"},
        {16, "P"},
        {17, "Q"},
        {18, "R"},
        {19, "S"},
        {20, "T"},
        {21, "U"},
        {22, "V"},
        {23, "W"},
        {24, "X"},
        {25, "Y"},
        {26, "Z"},
        {27, "0"},
        {28, "1"},
        {29, "2"},
        {30, "3"},
        {31, "4"},
        {32, "5"},
        {33, "6"},
        {34, "7"},
        {35, "8"},
        {36, "9"},
        {37, "MINUS"},
        {38, "EQUALS"},
        {39, "LEFTBRACKET"},
        {40, "RIGHTBRACKT"},
        {41, "BACKSLASH"},
        {42, "SEMICOLON"},
        {43, "APOSTROPHE"},
        {44, "GRAVE"},
        {45, "COMMA"},
        {46, "PERIOD"},
        {47, "SLASH"},
        {48, "SPACE"},
        {49, "TAB"},
        {50, "RETURN"},
        {51, "BACKSPACE"},
        {52, "DELETE"},
        {53, "INSERT"},
        {54, "PAGEUP"},
        {55, "PAGEDOWN"},
        {56, "HOME"},
        {57, "END"},
        {58, "UP"},
        {59, "DOWN"},
        {60, "LEFT"},
        {61, "RIGHT"},
        {62, "CAPSLOCK"},
        {63, "CTRL"},
        {64, "SHIFT"},
        {65, "ALT"},
        {66, "ESC"},
        {67, "F1"},
        {68, "F2"},
        {69, "F3"},
        {70, "F4"},
        {71, "F5"},
        {72, "F6"},
        {73, "F7"},
        {74, "F8"},
        {75, "F9"},
        {76, "F10"},
        {77, "F11"},
        {78, "F12"},
        {79, "NUM0"},
        {80, "NUM1"},
        {81, "NUM2"},
        {82, "NUM3"},
        {83, "NUM4"},
        {84, "NUM5"},
        {85, "NUM6"},
        {86, "NUM7"},
        {87, "NUM8"},
        {88, "NUM9"},
        {89, "NUMPLUS"},
        {90, "NUMMINUS"},
        {91, "NUMMULTIPLY"},
        {92, "NUMDIVIDE"},
        {93, "NUMENTER"},
        {94, "NUMPERIOD"},
};
