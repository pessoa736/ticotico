With this line, a cart runs on a clock like those of the consoles of the time:

```lua
-- clock: 3.58
```

`new` writes it in the languages that count. Take it out and the cart runs as fast as the computer lets it, as in TIC-80.

| | Clock | Each frame has | One cycle is |
| --- | --- | --- | --- |
| CPU | 3.58 MHz, as in the Super Nintendo | 59,667 cycles | one instruction of the language's machine |
| [[vVPU]] | 10.7 MHz, as in the Super FX | 178,333 cycles | one number of one vector |

A frame that spends more makes the next ones skip `TIC`, and the game slows down, as the old ones did with too many enemies on the screen. Nothing stops and there is no error. `BOOT` and the loading don't count.

## The meter

F10, while a cart runs from the editor, shows how much of each frame's cycles the game spends and how many frames it makes in a second. It shows the worst frame of each half second. Over 100% means skipped frames. The meter is not in screenshots or videos. OPTIONS > CLOCK AND MEMORY does the same.

The second line is the memory in use. RAM and VRAM are the share of their bytes that are not zero. VEC is how much of the 64 KB that hold the vectors is in use; it is the only one that ends a game when it fills up, so it turns yellow at 80% and red over 100%.

## Which languages count

Lua 5.3 and 5.5, Fennel, MoonScript, YueScript, JavaScript, TypeScript, C, Rust, WASM and Rhai. In WASM, which C and Rust become, an instruction that only names a value is free, so the same work costs about what it costs in Lua. The math of C, such as `sinf`, is made step by step and costs more. In JavaScript, TypeScript and Rhai the count is approximate. In the others the line is ignored, and the console says so.

## Spending less

- Move and draw many things at once with the [[vVPU]].
- `map` and `spr` are one call each, however much they draw.
- Don't make in every frame what you can make once, in `BOOT`.
