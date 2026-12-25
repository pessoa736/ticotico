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

#include "script.h"
#include "tic.h"
#include "studio/clipboard.h"
#include "studio/gitlink.h"
#include "studio/mouse.h"

// The git screen: the cart against its repository. CHANGES says what is not
// committed, by part of the cart, and has PULL, COMMIT and PUSH; HISTORY has
// the commits and opens an old version; CONFLICTS has what a pull could not
// join, side by side, to keep one of. A cart without a repository gets the
// panel that links it.

typedef struct GitScreen GitScreen;

typedef void (*GitConfirmDone)(void* data, bool yes);

typedef struct
{
    void* host;
    tic_mem* tic;
    MouseState* mouse;
    tic_gitlink* link;

    // the studio's own colours, to show the cart's tiles in
    const tic_palette* palette;

    // the cart is another one now: the editors start over with it
    void (*loaded)(void* host);
    // a commit or a pull ended with this cart: its file, when it has one, gets
    // it too, or the next edit of the file would start from what was before
    void (*save)(void* host);
    // a yes or no; done gets the answer
    void (*confirm)(void* host, const char** rows, s32 count, GitConfirmDone done, void* data);
    // a page in the browser; NULL where there is none
    void (*openPage)(void* host, const char* url);
    // seconds since 1970
    s64 (*now)(void* host);

} GitDeps;

typedef struct
{
    struct
    {
        bool pointerOwned;
        bool captured; // the keys are someone else's this frame

    } frame;

    s32 editorTop;
    const tic_script* script; // the cart's main language

} GitView;

typedef enum
{
    GIT_CHANGES,
    GIT_HISTORY,
    GIT_CONFLICTS,

    GIT_TABS,
} GitTab;

typedef enum
{
    GIT_NO_PANEL,
    GIT_LINK,   // the repository's address
    GIT_AUTHOR, // the name and email of the commits
    GIT_TOKEN,  // the server's token
} GitPanel;

typedef enum
{
    GIT_DO_NOTHING,
    GIT_DO_COMMIT,
    GIT_DO_PULL,
    GIT_DO_PUSH,
} GitAction;

typedef struct
{
    char text[GITLINK_TOKEN];
    s32 max;
    bool hidden; // drawn as stars
} GitField;

enum
{
    GIT_LIST = 64,
};

struct GitScreen
{
    GitDeps deps;
    const GitView* view;
    tic_mem* tic;

    GitTab tab;
    GitPanel panel;
    GitAction after; // what waits for the panel
    s32 focus;       // the panel's field

    GitField message;
    GitField url;
    GitField name;
    GitField email;
    GitField token;

    // what the repository said when it was last looked at
    bool stale;
    tic_git_change changes[GIT_LIST];
    s32 changed;
    tic_git_entry log[GIT_LIST];
    s32 commits;
    s32 ahead;
    s32 behind;

    // the cart is a version from the history, not work of its own
    bool old;
    tic_git_entry version;

    // all that is not committed is the "repo:" line a clone wrote
    bool lineOnly;

    // the pull that runs is a clone's
    bool cloning;

    // the cart's colours, in the studio's
    u8 colors[TIC_PALETTE_SIZE];

    s32 selected[GIT_TABS];
    s32 scroll[GIT_TABS];

    struct
    {
        char text[TIC_GIT_ERROR];
        u8 color;
    } status;

    s32 ticks;
};

void initGitScreen(GitScreen*, const GitDeps* deps);
void gitscreen_set_view(GitScreen*, const GitView* view);
// The screen is shown: the cart may have changed since the last time.
void gitscreen_enter(GitScreen*);
void gitscreen_tick(GitScreen*);
// ESC: closes the panel over the tabs; false when there was none.
bool gitscreen_escape(GitScreen*);
void freeGitScreen(GitScreen*);

// The actions of the buttons, for the keys and the host.
void gitscreen_commit(GitScreen*);
void gitscreen_pull(GitScreen*);
void gitscreen_push(GitScreen*);

void gitscreen_open_version(GitScreen*);
void gitscreen_finish(GitScreen*);

// The repository's cart in this one's place: an empty one linked to the
// address, and a pull into it. The host asks about the cart there is; the
// check says no, and why on the screen, before anything is lost.
bool gitscreen_can_clone(GitScreen*, const char* url);
void gitscreen_clone(GitScreen*, const char* url);

// The Edit menu's operations, over the field that has the caret.
extern const ClipboardOps GitClipboard;

// The address in the cart's "repo:" line, "" without one; put writes the
// line in the header, false when the code has no room for it.
const char* gitscreen_repo_line(const char* code, const tic_script* script);
bool gitscreen_put_repo_line(char* code, size_t limit, const tic_script* script, const char* url);
