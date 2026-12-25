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

// A cart's own git repository, kept bare and out of sight in the app's
// folder: the cart goes in and out through cartree.h, as files that exist
// only in memory. One branch, main, and one remote, origin.

typedef struct tic_git tic_git;

enum
{
    TIC_GIT_ERROR = 256,
    TIC_GIT_CONFLICTS = 64,
};

typedef struct
{
    char error[TIC_GIT_ERROR];

    // the server wants a login, or does not take this one; denied is one it
    // takes, for less than this
    bool auth;
    bool denied;

    // the push needs a pull first: origin has commits main does not
    bool behind;

    // a commit with nothing new, a pull with nothing to take
    bool unchanged;

    // the files two sides changed in the same lines, after a pull that
    // could not merge; the cart and the branch are as they were
    s32 conflicts;
    char conflict[TIC_GIT_CONFLICTS][TIC_TREE_PATH];
} tic_git_result;

// The repository at path, made if there is none.
tic_git* tic_git_open(const char* path, tic_git_result* result);
void tic_git_close(tic_git* git);

// A copy of the repository at url in path: the way into a project someone
// else started. Only https:// addresses, unless local is true (tests).
tic_git* tic_git_clone(const char* url, const char* path, const char* token, bool local, tic_git_result* result);

// Where push and pull go. Only https:// addresses, unless local is true.
bool tic_git_remote(tic_git* git, const char* url, bool local, tic_git_result* result);

// The cart as a new commit on main, by name and email.
bool tic_git_commit(tic_git* git, const tic_cartridge* cart, const tic_script* main, const char* message,
                    const char* name, const char* email, tic_git_result* result);

// The cart of the last commit on main. The main file's language is the
// repository's; main is the one to take when it does not say.
bool tic_git_load(tic_git* git, tic_cartridge* cart, const tic_script* main, tic_git_result* result);

// The cart of a commit, by the id tic_git_log gives.
bool tic_git_load_at(tic_git* git, const char* id, tic_cartridge* cart, const tic_script* main, tic_git_result* result);

enum
{
    TIC_GIT_ROWS = 8,
    TIC_GIT_ID = 41,
};

// A file of the cart that is not as the last commit has it.
typedef struct
{
    char path[TIC_TREE_PATH];
    char state; // 'A' new, 'M' changed, 'D' gone

    // a script's lines
    s32 added;
    s32 removed;

    // a part's rows (tiles, map rows, sounds...): how many changed, the first
    // of them, and for the map its cells
    s32 rows;
    s32 row[TIC_GIT_ROWS];
    s32 cells;
} tic_git_change;

// What changed in the cart since the last commit; returns how many files, at
// most max. Everything is new without a commit.
s32 tic_git_status(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_change* changes, s32 max);

typedef struct
{
    char id[TIC_GIT_ID];
    char summary[64];
    char author[32];
    s64 time; // seconds since 1970
} tic_git_entry;

// The commits of main, the last one first; returns how many.
s32 tic_git_log(tic_git* git, tic_git_entry* entries, s32 max);

// The commit the cart is exactly the version of, among the last ones; false
// when it is none of them.
bool tic_git_find(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_entry* entry);

// The commits main has and origin does not, and the other way around, as of
// the last pull or push.
void tic_git_distance(tic_git* git, s32* ahead, s32* behind);

// main to origin; token, when there is one, is the password over https.
bool tic_git_push(tic_git* git, const char* token, tic_git_result* result);

// The two halves of a pull: what origin has, which takes the network, and
// joining it into main, which does not.
bool tic_git_fetch(tic_git* git, const char* token, tic_git_result* result);
bool tic_git_join(tic_git* git, const char* name, const char* email, tic_git_result* result);

// origin's main into main: a fast-forward, or a merge commit by name and
// email when both sides changed. Conflicts stop it with the files named, and
// what clashed waits in tic_git_clashes.
bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result);

typedef enum
{
    TIC_GIT_UNDECIDED,
    TIC_GIT_MINE,
    TIC_GIT_THEIRS,
} tic_git_side;

// A place both sides changed: a row of a part, some lines of a script, or a
// file one side changed and the other removed.
typedef struct
{
    char path[TIC_TREE_PATH];
    s32 row;   // of the part, -1 for a script
    s32 line;  // of my script, from 1
    s32 lines; // how many, there

    // the row's digits or the script's lines; NULL for a file not there
    const char* mine;
    s32 mineSize;
    const char* theirs;
    s32 theirsSize;

    tic_git_side side; // the caller's to set
} tic_git_clash;

// The clashes of the pull that stopped, NULL without one.
tic_git_clash* tic_git_clashes(tic_git* git, s32* count);

// The merge commit, once every clash has a side.
bool tic_git_finish(tic_git* git, const char* name, const char* email, tic_git_result* result);
