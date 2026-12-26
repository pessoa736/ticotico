/* A cart saved and loaded again is the same cart: the language chunk is the last
 * one written, and a size that stops before it loses it. And a cart that says
 * "the default palette" means SWEETIE 16, whatever the studio starts with. */
#include "cart.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    JsLang = 12
};

static void testLang(u8 lang)
{
    // On the heap, because a cart is 1.4M and a stack is not always 8M.
    tic_cartridge* saved = calloc(1, sizeof(tic_cartridge));
    tic_cartridge* loaded = calloc(1, sizeof(tic_cartridge));
    u8* buffer = malloc(TIC_CART_SAVE_SIZE);
    assert(saved && loaded && buffer);

    strcpy(saved->code.data, "function TIC(){}");
    saved->lang = lang;

    const s32 size = tic_cart_save(saved, buffer);
    tic_cart_load(loaded, buffer, size);

    assert(loaded->lang == lang);
    assert(strcmp(loaded->code.data, saved->code.data) == 0);

    free(buffer);
    free(loaded);
    free(saved);
}

// A bank saved with the default palette and waves is one empty chunk, so the
// colours come from the program that opens it: TIC-80 puts SWEETIE 16.
static void testDefaultPalette(void)
{
    static const u8 Sweetie16[] = {0x1a, 0x1c, 0x2c, 0x5d, 0x27, 0x5d, 0xb1, 0x3e, 0x53, 0xef, 0x7d, 0x57, 0xff, 0xcd, 0x75, 0xa7, 0xf0, 0x70, 0x38, 0xb7, 0x64, 0x25, 0x71, 0x79, 0x29, 0x36, 0x6f, 0x3b, 0x5d, 0xc9, 0x41, 0xa6, 0xf6, 0x73, 0xef, 0xf7, 0xf4, 0xf4, 0xf4, 0x94, 0xb0, 0xc2, 0x56, 0x6c, 0x86, 0x33, 0x3c, 0x57};
    static const u8 Default[] = {17, 0, 0, 0};

    tic_cartridge* cart = calloc(1, sizeof(tic_cartridge));
    u8* buffer = malloc(TIC_CART_SAVE_SIZE);
    assert(cart && buffer);

    tic_cart_load(cart, Default, sizeof Default);
    assert(memcmp(cart->bank0.palette.vbank0.data, Sweetie16, sizeof Sweetie16) == 0);

    // Another palette is written whole, for TIC-80 to open it with its colours.
    cart->bank0.palette.vbank0.data[0] = 0x0b;
    const s32 size = tic_cart_save(cart, buffer);
    memset(cart, 0, sizeof *cart);
    tic_cart_load(cart, buffer, size);
    assert(cart->bank0.palette.vbank0.data[0] == 0x0b);
    assert(memcmp(cart->bank0.palette.vbank0.data + 1, Sweetie16 + 1, sizeof Sweetie16 - 1) == 0);

    free(buffer);
    free(cart);
}

int main(void)
{
    testLang(JsLang);
    testLang(0);
    puts("lang ok");
    testDefaultPalette();
    puts("default palette ok");
    return 0;
}
