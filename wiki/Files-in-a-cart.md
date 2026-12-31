A cart can hold several files, and each can be in its own language. A comment line starts each file:

```lua
function TIC()
  cls(0)
  local enemy = require "enemy"
  enemy.draw(120, 68)
end
-- @@@ file: enemy.lua
local enemy = {}

function enemy.draw(x, y)
  circ(x, y, 8, 2)
end

return enemy
```

You don't need to write that line. The card screen (ALT+6) makes files, and the code editor shows one at a time.

## The card screen

ALT+6 shows the cart as a memory card. Each file takes blocks of 1 KB, out of the 64 KB of code that a cart has.

| Key | What it does |
| --- | --- |
| INS | New code file |
| SHIFT+INS | New data file (`.txt`, `.json` or `.csv`) |
| ENTER | Opens the file |
| F2 | Renames it |
| CTRL+D | Copies it |
| DEL | Deletes it |

In the code editor, CTRL+PAGEUP and CTRL+PAGEDOWN step through the files, and EDITOR > ALL FILES shows the whole code at once.

## The main file

The text before the first `@@@` line is the main file. Only it has `TIC`, `BOOT`, `SCN`, `BDR` and `MENU`.

## `require`

`require "enemy"` gives the file named `enemy`, whatever its extension.

- **In the same language**, it is a normal module: what the file returns, or exports, is what you get.
- **In another language**, you get an object whose functions call the *global* functions of that file. The file runs in a machine of its own, and only numbers, booleans and strings cross. Tables and objects don't.

This main file is TypeScript and calls Lua:

```ts
// script: ts
const wave = require("wave")
let t = 0

function TIC(): void {
  cls(0)
  for(let i = 0; i < 30; i++) circ(i * 8, 68 + wave.height(i, t) * 40, 3, 12)
  t++
}
// @@@ file: wave.lua
function height(i, t)
  return math.sin(i / 4 + t / 20)
end
```

Lua, JavaScript, TypeScript and [[Rhai]] call and are called. Files in WASM, C, Rust, Fennel, MoonScript and YueScript are only called. All of them see the same RAM, screen and sprites.

## Data files

Data files stay in the cart and don't run. Read them by name:

```lua
for line in io.lines("levels.txt") do trace(line) end
```

```ts
const text = readFile("levels.txt")   // undefined when there is no such file
```

In [[Rhai]] it is `read_file("levels.txt")`.

In Lua, `io.open` and `io.lines` read the files of the cart and nothing else, and `os` has only `time`, `clock`, `date` and `difftime`. A cart never sees your computer's files.
