`new c` starts a cart in C. The code stays in the cart, and the `clang` of your computer compiles it to WebAssembly when you run it.

```c
// script: c
#include "tic80.h"

static int t;

WASM_EXPORT("TIC")
void TIC(void)
{
    cls(0);
    circ(120 + (int)(40 * sinf(t / 20.0f)), 68, 6, 3);
    t++;
}
```

`WASM_EXPORT("TIC")` is what lets Ticotico find the function. `BOOT` and the others need theirs too.

## What you need

On **Android**, nothing: the app has clang inside, and compiles the cart when you run it.

On a computer, [clang](https://clang.llvm.org) with the `wasm32` target, and `wasm-ld`, which comes with LLD. On Ubuntu and Debian, that is `sudo apt install clang lld`. If yours has another name or place, the variable `TIC80_CLANG` can point to it.

You need them only to **compile**. The compiled module is saved in the cart, so the cart runs on the web and on a computer without `clang`. It is compiled again only when the C changes.

The web can't compile C. There you can change the code, but the game keeps the last build until you run the cart on Android, or on a computer with `clang`.

## What you can include

`tic80.h`, the `.h` files of the cart, and headers like `stdint.h`. Nothing else, so a cart can't read your computer's files even while it compiles.

`tic80.h` has the whole API, the `Vec` of the [[vVPU]], and a few functions of the C library, such as `memcpy`, `memset`, `strlen`, `itoa10`, `sinf`, `cosf`, `atan2f` and `sqrtf`.

## C inside another cart

A `.c` file in a Lua or TypeScript cart works like any other: `require` it and call its functions. See [[Files in a cart]].

An error shows as `cart:12:5: error: ...`, and the editor goes to that line. With `// clock: 3.58`, which `new c` writes, the cart keeps the pace of an old console: see [[Clock]].

For a project with its own files and Makefile, outside the cart, see [templates/c](https://github.com/pessoa736/ticotico/tree/master/templates/c).
