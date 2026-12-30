// title:  game title
// author: game developer, email, etc.
// desc:   Rust, compiled to WASM by the rustc of your PC
// site:   website link
// license: MIT License (change this to your license of choice)
// version: 0.1
// script: rust
// clock:  3.58

mod tic80;
use tic80::*;

struct Game {
    t: i32,
    x: i32,
    y: i32,
}

static mut GAME: Game = Game { t: 0, x: 96, y: 24 };

#[unsafe(export_name = "TIC")]
pub fn tic() {
    // the cart runs on one thread: the game is only ever used here
    let game = unsafe { &mut *&raw mut GAME };

    if btn(0) {
        game.y -= 1
    }
    if btn(1) {
        game.y += 1
    }
    if btn(2) {
        game.x -= 1
    }
    if btn(3) {
        game.x += 1
    }

    cls(13);
    spr(
        1 + game.t % 60 / 30 * 2,
        game.x,
        game.y,
        SpriteOptions {
            transparent: &[14],
            scale: 3,
            w: 2,
            h: 2,
            ..Default::default()
        },
    );
    print!("HELLO WORLD FROM RUST!", 60, 84);

    game.t += 1;
}
