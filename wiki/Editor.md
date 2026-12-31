## Suggestions

After two letters or a dot, a box under the caret offers names: those of the cart, from all its files, the words and the library of the language, and the API with its parameters.

After a dot they are the fields of that object: what the cart puts in it, and what it gets from the table, the class or the function that made it. In this cart, `e.` offers `hp` and `hit`, and not the fields of anything else:

```lua
local Enemy = {}
Enemy.__index = Enemy
function Enemy.new() return setmetatable({hp = 3}, Enemy) end
function Enemy:hit() self.hp = self.hp - 1 end

local enemies = {Enemy.new()}
for _, e in ipairs(enemies) do
  e:hit()
end
```

When the cart says nothing about an object, no box opens. CTRL+SPACE opens it anywhere, and then it has every field of the cart. A comment can say what an object is: `---@type Enemy` above a variable, `---@param e Enemy` above a function, or the type itself in TypeScript.

UP and DOWN choose, TAB or ENTER take the name, and ESC closes. EDITOR > SUGGEST turns it off.

## Finding

| Key | What it does |
| --- | --- |
| CTRL+F | Finds |
| CTRL+H | Finds and replaces |
| ALT+D, or CTRL+click | Goes to where the name under the caret is defined, in any file |
| ALT+H | Opens this wiki, inside Ticotico, at the name under the caret |
| CTRL+O | Lists the functions |
| CTRL+G | Goes to a line |

`help hotkeys` has the rest.

## Problems while you type

The editor can mark problems before you run the cart. It needs a checker, which does not come with Ticotico:

- **TypeScript**: the TypeScript compiler. `install typescript`, in the console, downloads it. See [[TypeScript]].
- **Lua**: [LuaLS](https://github.com/LuaLS/lua-language-server/releases). Unpack it in the [Ticotico folder](Install#where-the-carts-are) as `luals`, so that there is a `luals/bin/lua-language-server`. One that is on the PATH works too, and so does the variable `TIC80_LUALS`.

A line with a problem has a bar at its side, red for an error and orange for a warning, and the message shows when the caret is on it. EDITOR > CHECK turns it off.

A comment among the first ten lines of the cart chooses the level of each kind:

```ts
// check: unused=warn, implicit-any=off, null=off
```

| | |
| --- | --- |
| `undefined` | A name that nothing makes |
| `fields` | A field or a method that the value does not have |
| `null`, or `nil` | A value that can be nothing, used as if it could not |
| `types` | Lua only: a value of another type, or a call with too many or too few values |
| `unused` | A name never used. Starts `off` |
| `unreachable` | A line that never runs. Starts `off` |
| `implicit-any` | TypeScript only: a value with no type |
| `returns` | TypeScript only: a function that gives a value in only some of its ways out. Starts `off` |
| `fallthrough` | TypeScript only: a `case` that goes on into the next one. Starts `off` |
| `strict` | TypeScript only: `off` turns the strict mode off |

The levels are `error`, `warn` and `off`. In Lua the comment starts with `--`. Both checkers know the whole TIC-80 API, `vec` included.

## Coming back to work

The console remembers the last commands, with UP and DOWN. The TICOTICO menu has the carts you opened last, in RECENT, and OPTIONS > OPEN LAST CART opens the last one when the program starts.
