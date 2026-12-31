`new rust` starts a cart in Rust. The code stays in the cart, and the `rustc` of your computer compiles it to WebAssembly when you run it. There is no cargo, and the game starts in about a tenth of a second.

```rust
// script: rust

mod tic80;
use tic80::*;

static mut T: i32 = 0;

#[unsafe(export_name = "TIC")]
pub fn tic() {
    let t = unsafe { T += 1; T };

    cls(0);
    circ(120 + (40.0 * (t as f32 / 20.0).sin()) as i32, 68, 6, 3);
    print!(format!("frame {t}"), 2, 2);
}
```

`export_name = "TIC"` is what lets Ticotico find the function. `BOOT` and the others need theirs too. `mod tic80;` brings the API, which is not a file of your cart: Ticotico puts it there.

## What you need

On **Android**, nothing: the app has `rustc` inside, and compiles the cart when you run it.

On a computer, [Rust](https://rustup.rs), and its WebAssembly target:

```
rustup target add wasm32-unknown-unknown
```

If your `rustc` has another name or place, the variable `TIC80_RUSTC` can point to it.

You need it only to **compile**. The compiled module is saved in the cart, so the cart runs on the web and on a computer without Rust. It is compiled again only when the code changes.

The web can't compile Rust. There you can change the code, but the game keeps the last build until you run the cart on Android, or on a computer with `rustc`.

## What works

- The standard library: `Vec`, `String`, `format!`, `HashMap` and the rest. Files, threads and the hour of the day don't exist in a cart, and asking for them fails. For the time, use `time` and `tstamp`.
- Several `.rs` files. Each one is a `mod` in the main file. In the others, write `use crate::{print, tic80::*};`, because Rust has a `print!` of its own. See [[Files in a cart]].
- A `.rs` file in a Lua or TypeScript cart: `require` it and call its `pub extern "C"` functions marked `#[unsafe(no_mangle)]`.

There are no crates. A cart also can't have both C and Rust, because it has room for one module.

## When it goes wrong

An error of `rustc` shows as `cart:12:5: error[E0308]: ...`, and the editor goes to that line. A `panic!`, or an index out of a list, stops the cart and shows its message with the line.

`include!`, `env!`, `asm!`, `#[path]` and others like them are refused, so a cart can't read your computer's files even while it compiles.

## Many things at once

`Batch` is the [[vVPU]] in Rust. This moves 500 stars in one call:

```rust
// script: rust

mod tic80;
use std::cell::OnceCell;
use tic80::*;

struct Sky {
    stars: Batch,
    speed: Batch,
    screen: Batch,
}

thread_local! {
    static SKY: OnceCell<Sky> = const { OnceCell::new() };
}

fn sky() -> Sky {
    let places: Vec<f32> = (0..500).flat_map(|i| [(i * 97 % 240) as f32, (i * 57 % 136) as f32]).collect();

    Sky {
        stars: Batch::from(&places, 2),
        speed: Batch::vec(&[-1.0, 0.25]),
        screen: Batch::vec(&[240.0, 136.0]),
    }
}

#[unsafe(export_name = "TIC")]
pub fn tic() {
    cls(0);

    SKY.with(|cell| {
        let sky = cell.get_or_init(sky);
        sky.stars.madd(&sky.speed, 1.0).wrap(&sky.screen);

        for star in sky.stars.to_vec().chunks(2) {
            pix(star[0] as i32, star[1] as i32, 12);
        }
    });
}
```

## Speed

With `// clock: 3.58`, which `new rust` writes, the cart keeps the pace of an old console: see [[Clock]]. Making text with `format!` in every frame is what costs the most.

`export` compiles once more, for a smaller and faster module. The exported cart is a WASM one, which runs in TIC-80 too.

For a project with cargo and crates, outside the cart, see [templates/rust](https://github.com/pessoa736/ticotico/tree/master/templates/rust).
