Ticotico has a server for AI assistants that speak the [Model Context Protocol](https://modelcontextprotocol.io) (MCP), such as Claude. With it, the assistant makes a cart, writes its code, draws, runs it with no window and looks at the pictures of the screen. You can have the same cart open in the editor: each save of the assistant shows there.

It works in the programs for Windows, macOS and Linux.

## Connecting

The server is the same program, opened with `--mcp`. In Claude Code:

```
claude mcp add ticotico -- /path/to/ticotico --mcp
```

In Claude Desktop and other programs that take a file of settings:

```json
{
  "mcpServers": {
    "ticotico": {
      "command": "/path/to/ticotico",
      "args": ["--mcp"]
    }
  }
}
```

It works on the carts of the Ticotico folder, the one `folder` opens. For another one, add `--fs=/path/to/folder`.

Then ask for what you want: "make a small game with a bird that eats seeds, and test it".

## What the assistant can do

| Tools | |
| --- | --- |
| `cart_list` `cart_new` `cart_info` | See the carts, make one, and see what is in it |
| `file_read` `file_write` `file_edit` `file_delete` | The code and the data files of the cart |
| `sprite_read` `sprite_write` `palette_write` | Tiles, sprites, flags and colors. Reading gives a picture too |
| `map_read` `map_write` | The map |
| `sound_read` `sound_write` | Waves, sound effects and music |
| `run` | Runs the cart for some frames, with buttons, keys and mouse, and gives pictures, the `trace` lines, the error with its file and line, and how much of the [[Clock]] was used |
| `check` | The same check of the [[Editor]]: TypeScript or LuaLS, when you added them, and the compiler in C and Rust |
| `help` | The API and the pages of `help` |
| `cart_undo` | Puts the cart back as it was before the last save |

The assistant does not hear the sounds: that part is up to you.

## What it cannot do

- Touch anything outside the folder: only the `.tico` and `.tic` files in it.
- Send anything out. It has no git and no network.
- Lose your work: before each save there is a copy of the cart, in `.local/backup` in that folder, and the last 20 of each cart stay.

If you have changes in the editor that you didn't save, save them before you ask the assistant for something in the same cart. It reads the file, not what is on your screen.

A game with a loop that never ends is stopped after 20 seconds, with the line it was at. In C and Rust there is no line.
