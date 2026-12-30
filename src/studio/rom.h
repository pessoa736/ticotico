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

#include "defines.h"
#include "fs.h"
#include "cart.h"
#include "config.h"
#include "cartdir.h"

typedef struct
{
    char name[TICNAME_MAX];
    char path[TICNAME_MAX];

    // path is the process file the launch or a drop named, outside the mount;
    // a bare save writes back to it.
    bool launched;

    // path is a folder of text files, cartdir.h, and not one file.
    bool folder;
} CartName;

// The cart service's inputs: the machine, the filesystem, the identity kept
// for the loaded cart, the config and the host's notifications.
typedef struct
{
    tic_mem* tic;
    tic_fs* fs;
    CartName* cart;
    Config* config;
    CartDir* dir; // the files of an open folder; NULL where none is opened

    void* host;
    void (*loaded)(void* host);
    void (*saved)(void* host);
} RomDeps;

typedef void (*rom_save_done)(const char* name, fs_result result, void* data);

void rom_set_cart_name(const RomDeps* deps, const char* name, const char* path);

bool rom_load_bytes(const RomDeps* deps, const char* name, const void* bytes, s32 size);

// The open cart with other bytes, and still the same file: a copy from before a
// save, or what was not saved. `ext` says what the bytes are.
bool rom_replace_bytes(const RomDeps* deps, const char* ext, const void* bytes, s32 size);

// What the open cart's copies go by, backup.h.
bool rom_backup_name(const RomDeps* deps, char* out, size_t size);

bool rom_load_cart(const RomDeps* deps, const char* path);
void rom_load_cart_async(const RomDeps* deps, const char* path, s32 token, fs_done_cb done, void* data);

// False, with why in error, when the file is there and can't be the cart.
bool rom_reload_cart(const RomDeps* deps, char error[CARTDIR_ERROR]);

// A number that is another one after the cart's file, or a file of its folder,
// changed; 0 for a cart with no file.
u64 rom_stamp(const RomDeps* deps);

// The cart in a folder of the file system, or a folder made of the open cart
// when there is none in it: that one is the open cart from then on.
bool rom_open_folder(const RomDeps* deps, const char* name, char error[CARTDIR_ERROR]);
bool rom_make_folder(const RomDeps* deps, const char* name, char error[CARTDIR_ERROR]);
void rom_save_cart(const RomDeps* deps, const char* name, rom_save_done done, void* data);

// A .tico beside the .tic `name`, which stays as it is; `done` gets the new
// name. With no name, or the open cart's, the .tico takes what is in the
// editor and becomes the open cart. A .tico that is already there is kept.
void rom_convert_cart(const RomDeps* deps, const char* name, rom_save_done done, void* data);

void rom_autosave(const RomDeps* deps, rom_save_done done, void* data);
