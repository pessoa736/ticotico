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

#include "cartree.h"
#include "defines.h"

// A cart open as a folder of text files, for who edits it in other programs
// too: the files of cartree.h on the disk, instead of one .tico. Only files a
// cart can have are read, and only the ones that came from this cart are ever
// taken away: a README, a .git or anything else in the folder is not touched.
//
// The compiled module of a cart in C, Rust or WASM is no text: it is kept in
// assets/module.wasm, which the .gitignore of a new folder leaves out of git
// when the source is there to make it again.

enum
{
    CARTDIR_FILES = 256,
    CARTDIR_ERROR = 96,
};

// The cart's files as they were last read or written: what a save may delete.
typedef struct
{
    s32 count;
    char names[CARTDIR_FILES][TIC_TREE_PATH];
} CartDir;

// Whether the folder has a cart: a main file in a language of this program.
bool cartdir_is(const char* path);

// The cart of a folder; script is what its main file's comments are read with
// when its name does not say. False, with why in error, leaves the cart alone.
bool cartdir_load(CartDir* dir, const char* path, const tic_script* script, tic_cartridge* cart, char error[CARTDIR_ERROR]);

// Writes what changed, takes out the files the cart has no more. False, with
// why in error, before anything is written when a file there has a merge to
// finish or the cart has a file whose name can't be one on the disk.
bool cartdir_save(CartDir* dir, const char* path, const tic_script* script, const tic_cartridge* cart, char error[CARTDIR_ERROR]);

// A new folder for the cart, with what git needs to know of it. The folder may
// be there, without a file a cart would take for its own.
bool cartdir_create(CartDir* dir, const char* path, const tic_script* script, const tic_cartridge* cart, char error[CARTDIR_ERROR]);

// Which files are there now, for a cart that did not come from them: what was
// not saved, back after a crash.
void cartdir_look(CartDir* dir, const char* path);

// A number that is another one when a file of the cart changes, comes or goes;
// 0 without the folder.
u64 cartdir_stamp(const char* path);
