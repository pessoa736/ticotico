// title: Bunnymark in Rhai
// author: Rob Loach
// desc: Benchmarking tool to see how many bunnies can fly around the screen, using Rhai.
// license: MIT License
// input: gamepad
// script: rhai
// version: 1.1.0

const SCREEN_W = 240;
const SCREEN_H = 136;
const TOOLBAR_H = 6;
const BUNNY_W = 26;
const BUNNY_H = 32;

let t = 0;
let seed = 1;

// a number from min to max: Rhai has none of its own
fn random(min, max) {
	seed = (seed * 16807) % 2147483647;
	min + seed / 2147483647.0 * (max - min)
}

fn new_bunny() {
	#{
		x: random(0, SCREEN_W - BUNNY_W),
		y: random(0, SCREEN_H - BUNNY_H),
		speed_x: random(-100, 100) / 60,
		speed_y: random(-100, 100) / 60,
	}
}

fn draw() {
	spr(1, this.x, this.y, 1, 1, 0, 0, 4, 4);
}

fn update() {
	this.x += this.speed_x;
	this.y += this.speed_y;

	if this.x + BUNNY_W > SCREEN_W {
		this.x = SCREEN_W - BUNNY_W;
		this.speed_x *= -1;
	}
	if this.x < 0 {
		this.x = 0;
		this.speed_x *= -1;
	}
	if this.y + BUNNY_H > SCREEN_H {
		this.y = SCREEN_H - BUNNY_H;
		this.speed_y *= -1;
	}
	if this.y < TOOLBAR_H {
		this.y = TOOLBAR_H;
		this.speed_y *= -1;
	}
}

let fps = #{ value: 0, frames: 0, last: -1000 };

fn count_fps() {
	if time() - fps.last <= 1000 {
		fps.frames += 1;
	} else {
		fps.value = fps.frames;
		fps.frames = 0;
		fps.last = time();
	}
	fps.value
}

let bunnies = [new_bunny()];

fn TIC() {
	// music
	if t == 0 { music(0); }
	if t == 6 * 64 * 2375 / 1000 { music(1); }
	t += 1;

	// input
	if btn(0) {
		for i in 0..5 { bunnies.push(new_bunny()); }
	} else if btn(1) {
		for i in 0..5 { bunnies.pop(); }
	}

	// update
	for i in 0..bunnies.len() { bunnies[i].update(); }

	// draw
	cls(15);
	for i in 0..bunnies.len() { bunnies[i].draw(); }

	rect(0, 0, SCREEN_W, TOOLBAR_H, 0);
	print(`Bunnies: ${bunnies.len()}`, 1, 0, 11, false, 1, false);
	print(`FPS: ${count_fps()}`, SCREEN_W / 2, 0, 11, false, 1, false);
}

// <TILES>
// 001:11111100111110dd111110dc111110dc111110dc111110dc111110dd111110dd
// 002:00011110ddd0110dccd0110dccd0110dccd0110dccd0110dcddd00dddddddddd
// 003:00001111dddd0111cccd0111cccd0111cccd0111cccd0111dcdd0111dddd0111
// 004:1111111111111111111111111111111111111111111111111111111111111111
// 017:111110dd111110dd111110dd111110dd10000ddd1eeeeddd1eeeeedd10000eed
// 018:d0ddddddd0ddddddddddddddddd0000dddddccddddddccdddddddddddddddddd
// 019:0ddd01110ddd0111dddd0111dddd0111ddddd000ddddddddddddddddddddd000
// 020:1111111111111111111111111111111101111111d0111111d011111101111111
// 033:111110ee111110ee111110ee111110ee111110ee111110ee111110ee111110ee
// 034:dddcccccddccccccddccccccddccccccddccccccdddcccccdddddddddddddddd
// 035:dddd0111cddd0111cddd0111cddd0111cddd0111dddd0111dddd0111dddd0111
// 036:1111111111111111111111111111111111111111111111111111111111111111
// 049:111110ee111110ee111110ee111110ee111110ee111110ee111110ee11111100
// 050:dddeeeeeddeeeeeed00000000111111101111111011111110111111111111111
// 051:eddd0111eedd01110eed011110ee011110ee011110ee011110ee011111001111
// 052:1111111111111111111111111111111111111111111111111111111111111111
// </TILES>

// <PALETTE>
// 000:1a1c2c5d275db13e53ef7d57ffcd75a7f07038b76425717929366f3b5dc941a6f673eff7f4f4f494b0c2566c86333c57
// </PALETTE>
