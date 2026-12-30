# Lua API types

`tic80.lua` has the types of the whole API for [LuaLS](https://github.com/LuaLS/lua-language-server), the language server of Lua. Ticotico gives it to the server by itself when you edit a Lua cart with the server installed, so you only need this file in another editor.

There, put it in a folder and name the folder in the `.luarc.json` of your project:

```json
{
  "runtime.version": "Lua 5.3",
  "runtime.builtin": { "io": "disable", "os": "disable", "utf8": "disable" },
  "workspace.library": ["path/of/the/folder"]
}
```
