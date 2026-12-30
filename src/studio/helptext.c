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
    {NULL, true, false, "A game's own menu", "`menuset` makes its items, with values, while it runs."},
#if defined(TIC_BUILD_WITH_RHAI)
    {NULL, false, false, "Rhai", "`new rhai` starts a cart in this small language, made in Rust."},
#endif
    {NULL, false, false, "Vectors turn", "`a:rotate(angle)` turns them, and `a:gettheta()` is their angle."},
    {NULL, false, false, "Vectors in the box", "In C, Rust and Rhai too, the editor offers what a vector has."},

    {"2026.12.30", true, false, "A cart as a folder", "`project game` keeps it in text files, for any editor and git."},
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

const char HelpFiles[] =
    "A cart can hold several files. A comment line starts each one:\n"
    "\n"
    "  -- @@@ file: enemy.lua\n"
    "\n"
    "with the comment mark of the language of the file before it.\n"
    "The text before the first such line is the main file: only it\n"
    "has TIC, BOOT, SCN, BDR and MENU.\n"
    "\n"
    "require \"enemy\" gives the file named enemy:\n"
    "- in the main file's language, a module, as in plain Lua or JS;\n"
    "- in another one (.js .ts .lua .wasm .fnl .moon .yue), an object\n"
    "  whose functions call the file's globals, in its own VM.\n"
    "  Numbers, booleans and strings cross; tables and objects don't.\n"
    "\n"
    "A file without a version line runs on the main file's version;\n"
    "\"-- lua: 5.5\" on its own first lines picks Lua 5.5 for it.\n"
    "Errors name the line of the cart, whatever the file.\n"
    "\n"
    "export html, win and mac join the files into one script when\n"
    "they are all Lua 5.3 or all JS, so official players run them.\n"
    "\n"
    "The card screen (the memory card on the bar, ALT+6) shows the\n"
    "cart as a memory card: every file takes 1 KB blocks of its 64\n"
    "(512 in PRO). It makes (INS, SHIFT+INS for .txt .json .csv\n"
    "data), renames (F2), copies (CTRL+D), deletes (DEL) and opens\n"
    "(ENTER) files. Data files are read, not run.\n"
    "\n"
    "In Lua, io reads the cart's own files and nothing else:\n"
    "\n"
    "  for line in io.lines(\"levels.txt\") do ... end\n"
    "  local f = io.open(\"map.csv\") f:read(\"a\") f:close()\n"
    "\n"
    "read takes \"l\" \"L\" \"n\" \"a\" or a count; seek and lines too.\n"
    "They are read-only. os has time, clock, date and difftime only.\n"
    "In JS and TypeScript, readFile(\"levels.txt\") gives the text,\n"
    "and in Rhai read_file(\"levels.txt\").\n"
    "\n"
    "C (// script: c, and .c and .h files) is compiled to WASM by\n"
    "the clang of the PC when the cart runs and its C changed: it\n"
    "needs clang with the wasm32 target and wasm-ld (TIC80_CLANG\n"
    "names another). The module goes in the cart, so it runs where\n"
    "there is no clang. #include takes tic80.h, the cart's .h files\n"
    "and stdint.h-like headers only. tic80.h has the API and a few\n"
    "C library functions: mem*, strlen, itoa10, sinf, cosf, atan2f.\n"
    "export joins a C cart into a wasm cart official players run.\n"
    "\n"
    "Rust (// script: rust, and .rs files) is the same with rustc and\n"
    "no cargo: it needs rustup.rs and its WASM target (rustup target\n"
    "add wasm32-unknown-unknown); TIC80_RUSTC names another rustc.\n"
    "The main file has mod tic80; use tic80::*; and the API, and\n"
    "mod enemy; takes enemy.rs, where use crate::{print, tic80::*};\n"
    "gives the API. Vec, String and format! have about 140 KB for\n"
    "them. A panic shows its message and its line. A cart\n"
    "can't use include!, env! or asm!. export compiles it smaller.\n"
    "\n"
    "Rhai (// script: rhai, and .rhai files) is a small language made\n"
    "for games to embed, with C's looks: let, fn, loops, closures,\n"
    "`text ${value}`, lists [1, 2] and objects #{ x: 1 }. A function\n"
    "sees the cart's variables. import \"enemy\" as enemy; takes\n"
    "enemy.rhai, or a file in another language, and enemy::hit(2)\n"
    "calls it. Not every build has it: new rhai tells.\n"
    "\n"
    "The code editor shows one file at a time: CTRL+PGUP/PGDN step\n"
    "through them, and ALL FILES in its menu shows the whole code.\n"
    "\n"
    "While typing, a small box under the caret offers names: the\n"
    "cart's own (also from its other files), the language's words\n"
    "and the API with its parameters. It opens after two letters or\n"
    "a dot, or with CTRL+SPACE; UP/DOWN choose, TAB or ENTER take\n"
    "the name (ENTER breaks the line when the word is a name\n"
    "already), ESC closes. EDITOR > SUGGEST turns it off.\n"
    "\n"
    "Type names are drawn in the TYPE colour of the theme, light\n"
    "cyan (11) unless CODE_THEME has \"TYPE\". In TypeScript they\n"
    "are the built-in types and those the cart declares (class,\n"
    "interface, type, enum); in C the built-in types and the\n"
    "struct, enum and typedef names; in Rust the names in CamelCase\n"
    "and the built-in types. In Lua and JS they come from\n"
    "annotations in comments, as LuaLS and JSDoc read them:\n"
    "\n"
    "  ---@class Enemy\n"
    "  ---@field hp number\n"
    "  ---@param e Enemy\n"
    "  /** @type {number|Foo} */\n"
    "\n"
    "In a TypeScript cart the editor also checks the types, on a\n"
    "thread of its own, after a pause in the typing. A line with a\n"
    "problem has a red bar in the gutter, and the message shows in\n"
    "the status bar while the caret is on it. The checker is the\n"
    "TypeScript compiler, which is not part of Ticotico: type\n"
    "`install typescript` once, and it is downloaded. Or set\n"
    "TIC80_TYPESCRIPT to a typescript.js of yours. Without it\n"
    "nothing is checked. EDITOR > CHECK turns it off.\n"
    "\n"
    "The cart sets the level of each kind of alert in a comment\n"
    "among the first ten lines, as an eslint config would:\n"
    "\n"
    "  // check: unused=warn, implicit-any=off, null=off\n"
    "\n"
    "Each takes error, warn or off:\n"
    "- undefined: a name that nothing makes;\n"
    "- fields: a field that the value does not have;\n"
    "- nil or null: a value that can be nothing;\n"
    "- types (Lua): a value of another type;\n"
    "- implicit-any (TypeScript): a value with no type;\n"
    "- unused, unreachable, and in TypeScript returns and\n"
    "  fallthrough, which start off.\n"
    "strict=off turns the compiler's strict mode off. The API's own\n"
    "functions are typed, print, spr, btn...\n"
    "\n"
    "A Lua cart is checked the same way by LuaLS, the Lua language\n"
    "server, which is not part of Ticotico either: unpack its release\n"
    "in the Ticotico folder as luals/ (luals/bin/lua-language-server),\n"
    "or set TIC80_LUALS to the program, or have lua-language-server\n"
    "on the PATH. Its errors and warnings show as above, the first\n"
    "check takes a few seconds while it reads the cart, and the\n"
    "\"-- check: unused=warn\" line shows its unused-name hints.\n"
    "\n"
    "project game puts the cart in a folder, game/, to edit it in\n"
    "other programs too: main.lua, one file for each other one and\n"
    "the pictures and sounds as text in assets/. It is the open cart\n"
    "from then on: CTRL+S writes the files that changed, and what\n"
    "another program writes shows up here in a second. The same\n"
    "command, load game or the folder's name after ticotico opens\n"
    "it again, and save game makes one .tico of it. git works in\n"
    "the folder as in any other; a merge with conflicts has to be\n"
    "finished before the cart reads it.\n"
    "\n"
    "The git screen (ALT+7, not on the web or the consoles) keeps\n"
    "the cart's versions in a repository. The line\n"
    "\n"
    "  -- repo: https://github.com/you/game\n"
    "\n"
    "links the cart to it; the screen asks for the address and\n"
    "writes the line. In the repository the cart is text: each code\n"
    "file, the tiles, the map, the sounds. COMMIT keeps a version\n"
    "with a message, PUSH sends the commits, PULL brings what is\n"
    "there and joins it with yours. What changed on both sides goes\n"
    "to CONFLICTS, where you KEEP one of the two. HISTORY opens an\n"
    "older version. COMMIT and PULL also save the cart, once it has\n"
    "a name; CTRL+S saves it without a commit. The module of a C\n"
    "cart stays out: a PC compiles it again.\n"
    "\n"
    "BRANCHES has the lines of versions of the cart. NEW starts one\n"
    "where you are, to try something in it. SWITCH goes to another,\n"
    "and its cart comes in place of this one. MERGE joins its commits\n"
    "to the branch in use, as a PULL does. DELETE takes one out of\n"
    "this device, and out of the server the second time. COMMIT, PULL\n"
    "and PUSH are for the branch in use, which is the one the site\n"
    "opens the repository with until you choose another.\n"
    "\n"
    "To send, and for a private repository, the server asks who you\n"
    "are. On GitHub the screen shows a code: type it on the page it\n"
    "opens, here or on another device, and what waited goes on by\n"
    "itself. It asks to write to public repositories only, unless\n"
    "the cart's is private. For another server, or with TOKEN, make\n"
    "a token on its site, with write access to the contents of that\n"
    "repository only, and paste it. LOGIN, beside PUSH, is to change\n"
    "it or to sign out; to take the permission back, see Settings,\n"
    "Applications on GitHub. The name, the email and the logins are\n"
    "in .local/git.txt in the Ticotico folder, as plain text; they\n"
    "never go in the cart.\n"
    "\n"
    "\"git clone\", \"git commit\", \"git pull\", \"git push\",\n"
    "\"git branch\", \"git switch\" and \"git merge\" do it from the\n"
    "console.";

const char HelpVpu[] =
    "The vVPU works on batches of vectors in C: count vectors of\n"
    "dim floats. A vector is a batch of one, a matrix a batch whose\n"
    "vectors are its rows. In Lua:\n"
    "\n"
    "  local a = vec(1, 2)          -- a vector\n"
    "  local m = vec{{0, 1}, {-1, 0}} -- from a table\n"
    "  local p = vec.batch(1000, 2, 120, 68) -- 1000 at 120,68\n"
    "  a + b, a - b, a * 2, a / b, -a, a == b, #a, a.x, a[2], b[i]\n"
    "  p:madd(v, dt) p:lerp(to, t) p:wrap(240, 136) p:clamp(0, 9)\n"
    "  a:dot(b) a:len() a:dist(b) a:norm() a:cross(b) a:mat(m)\n"
    "  a:rotate(angle) a:gettheta() a:min(b) a:max(b) a:floor()\n"
    "  a:copy() a:unpack()\n"
    "\n"
    "len is the magnitude. rotate turns 2D vectors around 0, 0 and\n"
    "gives new ones; gettheta is their angle. Both are in radians, 0\n"
    "along x and clockwise on the screen.\n"
    "\n"
    "In JS and TypeScript, new Vec(1, 2), new Vec([[0, 1], [-1, 0]])\n"
    "and Vec.batch(1000, 2, 120, 68), with methods for operators:\n"
    "a.add(b).mul(2), p.madd(v, dt).wrap(240, 136), a.get(i), a.set(\n"
    "i, v), a.x, a.count, a.dim, and a.data, a Float32Array over it.\n"
    "\n"
    "The draw and map functions take a vector where they take x, y:\n"
    "  spr(1, p) line(a, b, 12) circ(vec(120, 68), 8, 2)\n"
    "and a batch draws at each of its vectors: pix(stars, 12).\n"
    "\n"
    "In C (tic80.h), a Vec names a batch outside the cart's memory:\n"
    "  Vec p = vec_new(1000, 2); vec_write(p, floats);\n"
    "  vec_madd(p, v, dt); vec_op(VEC_ADD, p, p, v); vec_get(p, i, j)\n"
    "  vec_length(len, p); vec_rotate(p, p, angle); vec_gettheta(t, p)\n"
    "  vec_read(p, floats); vec_free(p);\n"
    "\n"
    "In Rust (tic80.rs) a Batch frees itself:\n"
    "  let p = Batch::new(1000, 2); p.write(&floats);\n"
    "  p.madd(&v, dt).wrap(&size); let q = &(&p + &v) * 2.0;\n"
    "  p.get(i, j) p.set(i, j, x) p.len() p.dot(&v) p.to_vec()\n"
    "  p.rotate(angle) p.gettheta()\n"
    "\n"
    "In Rhai, vec(1, 2), vec([[0, 1], [-1, 0]]) and vec::batch(1000,\n"
    "2, 120, 68), with Lua's operators and methods; a[0] is the first.\n"
    "\n"
    "Batches live in its own 64KB, 0x18000 to 0x27FFF (help ram),\n"
    "which peek, poke and memcpy reach; its registers give the\n"
    "bytes used, free and the batches. Full, a new one is an\n"
    "error. With a clock line its clock is 10.7 MHz, a component\n"
    "an operation touches a cycle.\n"
    "\n"
    "Any language can drive it by poke, through the registers at\n"
    "0x18000 (bytes, little endian): +12 STATUS (0 ok, 1 no batch,\n"
    "2 shapes, 3 full, 4 index, 5 unknown), +13 CMD, +14 WHAT,\n"
    "+15 OP, +16 DST, +18 A, +20 B, +22 I, +24 J (16 bits each),\n"
    "+28 VALUE (32 bits, 16.16: a number times 65536). Set them,\n"
    "then poke CMD: 1 NEW (DST = I vectors of J), 2 FREE DST,\n"
    "3 GET (VALUE = DST[I][J]), 4 SET (DST[I][J] = VALUE), 5 RUN.\n"
    "RUN does WHAT: 0 DST = A op B, 1 DST = A op VALUE (OP: 0 add,\n"
    "1 sub, 2 mul, 3 div, 4 min, 5 max), 2 madd and 3 lerp of A\n"
    "by VALUE, 4 wrap, 5 clamp A B, 6 floor, 7 normalize, 8 length,\n"
    "9 dot, 10 distance, 11 cross, 12 matrix, 13 rotate by VALUE,\n"
    "14 theta: into DST, from A, B.";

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
