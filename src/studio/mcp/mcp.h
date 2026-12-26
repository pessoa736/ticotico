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
#include <stddef.h>

// The server an assistant (Claude and others) talks to over the Model Context
// Protocol, `ticotico --mcp`: with no window, it makes, changes and runs the
// carts of one folder and shows what they draw. One JSON-RPC message comes in
// each line of the standard input, and its answer goes out in one line of the
// standard output.
//
// Each tool names the cart it works on, and the cart's file is all the state
// there is: an editor open beside it sees every save, and what the person saves
// there the next tool reads.

typedef struct Mcp Mcp;

// `folder` has the carts and `app` the programs a person adds to Ticotico to
// check code (typescript/, luals/). Both end with a slash.
Mcp* mcp_new(const char* folder, const char* app);
void mcp_free(Mcp* mcp);

// The answer to a line, for the caller to free, or NULL when it asks for none.
char* mcp_answer(Mcp* mcp, const char* line);

// Whether the command line asks for the server.
bool mcp_requested(s32 argc, char** argv);

// The server until the input ends, on the folder of `--fs` or `app`: the
// program's exit status.
int mcp_main(s32 argc, char** argv, const char* app);
