// MIT License

// Copyright (c) 2017 Vadim Grigoruk @nesbox // grigoruk@gmail.com

// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:

// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.

// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

#pragma once

#include "cart.h"

// What is in the editors and in no file: the studio leaves it in
// .local/unsaved/ every few seconds, and takes it out when the cart is saved or
// the program closes as asked. What is there at a start was left by one that
// did not get to: a crash, a dead battery, a closed tab.

typedef struct
{
    char folder[TICNAME_MAX];
    char file[TICNAME_MAX]; // this studio's own; another one may be open
    u8 hash[16];            // of the cart that is in it
    bool kept;
    intptr_t lock; // on the file beside it, while there is one
} Unsaved;

// A cart that was left, and the file it was of.
typedef struct
{
    char file[TICNAME_MAX];
    char cart[TICNAME_MAX]; // "" when it was never saved
    bool launched;          // `cart` is a file of its own, not one of the folder
    u8* data;
    s32 size;
} UnsavedCart;

// `folder` is the Ticotico folder and ends with a slash.
void unsaved_init(Unsaved* unsaved, const char* folder);

// Writes the cart down, when `hash` says that it is not the one there already.
bool unsaved_keep(Unsaved* unsaved, const char* cart, bool launched, const u8 hash[16], const tic_cartridge* data);

// It was saved, or is not wanted.
void unsaved_drop(Unsaved* unsaved);

// The cart another start left, the newest one; free its data. False when there
// is none. One of a studio that is still open is not left.
bool unsaved_find(const Unsaved* unsaved, UnsavedCart* cart);

// Done with it: the file goes.
void unsaved_remove(const UnsavedCart* cart);
