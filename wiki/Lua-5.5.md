A Lua cart runs on Lua 5.3, as in TIC-80. This line, near the top, asks for Lua 5.5:

```lua
-- script: lua
-- lua:    5.5
```

`new lua55` starts a cart with it. `help version` lists the exact versions inside the program.

Each file of a cart can choose. A file without the line runs on the version of the main file, and a `-- lua: 5.5` among the first lines of a file is for that file alone.

What is new in the language is in Lua's own pages: [5.4](https://www.lua.org/manual/5.4/readme.html#changes) and [5.5](https://www.lua.org/manual/5.5/readme.html#changes). Two things that can break a 5.3 cart when you add the line:

- The variable of a `for` can't be assigned.
- `global` declares names. Don't use it as a name of your own.
