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

#include "tic.h"

// Copies of a cart from before each save, in the Ticotico folder: the cart
// games/a.tico has them in .local/backup/games/a.tico/, numbered as they were
// made. Nobody lists them in the studio, since the folder begins with a dot.

enum
{
    // The oldest go when there are more.
    BACKUP_COPIES = 20,
};

// Keeps a copy of the cart's file as it is now. `folder` ends with a slash and
// `cart` is a path in it. False when it could not; a cart that has no file yet
// has nothing to keep, and that is right.
bool backup_keep(const char* folder, const char* cart);

// How many copies there are.
s32 backup_count(const char* folder, const char* cart);

// Puts the newest copy back in the cart's file and takes it out of the copies.
bool backup_restore(const char* folder, const char* cart);
