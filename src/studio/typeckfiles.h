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

#include <stdbool.h>

// The compiler the type checker (typecheck.h) runs, on the disk: where it is,
// and how it gets there.
//
// It is the npm package `typescript`, of one version, the last written in
// JavaScript that the checker was tested with: the ones from 7 on are a native
// program and have no typescript.js. `install typescript` downloads it once.

#define TYPECK_VERSION "5.9.3"
#define TYPECK_PACKAGE "https://registry.npmjs.org/typescript/-/typescript-" TYPECK_VERSION ".tgz"

enum
{
    TYPECK_DIGEST = 64,
};

// Where the compiler is, for a Ticotico folder: the TIC80_TYPESCRIPT variable
// if it has a value, else `<folder>/typescript/typescript.js`. Fills `out` and
// tells whether the file is there.
bool typeck_find(const char* folder, char* out, s32 size);

// The package, as it was downloaded, into `<folder>/typescript/`: typescript.js,
// the lib.*.d.ts of the language and the license. NULL when all is there, or
// what went wrong. typescript.js is written the last, so one that is found is
// whole.
const char* typeck_install(const char* folder, const void* package, s32 size);

// The two steps of it, for the tests: whether the bytes are the package's, by
// the SHA-512 that npm publishes with it, and the files out of a .tgz.
void typeck_digest(const void* data, size_t size, u8 digest[TYPECK_DIGEST]);
const char* typeck_unpack(const char* folder, const void* package, s32 size);
