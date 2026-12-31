`new rhai` starts a cart in [Rhai](https://rhai.rs/book), a small script language made in Rust. It looks like Rust and JavaScript, and needs no compiler: the code runs as it is, like Lua.

```rust
// script: rhai

let x = 96;
let hits = [];

fn TIC() {
    if btn(2) { x -= 1; }
    if btn(3) { x += 1; }
    if btnp(4) { hits.push(#{ x: x, y: 60 }); }

    cls(0);
    for hit in hits { circ(hit.x, hit.y, 2, 3); }

    rect(x, 60, 8, 8, 12);
    print(`${hits.len()} hits`, 2, 2);
}
```

## Getting it

The downloads for Windows, Linux and macOS have it, and so do the games you export for them. The web player and the Android app don't yet, and neither does TIC-80: they can't open a Rhai cart, and `export html` says so.

To have it in a program you build yourself, install [Rust](https://rustup.rs) and turn it on:

```
cmake -B build -DBUILD_WITH_ALL=ON -DBUILD_WITH_RHAI=ON -DBUILD_STATIC=ON
cmake --build build
```

## The language in one minute

| | |
| --- | --- |
| Variables and constants | `let speed = 2;` `const MAX = 10;` |
| Functions | `fn hit(n) { life -= n; life }` gives back its last value |
| Conditions | `if a { } else { }`, `switch a { 1 => "one", 2..5 => "few", _ => "many" }` |
| Loops | `for i in 0..10 { }`, `for item in list { }`, `while a { }`, `loop { break; }` |
| Lists | `let list = [1, 2, 3]; list.push(4); list[0]` |
| Objects | `let hero = #{ x: 1, y: 2 }; hero.x += 1;` |
| Text with values | `` `score: ${score}` `` |
| Closures | `list.map(\|v\| v * 2)`, `list.retain(\|v\| v > 0)` |
| Errors | `try { } catch (e) { }`, `throw "no";` |

A few things are different from other languages:

- `for item in list` gives a **copy** of each item. To change them, use the index: `for i in 0..list.len() { list[i].x += 1; }`.
- `1 / 2` is `0`, because both are whole numbers. Write `1 / 2.0`.
- A function called on an object finds it in `this`: `fn move_it() { this.x += 1; }` and `hero.move_it();`.
- There is no random number of its own. The [particles demo](https://github.com/pessoa736/ticotico/blob/master/demos/particles.rhai) shows a short one.

In Rhai alone, a function can't see the variables outside of it. In a cart it can, to read and to change, as in the other languages.

## Several files

`import` opens another file of the cart, in Rhai or in another language, and `::` calls its functions:

```rust
// script: rhai

import "enemy" as enemy;
import "physics" as physics;

fn TIC() {
    cls(0);
    enemy::hit(physics::damage(3));
    print(`life: ${enemy::life()}`, 4, 4);
}
// @@@ file: enemy.rhai
let life = 1000;

fn hit(n) { life -= n; }
fn life() { life }
// @@@ file: physics.lua
function damage(level) return level * 2 end
```

A Lua or JavaScript file can `require` a Rhai one too. `read_file("levels.txt")` gives the text of a data file. Nothing reaches the files of your computer. See [[Files in a cart]].

## Many things at once

The [[vVPU]] in Rhai is `vec`, with the operators and methods of Lua. Here, 500 stars move with one call:

```rust
// script: rhai

let stars = vec::batch(500, 2);
let speed = vec::batch(500, 2);

for i in 0..500 {
    stars[i] = vec(i * 37 % 240, i * 61 % 136);
    speed[i] = vec(1 + i % 3, 0);
}

fn TIC() {
    cls(0);
    stars.madd(speed, 0.5).wrap(240, 136);
    pix(stars, 12);
}
```

`a[0]` is the first number of a vector, and the first vector of a batch. `a.list()` makes a list of it.

## Limits

- With `// clock: 3.58`, which `new rhai` writes, the cart keeps the pace of an old console: see [[Clock]].
- A function can call itself about 1500 times, and closures that run one inside of the other stop at 16. Past that there is an error with the line, not a crash.
- The code editor paints Rhai and offers the names of the cart and of the API. After a dot it doesn't know what an object has yet.
