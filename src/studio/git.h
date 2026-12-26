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
// only in memory. One remote, origin, and one branch in use at a time, the
// current one: a new repository starts on main, and takes the name origin has
// for its own branch when it first hears it.

typedef struct tic_git tic_git;

enum
{
    TIC_GIT_ERROR = 256,
    TIC_GIT_CONFLICTS = 64,
    TIC_GIT_BRANCH = 128, // a branch's name
};

typedef struct
{
    char error[TIC_GIT_ERROR];

    // the server wants a login, or does not take this one; denied is one it
    // takes, for less than this or without this repository
    bool auth;
    bool denied;

    // a pull comes first: origin has commits this branch does not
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

// Where push and pull go. Only https:// addresses, unless local is true
// (tests).
bool tic_git_remote(tic_git* git, const char* url, bool local, tic_git_result* result);

// The cart as a new commit on the current branch, by name and email.
bool tic_git_commit(tic_git* git, const tic_cartridge* cart, const tic_script* main, const char* message,
                    const char* name, const char* email, tic_git_result* result);

// Whether the last commit has a cart: what a site makes with a README and a
// license has commits and none yet.
bool tic_git_has_cart(tic_git* git);

// The cart of the last commit; false when there is none in it. The main file's
// language is the repository's; main is the one to take when it does not say.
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

// The commits of the current branch, the last one first; returns how many.
s32 tic_git_log(tic_git* git, tic_git_entry* entries, s32 max);

// The commit the cart is exactly the version of, among the last ones of every
// branch; false when it is none of them.
bool tic_git_find(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_entry* entry);

// The commits the current branch has and origin does not, and the other way
// around, as of the last pull or push. False when origin has no such branch.
bool tic_git_distance(tic_git* git, s32* ahead, s32* behind);

// The current branch to origin; token, when there is one, is the password
// over https.
bool tic_git_push(tic_git* git, const char* token, tic_git_result* result);

// The two halves of a pull: what origin has, every branch of it, which takes
// the network, and joining its side of the current branch, which does not.
bool tic_git_fetch(tic_git* git, const char* token, tic_git_result* result);
bool tic_git_join(tic_git* git, const char* name, const char* email, tic_git_result* result);

// Both: a fast-forward, or a merge commit by name and email when both sides
// changed. Conflicts stop it with the files named, and what clashed waits in
// tic_git_clashes.
bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result);

// The name of the current branch.
const char* tic_git_current(const tic_git* git);

// A branch: here, on origin as of the last pull or push, or on both.
typedef struct
{
    char name[TIC_GIT_BRANCH];
    bool current;
    bool here;
    bool there;
    bool first; // the one origin opens with, its default
    s32 news;   // the commits a merge would bring to the current one
    s64 time;   // of its last commit, 0 without one
} tic_git_branch;

// The branches, by name; returns how many, at most max.
s32 tic_git_branches(tic_git* git, tic_git_branch* branches, s32 max);

// A new branch, which is the current one from then on: from a commit, by the id
// tic_git_log gives, or with NULL from the last one.
bool tic_git_create(tic_git* git, const char* name, const char* from, tic_git_result* result);

// Another branch as the current one. One that is only on origin comes here,
// and one that is only behind origin's catches up with it. What waits in
// tic_git_clashes is given up.
bool tic_git_switch(tic_git* git, const char* name, tic_git_result* result);

// Another branch into the current one, as a pull joins origin's.
bool tic_git_merge(tic_git* git, const char* branch, const char* name, const char* email, tic_git_result* result);

// How many commits go with a branch, here or on origin, when it is deleted:
// the ones no other branch has.
s32 tic_git_lost(tic_git* git, const char* name, bool there);

// Takes a branch away from here, or from origin: that takes the network, and
// is not done when origin's has more than the last pull brought (behind).
bool tic_git_delete(tic_git* git, const char* name, tic_git_result* result);
bool tic_git_delete_there(tic_git* git, const char* name, const char* token, tic_git_result* result);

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
