## From TIC-80 to here

Carts made for TIC-80 are meant to run the same way: open the `.tic` as it is. If one behaves differently, it is a bug, so please [tell us](https://github.com/pessoa736/ticotico/issues).

One thing is different on purpose. In Lua, a cart can't read files or run commands on your computer: `io` and `require` see only the files of the cart, and `os` has only `time`, `clock`, `date` and `difftime`.

## From here to TIC-80

A cart that uses only what TIC-80 has runs there. Save it with `save game.tic`.

These run only in Ticotico:

| | In TIC-80 |
| --- | --- |
| Several files | The script stops at the first `require` |
| TypeScript | The language is not there |
| `-- lua: 5.5` | The line is ignored, and the cart runs on 5.3 |
| `-- clock: 3.58` | The line is ignored, and the cart runs free |
| [[vVPU]] | `vec` and `Vec` don't exist |
| [[Game menu]] | `menuset` and the others don't exist, but the `menu:` line does |
| [[Rhai]] | The language is not there |
| C and Rust | The source doesn't run, but the exported cart does |

## Exporting

`export win`, `export linux`, `export linuxarm`, `export mac`, `export macintel` and `export html` make a game with Ticotico's own player, so any cart goes. On Windows and Linux, a game for the same system is made from the program itself. The others download the player of the last version, so they need the network.

The cart inside the game can run on TIC-80 too. When its files are all Lua 5.3, or all JavaScript, the export joins them into one script, and a C or Rust cart goes as WASM.
