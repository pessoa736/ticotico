`new ts` starts a cart in TypeScript. What makes it one is the line `// script: ts`.

```ts
// script: ts

type Ball = { x: number, y: number, vx: number, vy: number }

const ball: Ball = { x: 120, y: 68, vx: 1.5, vy: 1 }

function TIC(): void {
  ball.x += ball.vx
  ball.y += ball.vy
  if(ball.x < 4 || ball.x > 236) ball.vx = -ball.vx
  if(ball.y < 4 || ball.y > 132) ball.vy = -ball.vy
  cls(0)
  circ(ball.x, ball.y, 4, 3)
}
```

There is nothing to install. When the cart starts, [Sucrase](https://github.com/alangpierce/sucrase) takes the types out and QuickJS runs the rest. Errors name the right line of your code.

## Checking the types

Running a cart doesn't check its types. The editor does it while you type, with the TypeScript compiler, which is too big to come inside Ticotico. Type this once in the console, and it is downloaded:

```
install typescript
```

It takes 4 MB of network and 10 MB on the disk, in the `typescript` folder of the [Ticotico folder](Install#where-the-carts-are). It is version 5.9.3 of the npm package, the one Ticotico is tested with.

A line with a problem has a red bar, and the message shows when the caret is on it. See [[Editor]] to choose what it warns about.

To use a compiler of yours, set the variable `TIC80_TYPESCRIPT` to its `typescript.js`. TypeScript 7 and later has none: it is a native program.

## In your own editor

[templates/typescript](https://github.com/pessoa736/ticotico/tree/master/templates/typescript) has `tic80.d.ts`, with the types of the whole API, and a `tsconfig.json`.
