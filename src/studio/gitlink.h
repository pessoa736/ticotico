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

#include "git.h"

// A cart's link to its repository: which one, kept where, who signs the
// commits, the tokens of the servers, and the pull and the push on a thread
// of their own, so the editor never waits for the network. The git screen
// and the console's commands share it. No studio in it.

typedef struct tic_gitlink tic_gitlink;
struct tic_fs;

// The pull's job is what takes the network, tic_git_fetch: the caller joins it
// (tic_git_join) when it ends, so the cart is looked at again before it
// changes.
typedef enum
{
    GITLINK_NOTHING,
    GITLINK_PULL,
    GITLINK_PUSH,
    GITLINK_DELETE, // a branch of the server's
} gitlink_job;

enum
{
    GITLINK_URL = 128, // what a cart's header line gives (tic_tool_metatag)
    GITLINK_NAME = 64,
    GITLINK_TOKEN = 1024,
};

// Reads the settings from the app's folder. local lets paths be addresses,
// for the tests.
tic_gitlink* gitlink_create(struct tic_fs* fs, bool local);

// Does not wait for a pull or a push that is still going: it ends with the
// program.
void gitlink_close(tic_gitlink* link);

// Whether the text is an address a cart can be linked to: https://, a server
// and a path, without a user or a password in it.
bool gitlink_url_ok(const tic_gitlink* link, const char* url);

// Whether two addresses are of one repository: with or without the ".git".
bool gitlink_same(const char* a, const char* b);

// The repository of an address, made in the app's folder if it is new. NULL
// or "" closes the one there is. False while a job runs.
bool gitlink_open(tic_gitlink* link, const char* url, tic_git_result* result);

// The open repository's address, "" without one, and its server's name.
const char* gitlink_url(const tic_gitlink* link);
const char* gitlink_host(const tic_gitlink* link);

// The open repository; NULL without one, and while a job has it.
tic_git* gitlink_git(tic_gitlink* link);

// Who signs the commits: both empty until they are set.
const char* gitlink_name(const tic_gitlink* link);
const char* gitlink_email(const tic_gitlink* link);
bool gitlink_set_author(tic_gitlink* link, const char* name, const char* email);

// The token of the open repository's server; it goes to that server only. An
// empty one forgets it.
bool gitlink_has_token(const tic_gitlink* link);
bool gitlink_set_token(tic_gitlink* link, const char* token);

// Starts a job, with the branch a deletion is of; false when one is running or
// nothing is open.
bool gitlink_start(tic_gitlink* link, gitlink_job job, const char* branch);
gitlink_job gitlink_running(const tic_gitlink* link);

// The job that ended, once, with its result; GITLINK_NOTHING before that.
gitlink_job gitlink_take(tic_gitlink* link, tic_git_result* result, bool* done);
