In the sprite editor, P plays the selected sprite and the next ones, in a small window over the sheet. You can keep drawing while it plays, and the window shows each change at once. The button under the canvas and TOOLS > ANIMATION do the same.

| Key | What it does |
| --- | --- |
| P | Plays and stops |
| `,` and `.` | Fewer and more frames, from 2 to 16 |
| SHIFT+`,` and SHIFT+`.` | Faster and slower |

The window has buttons for the same things.

- **The size of a frame** is the size of the canvas: 8x8, 16x16, 32x32 or 64x64.
- **The frames** go to the right of the first one, then on the rows below.
- Going to another frame to draw it keeps the animation. A sprite outside it starts another one there.

`15T` is how many ticks each frame stays, and a cart runs 60 ticks a second. It is the number to divide by. For two 16x16 frames that start at sprite 1:

```lua
t = 0
function TIC()
  cls(13)
  spr(1 + t // 15 % 2 * 2, 112, 60, 14, 1, 0, 0, 2, 2)
  t = t + 1
end
```
