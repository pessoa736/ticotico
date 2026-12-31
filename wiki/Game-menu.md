Every game has a GAME MENU, in the menu that ESC opens. A cart can fill it with its own items: a new game, the sound volume, the difficulty. They can change while the game runs.

```lua
-- script: lua

function BOOT()
  menuset(0, "NEW GAME")
  menuset(1, "SOUND VOLUME", "OFF|LOW|HIGH", 2)
  menuset(2, "DIFFICULTY", "EASY|NORMAL|HARD")
end

function MENU(i)
  if i == 0 then reset()
  elseif i == 2 then speed = 1 + menuget(2)
  end
end
```

To see a whole game with it, type `demo` and then `load menu`.

## The functions

They are the same in all languages.

| | |
| --- | --- |
| `menuset(id, label, values, pos, parent, enabled)` | Creates an item, or changes it |
| `menuget(id)` | Which value the item is at, counted from 0 |
| `menudel(id)` | Removes an item and what is inside it. With no id, removes all |
| `menuopen(id)` | Pauses the game and opens the menu, or the submenu of an item |
| `menuclose()` | Goes back to the game after a value changed |

Only the id and the label of `menuset` are needed. In C and Rust all of them are: `menuset(0, "NEW GAME", "", -1, -1, true)`.

- **id**: a number from 0 to 63 that you choose. The items show in the order of their ids, so to move an item, give it another one.
- **label**: the text, up to 63 bytes. It may have spaces. An empty one is a blank line.
- **values**: what the item can be, separated by `|`, up to 255 bytes in all.
- **pos**: which value it starts at. With -1 it keeps the one it has.
- **parent**: the id of the item that this one is inside. An item with others inside opens them as a submenu.
- **enabled**: with `false`, the item is grey and can't be chosen. It is good for a text, such as the best score.

Calling `menuset` again for the same id replaces the whole item.

## When the player chooses

Ticotico calls `MENU(index)` with the id of the item.

- **An item without values** closes the menu and goes back to the game. To stay in the menu, call `menuopen()` inside `MENU`.
- **An item with values** changes with left and right, with ENTER, or with a tap. The menu stays open and the game stays paused. To go back to the game at once, call `menuclose()` inside `MENU`.

The values are not saved when the game closes. Keep them with `pmem` in `MENU`, and give them back as `pos` in `BOOT`:

```lua
function BOOT()
  menuset(1, "SOUND VOLUME", "OFF|LOW|HIGH", pmem(1))
end

function MENU(i)
  if i == 1 then pmem(1, menuget(1)) end
end
```

## A submenu

```lua
menuset(3, "MORE...")
menuset(10, "COLOR", "BLUE|GREEN|RED", 0, 3)
menuset(11, "BEST SCORE: " .. pmem(0), "", -1, 3, false)
```

`menuopen(3)` opens it straight from the game.

## The `menu:` line

The line that TIC-80 has still works, and makes the items 0, 1, 2 and so on:

```lua
-- menu: START OPTIONS
```

Each word is an item. `menuset` can change those items too. When the game restarts, the menu goes back to this line, and `BOOT` runs again.

In TIC-80 these five functions don't exist, only the line does. See [[Compatibility]].
