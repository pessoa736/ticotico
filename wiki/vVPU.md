The vVPU works on **batches** of vectors: one call moves, turns or draws thousands of them. Moving 10,000 points takes 0.003 ms with it, against 0.40 ms in a Lua loop (measured on one computer).

```lua
-- script: lua
local n = 500
local stars = vec.batch(n, 2)
local speed = vec.batch(n, 2)

for i = 1, n do
  stars[i] = vec(math.random(0, 239), math.random(0, 135))
  speed[i] = vec(math.random() + 0.2, 0)
end

function TIC()
  stars:madd(speed, 1):wrap(240, 136)
  cls(0)
  pix(stars, 12)
end
```

## In Lua

| | |
| --- | --- |
| `vec(1, 2)` | A vector |
| `vec{{0, 1}, {-1, 0}}` | A matrix |
| `vec.batch(1000, 2, 120, 68)` | 1000 vectors of 2 numbers, all at 120, 68 |
| `a + b`, `a - b`, `a * 2`, `a / b`, `-a` | New batches |
| `a.x`, `a[2]`, `b[i]`, `#a` | One number, one vector, the count |
| `p:madd(v, dt)` | `p = p + v * dt`, in place |
| `p:lerp(to, t)`, `p:wrap(240, 136)`, `p:clamp(0, 9)` | In place |
| `a:dot(b)`, `a:dist(b)`, `a:norm()`, `a:cross(b)`, `a:mat(m)` | |
| `a:len()` | The magnitude |
| `a:rotate(angle)`, `a:gettheta()` | 2D vectors turned, as new ones, and their angle |
| `a:min(b)`, `a:max(b)`, `a:floor()`, `a:copy()`, `a:unpack()` | |

`rotate` turns around 0, 0. Its angle and the one of `gettheta` are in radians, with 0 along x, and they grow clockwise on the screen: `vec(1, 0):rotate(0.5):gettheta()` is 0.5.

## In JavaScript and TypeScript

`new Vec(1, 2)`, `new Vec([[0, 1], [-1, 0]])` and `Vec.batch(1000, 2, 120, 68)`, with methods in the place of operators: `a.add(b).mul(2)`, `p.madd(v, dt).wrap(240, 136)`, `a.get(i)`, `a.set(i, v)`. `a.data` is a `Float32Array` over the numbers.

## In C

```c
Vec p = vec_new(1000, 2);
vec_madd(p, v, dt);
vec_op(VEC_ADD, p, p, v);
vec_rotate(p, p, 0.1f);
vec_free(p);
```

## In Rust

```rust
let v = Batch::vec(&[1.0, 0.5]);
let mut p = Batch::new(1000, 2);
p.madd(&v, 1.0).wrap(&Batch::vec(&[240.0, 136.0]));
p += &v;
```

`&a + &b` makes another batch, and a batch leaves the vVPU when it is dropped. [[Rust]] has a whole example.

## In Rhai

```rust
let p = vec::batch(1000, 2, 120, 68);
p.madd(v, 1.0).wrap(240, 136);
let q = (p + v) * 2;
```

[[Rhai]] has a whole example.

## Drawing

The functions of drawing and of the map take a vector where they take `x, y`: `spr(1, p)`, `line(a, b, 12)`. A batch draws at each of its vectors: `pix(stars, 12)`.

## Its memory

The batches live in 64 KB of their own, from `0x18000` to `0x27FFF`. `peek`, `poke` and `memcpy` reach them. When it is full, making a batch is an error. A batch of 1000 vectors of 2 numbers takes 8 KB.

The first 64 bytes are registers, and through them any language can use the vVPU with `poke`. `help vpuregs` lists them. With a [[Clock]] line, each number an operation touches is a cycle, and there are 178,333 in a frame.
