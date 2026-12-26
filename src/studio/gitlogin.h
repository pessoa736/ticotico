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

#include "tic80_types.h"

// The login by a code: the program asks a server for one, the person types it
// on a page of the server's, on this device or on another, and the server
// gives the program a token for what was allowed there (OAuth's device flow).
// Nothing is typed here, and no password goes through here. No studio in it.

typedef struct tic_gitlogin tic_gitlogin;
struct tic_net;

typedef enum
{
    GITLOGIN_NOTHING,
    GITLOGIN_ASKING,  // the code is on its way
    GITLOGIN_WAITING, // for the person to type it
    GITLOGIN_DONE,    // there is a token
    GITLOGIN_FAILED,
} gitlogin_state;

typedef struct
{
    gitlogin_state state;
    const char* host;  // the server's name
    const char* code;  // to be typed
    const char* page;  // there
    s32 left;          // in so many seconds
    bool all;          // the private repositories are asked for too
    const char* token; // when it is done
    const char* error; // when it failed
} gitlogin_view;

tic_gitlogin* gitlogin_create(struct tic_net* net);

// After the network's own close, for an answer on its way comes back here.
void gitlogin_close(tic_gitlogin* login);

// Whether the program is registered at the server of an address.
bool gitlogin_knows(const char* url);

// Asks for a code to write to the repository of an address. now is in seconds,
// of a clock that goes on while the program sleeps.
void gitlogin_start(tic_gitlogin* login, const char* url, s64 now);

// Gives up, or forgets the token of the one that is done.
void gitlogin_cancel(tic_gitlogin* login);

// Once a frame: asks the server for the token when it is time to.
void gitlogin_update(tic_gitlogin* login, s64 now);

gitlogin_view gitlogin_look(const tic_gitlogin* login);
