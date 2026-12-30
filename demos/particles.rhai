// title:   Particles
// author:  Ticotico
// desc:    a fountain of sparks, in Rhai
// license: MIT License
// version: 1.0
// script:  rhai
// clock:   3.58

const W = 240;
const H = 136;
const GROUND = 122;
const MOST = 1000; // about what the clock takes in a frame

let sparks = [];
let x = 120.0;
let t = 0;
let seed = 7;

// a number from 0 to 1: Rhai has none of its own
fn random() {
	seed = seed * 16807 % 2147483647;
	seed / 2147483647.0
}

fn new_spark() {
	#{
		x: x,
		y: GROUND - 14.0,
		vx: random() * 2.0 - 1.0,
		vy: -2.2 - random() * 1.6,
		life: 60 + (random() * 50.0).to_int(),
	}
}

// a method: this is the spark it was called on
fn move_spark() {
	this.vy += 0.05;
	this.x += this.vx;
	this.y += this.vy;
	this.life -= 1;

	if this.y > GROUND {
		this.y = GROUND;
		this.vy *= -0.5;
	}
}

fn color_of(life) {
	switch life {
		0..12 => 1,
		12..28 => 2,
		28..50 => 3,
		50..80 => 4,
		_ => 12,
	}
}

fn TIC() {
	if btn(2) { x -= 1.5; }
	if btn(3) { x += 1.5; }
	x = min(max(x, 12.0), W - 12.0);

	for i in 0..15 {
		if sparks.len() < MOST { sparks.push(new_spark()); }
	}

	cls(0);
	rect(0, GROUND + 1, W, H - GROUND, 15);
	line(0, GROUND + 1, W, GROUND + 1, 14);

	for spark in sparks {
		pix(spark.x, spark.y, color_of(spark.life));
	}

	for i in 0..sparks.len() { sparks[i].move_spark(); }
	sparks.retain(|spark| spark.life > 0);

	// the fountain
	rect(x - 5, GROUND - 12, 10, 13, 13);
	rectb(x - 5, GROUND - 12, 10, 13, 14);

	print("PARTICLES IN RHAI", 4, 4, 12);
	print(`${sparks.len()} SPARKS`, 4, 12, 13);
	print("LEFT, RIGHT: MOVE", 4, 128, 13);
	t += 1;
}

// <PALETTE>
// 000:0b07095a0c1fd6141ff7961aefd48abcbd4e6f7d2e15323c8b32161f7480ff6f4e48b3c5fdf9efc9b8a38b7466362528
// </PALETTE>

// <TRACKS>
// 000:100000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000
// </TRACKS>
