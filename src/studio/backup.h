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
#include "tools.h"

// Copies of a cart from before each save, in the Ticotico folder: the cart
// games/a.tico has them in .local/backup/games/a.tico/, numbered as they were
// made. Nobody lists them in the studio, since the folder begins with a dot.
//
// `folder` is the Ticotico folder and ends with a slash. `cart` is a path in
// it, or the name backup_name() gives a file that is anywhere.

enum
{
    // The oldest go when there are more.
    BACKUP_COPIES = 20,
};

// The name a cart that was never saved keeps its copies under.
#define BACKUP_UNTITLED "untitled" CART_EXT

typedef struct
{
    s32 number;
    u64 date;    // when it was put here, 0 when the system does not say
    char ext[8]; // ".tico", or what the cart's file has
} BackupCopy;

// What the cart of this file is called here: its path in the folder, or a name
// of its own under outside/ when the file is somewhere else.
bool backup_name(const char* folder, const char* file, char* out, size_t size);

// Keeps a copy of the cart's file as it is now, before `data` takes its place.
// False when it could not. A cart that has no file yet, or whose file is
// already the same as `data`, has nothing to keep, and that is right.
bool backup_keep(const char* folder, const char* cart, const char* file, const void* data, s32 size);

// Puts these bytes with the copies, as the newest; `ext` says what they are.
bool backup_add(const char* folder, const char* cart, const char* ext, const void* data, s32 size);

// The copies, the newest first, and how many there are.
s32 backup_list(const char* folder, const char* cart, BackupCopy copies[BACKUP_COPIES]);

// The bytes of a copy, to be freed; NULL when it is not there.
void* backup_read(const char* folder, const char* cart, const BackupCopy* copy, s32* size);

// Puts the newest copy back in the cart's file and takes it out of the copies.
bool backup_restore(const char* folder, const char* cart);
