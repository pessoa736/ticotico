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

#include "gitscreen.h"

#include "api.h"
#include "studio/keyboard.h"
#include "studio/system.h"
#include "tools.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The code chunk's bytes: the terminator takes the last one in PRO.
#if defined(TIC80_PRO)
#define CODE_BYTES (sizeof(tic_code) - 1)
#else
#define CODE_BYTES TIC_BANK_SIZE
#endif

enum
{
    ROW = 9,
    MARGIN = 4,
    PART = 52, // where a row's file starts
    TILE_SCALE = 5,
};

static const char* const TabNames[GIT_TABS] = {"CHANGES", "HISTORY", "BRANCHES", "CONFLICTS"};

typedef struct
{
    s32 bar;    // the branch and the address
    s32 tabs;   // the tabs
    s32 top;    // under them
    s32 footer; // the last line
} Layout;

static Layout layout(const GitScreen* screen)
{
    const s32 top = screen->view->editorTop;
    return (Layout){.bar = top, .tabs = top + 11, .top = top + 22, .footer = TIC80_HEIGHT - 8};
}

static void say(GitScreen* screen, u8 color, const char* text)
{
    snprintf(screen->status.text, sizeof screen->status.text, "%s", text);
    screen->status.color = color;
}

// As much of a text as a place has room for, with a "~" for the rest.
static const char* fit(char* out, size_t size, const char* text, s32 room)
{
    const size_t length = strlen(text);
    size_t count = (size_t)CLAMP(room, 1, (s32)size - 1);
    const bool cut = length > count;

    // a character of UTF-8 stays whole
    if(cut)
        for(count--; count && ((u8)text[count] & 0xc0) == 0x80;)
            count--;
    else
        count = length;

    memcpy(out, text, count);
    memcpy(out + count, cut ? "~" : "", cut ? 2 : 1);
    return out;
}

// What was said of a branch, by its name.
static void sayBranch(GitScreen* screen, u8 color, const char* format, const char* branch)
{
    char name[24], text[96];
    snprintf(text, sizeof text, format, fit(name, sizeof name, branch, 20));
    say(screen, color, text);
}

static tic_git* repo(const GitScreen* screen)
{
    return gitlink_git(screen->deps.link);
}

static bool busy(const GitScreen* screen)
{
    return gitlink_running(screen->deps.link) != GITLINK_NOTHING;
}

// --- The cart's line -----------------------------------------------------------

static const char* commentOf(const tic_script* script)
{
    return script && script->singleComment ? script->singleComment : "--";
}

const char* gitscreen_repo_line(const char* code, const tic_script* script)
{
    return tic_tool_metatag(code, "repo", commentOf(script));
}

bool gitscreen_put_repo_line(char* code, size_t limit, const tic_script* script, const char* url)
{
    char line[GITLINK_URL + 32], tag[32];
    const char* comment = commentOf(script);
    const size_t size = (size_t)snprintf(line, sizeof line, "%s repo: %s\n", comment, url);
    const size_t length = strlen(code);

    snprintf(tag, sizeof tag, "%s repo:", comment);

    // over the line there is, or after the header's last
    size_t from = 0, to = 0;
    char* found = strstr(code, tag);

    if(found)
    {
        from = found - code;
        const char* end = strchr(found, '\n');
        to = end ? (size_t)(end + 1 - code) : length;
    }
    else
    {
        while(strncmp(code + from, comment, strlen(comment)) == 0)
        {
            const char* end = strchr(code + from, '\n');
            const char* colon = strchr(code + from, ':');
            s32 name = 0;

            if(!end || !colon || colon > end || tic_script_file_line(code + from, &name))
                break;

            from = end + 1 - code;
        }

        to = from;
    }

    if(length - (to - from) + size > limit)
        return false;

    memmove(code + from + size, code + to, length - to + 1);
    memcpy(code + from, line, size);
    return true;
}

// --- The repository ------------------------------------------------------------

static s64 seconds(const GitScreen* screen)
{
    return screen->deps.now ? screen->deps.now(screen->deps.host) : 0;
}

// The code on the screen counts no more.
static void dropCode(GitScreen* screen)
{
    if(screen->deps.login)
        gitlogin_cancel(screen->deps.login);
}

static void openPanel(GitScreen* screen, GitPanel panel, GitAction after)
{
    dropCode(screen);
    screen->panel = panel;
    screen->after = after;
    screen->focus = 0;
    memcpy(screen->held, screen->target, sizeof screen->held);

    if(panel != GIT_LINK)
        say(screen, tic_color_light_grey, "");

    if(panel == GIT_AUTHOR)
    {
        snprintf(screen->name.text, sizeof screen->name.text, "%s", gitlink_name(screen->deps.link));
        snprintf(screen->email.text, sizeof screen->email.text, "%s", gitlink_email(screen->deps.link));
    }

    memset(screen->token.text, 0, sizeof screen->token.text);
    screen->label.text[0] = '\0';
}

static void closePanel(GitScreen* screen)
{
    dropCode(screen);
    screen->panel = GIT_NO_PANEL;
    screen->after = GIT_DO_NOTHING;
    memset(screen->token.text, 0, sizeof screen->token.text);
}

static bool byCode(const GitScreen* screen)
{
    return screen->deps.login && gitlogin_knows(gitlink_url(screen->deps.link));
}

static void askCode(GitScreen* screen)
{
    gitlogin_start(screen->deps.login, gitlink_url(screen->deps.link), seconds(screen));
    say(screen, tic_color_light_grey, "");
}

// Who this is, to the server: with fresh, a code is asked for at once.
static void openLogin(GitScreen* screen, GitAction after, bool fresh)
{
    openPanel(screen, byCode(screen) ? GIT_LOGIN : GIT_TOKEN, after);

    if(fresh && screen->panel == GIT_LOGIN)
        askCode(screen);
}

// The colours of the cart's tiles: its own, or the studio's while it has none.
static const tic_palette* tilePalette(const GitScreen* screen)
{
    const tic_palette* cart = &screen->tic->cart.bank0.palette.vbank0;
    return screen->deps.palette && tic_tool_empty(cart, sizeof *cart) ? screen->deps.palette : cart;
}

static s32 colorDistance(const tic_rgb* a, const tic_rgb* b)
{
    const s32 red = a->r - b->r, green = a->g - b->g, blue = a->b - b->b;
    return red * red + green * green + blue * blue;
}

// The screen has the studio's colours and the tiles the cart's, so the tiles
// go to the overlay bank. One colour of it is clear, and there the studio's
// nearest is seen from under it: of the sixteen, the one that has it closest.
static void matchColors(GitScreen* screen)
{
    const tic_rgb* cart = tilePalette(screen)->colors;
    const tic_rgb* studio = screen->deps.palette ? screen->deps.palette->colors : cart;
    s32 closest = INT32_MAX;

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
    {
        screen->colors[i] = (u8)tic_nearest_color(studio, &cart[i], TIC_PALETTE_SIZE);
        const s32 distance = colorDistance(&cart[i], &studio[screen->colors[i]]);

        if(distance < closest)
        {
            closest = distance;
            screen->clear = (u8)i;
        }
    }
}

// The cart stays linked to the repository it came from, even if what is there
// has no line of its own or another copy's.
static void keepLine(GitScreen* screen)
{
    char* code = screen->tic->cart.code.data;
    const tic_script* script = tic_get_script(screen->tic);
    const char* url = gitlink_url(screen->deps.link);

    if(!gitlink_same(gitscreen_repo_line(code, script), url))
        gitscreen_put_repo_line(code, CODE_BYTES, script, url);
}

// A cart with its repo line and nothing else, as a clone starts.
static bool blank(const GitScreen* screen)
{
    const tic_cartridge* cart = &screen->tic->cart;
    const tic_palette* palette = &cart->bank0.palette.vbank0;
    const char* end = strchr(cart->code.data, '\n');

    if(!*gitscreen_repo_line(cart->code.data, screen->view->script) || !end || end[strspn(end, " \r\n")])
        return false;

    // the studio's colours are no work of anyone's
    const bool plain = tic_tool_empty(palette, sizeof *palette) ||
                       (screen->deps.palette && memcmp(palette, screen->deps.palette, sizeof *palette) == 0);

    return plain && tic_tool_empty(&cart->bank0, offsetof(tic_bank, palette)) &&
           tic_tool_empty(&cart->bank0.palette.vbank1, sizeof cart->bank0.palette.vbank1) &&
           tic_tool_empty(&cart->banks[1], sizeof cart->banks - sizeof cart->bank0);
}

// Whether the line keepLine writes is all that is not committed: that is no
// work of anyone's, and a pull does not wait for its commit.
static bool lineOnly(GitScreen* screen)
{
    const tic_git_change* change = screen->changes;

    if(screen->changed != 1 || change->state != 'M' || change->added != 1 || change->removed > 1)
        return false;

    tic_cartridge* last = malloc(sizeof *last);
    tic_git_result result;
    bool only = false;

    if(last)
    {
        only = tic_git_load(repo(screen), last, screen->view->script, &result) &&
               gitscreen_put_repo_line(last->code.data, CODE_BYTES, tic_get_script(screen->tic), gitlink_url(screen->deps.link)) &&
               strcmp(last->code.data, screen->tic->cart.code.data) == 0;

        free(last);
    }

    return only;
}

// Looks at the cart and at its repository again.
static void look(GitScreen* screen)
{
    if(busy(screen))
        return;

    screen->stale = false;
    screen->changed = screen->commits = screen->ahead = screen->behind = screen->branches = 0;
    screen->old = screen->lineOnly = screen->there = false;
    matchColors(screen);

    const char* url = gitscreen_repo_line(screen->tic->cart.code.data, screen->view->script);
    tic_git_result result;

    if(!gitlink_open(screen->deps.link, url, &result))
    {
        say(screen, tic_color_red, result.error);
        snprintf(screen->url.text, sizeof screen->url.text, "%s", url);
    }

    tic_git* git = repo(screen);

    if(!git)
    {
        screen->tab = GIT_CHANGES;

        if(screen->panel != GIT_LINK)
            openPanel(screen, GIT_LINK, GIT_DO_NOTHING);

        return;
    }

    if(screen->panel == GIT_LINK)
        closePanel(screen);

    screen->changed = tic_git_status(git, &screen->tic->cart, screen->view->script, screen->changes, GIT_LIST);
    screen->commits = tic_git_log(git, screen->log, GIT_LIST);
    screen->there = tic_git_distance(git, &screen->ahead, &screen->behind);
    screen->branches = tic_git_branches(git, screen->branch, GIT_LIST);
    snprintf(screen->current, sizeof screen->current, "%s", tic_git_current(git));

    // a cart saved before a pull, or a version opened from the history: what
    // it lacks was not taken out by anyone
    if(screen->changed && screen->commits)
        screen->old = tic_git_find(git, &screen->tic->cart, screen->view->script, &screen->version);

    screen->lineOnly = blank(screen) || (screen->commits && !screen->old && lineOnly(screen));
}

// The cart as the repository has it, at a commit or at the last one.
static bool take(GitScreen* screen, const char* id)
{
    tic_cartridge* next = malloc(sizeof *next);
    tic_git_result result = {0};
    bool done = false;

    if(next)
    {
        done = id ? tic_git_load_at(repo(screen), id, next, screen->view->script, &result)
                  : tic_git_load(repo(screen), next, screen->view->script, &result);

        if(done)
        {
            // a compiled module is not in the repository: the cart keeps its
            memcpy(&next->binary, &screen->tic->cart.binary, sizeof next->binary);
            memcpy(&screen->tic->cart, next, sizeof *next);
            keepLine(screen);

            if(screen->deps.loaded)
                screen->deps.loaded(screen->deps.host);
        }
        else
            say(screen, tic_color_red, result.error);

        free(next);
    }

    screen->stale = true;
    return done;
}

// Whether something in the cart is in no commit.
static bool unsaved(const GitScreen* screen)
{
    return screen->changed && !screen->old && !screen->lineOnly;
}

// The cart's file, with what is in the repository now.
static void save(GitScreen* screen)
{
    if(screen->deps.save)
        screen->deps.save(screen->deps.host);
}

static bool ready(GitScreen* screen)
{
    if(busy(screen))
        return false;

    look(screen);
    return repo(screen) != NULL;
}

void gitscreen_commit(GitScreen* screen)
{
    if(!ready(screen))
        return;

    if(!screen->changed)
    {
        say(screen, tic_color_light_grey, "nothing changed since the last commit");
        return;
    }

    if(!screen->message.text[strspn(screen->message.text, " ")])
    {
        say(screen, tic_color_orange, "write a message first: what changed?");
        return;
    }

    if(!*gitlink_name(screen->deps.link))
    {
        openPanel(screen, GIT_AUTHOR, GIT_DO_COMMIT);
        return;
    }

    tic_git_result result;

    if(!tic_git_commit(repo(screen), &screen->tic->cart, screen->view->script, screen->message.text,
                       gitlink_name(screen->deps.link), gitlink_email(screen->deps.link), &result))
    {
        say(screen, tic_color_red, result.error);
        return;
    }

    screen->message.text[0] = '\0';
    screen->selected[GIT_CHANGES] = 0;
    say(screen, tic_color_light_green, "committed, PUSH sends it");
    screen->stale = true;
    save(screen);
}

static void startJob(GitScreen* screen, gitlink_job job, const char* branch)
{
    if(gitlink_start(screen->deps.link, job, branch))
        say(screen, tic_color_light_grey, "");
}

static void pullConfirmed(void* data, bool yes)
{
    GitScreen* screen = data;
    screen->agreed = yes;

    if(yes)
        startJob(screen, GITLINK_PULL, NULL);
}

static void pull(GitScreen* screen)
{
    if(!ready(screen))
        return;

    if(unsaved(screen) && screen->commits)
    {
        say(screen, tic_color_orange, "commit first: a PULL joins commits");
        return;
    }

    // nothing committed here yet: the repository's cart, if it has one, comes
    // in place of this one
    static const char* Rows[] =
        {
            "PULL OVER THIS CART?",
            "",
            "IT HAS NO COMMIT YET: A CART IN",
            "THE REPOSITORY TAKES ITS PLACE",
        };

    if(unsaved(screen) && !screen->agreed && screen->deps.confirm)
        screen->deps.confirm(screen->deps.host, Rows, COUNT_OF(Rows), pullConfirmed, screen);
    else
        startJob(screen, GITLINK_PULL, NULL);
}

void gitscreen_pull(GitScreen* screen)
{
    screen->agreed = false;
    pull(screen);
}

bool gitscreen_can_clone(GitScreen* screen, const char* url)
{
    if(busy(screen))
        say(screen, tic_color_orange, "wait for the pull or the push to end");
    else if(strlen(url) >= GITLINK_URL || !gitlink_url_ok(screen->deps.link, url))
        say(screen, tic_color_red, "an https:// address, without a password in it");
    else
        return true;

    return false;
}

void gitscreen_clone(GitScreen* screen, const char* url)
{
    if(!gitscreen_can_clone(screen, url))
        return;

    tic_cartridge* cart = &screen->tic->cart;

    memset(cart, 0, sizeof *cart);

    if(screen->deps.palette)
        cart->bank0.palette.vbank0 = *screen->deps.palette;

    gitscreen_put_repo_line(cart->code.data, CODE_BYTES, tic_get_script(screen->tic), url);

    if(screen->deps.loaded)
        screen->deps.loaded(screen->deps.host);

    closePanel(screen);
    screen->tab = GIT_CHANGES;
    screen->cloning = true;
    look(screen);

    // this device may have it from before: that version is here at once, and
    // stays when the network is not
    if(screen->commits && tic_git_has_cart(repo(screen)))
        take(screen, NULL);

    gitscreen_pull(screen);
}

void gitscreen_push(GitScreen* screen)
{
    if(!ready(screen))
        return;

    if(!screen->commits)
        say(screen, tic_color_orange, "commit first: a PUSH sends commits");
    else if(!screen->ahead && screen->there)
        say(screen, tic_color_light_grey, "every commit is there already");
    else
        startJob(screen, GITLINK_PUSH, NULL);
}

static void openVersion(void* data, bool yes)
{
    GitScreen* screen = data;

    if(!yes || !ready(screen))
        return;

    const s32 index = screen->selected[GIT_HISTORY];

    if(index >= screen->commits)
        return;

    char text[96];
    snprintf(text, sizeof text, index ? "version %.7s is open, a COMMIT makes it the last" : "the last version is open",
             screen->log[index].id);

    if(take(screen, screen->log[index].id))
        say(screen, tic_color_light_green, text);
}

void gitscreen_open_version(GitScreen* screen)
{
    if(!ready(screen) || !screen->commits)
        return;

    static const char* Rows[] =
        {
            "OPEN THIS VERSION?",
            "",
            "THE CART HAS CHANGES IN NO",
            "COMMIT, AND THEY WILL BE LOST",
        };

    if(unsaved(screen) && screen->deps.confirm)
        screen->deps.confirm(screen->deps.host, Rows, COUNT_OF(Rows), openVersion, screen);
    else
        openVersion(screen, true);
}

void gitscreen_finish(GitScreen* screen)
{
    if(!ready(screen))
        return;

    // the cart was worked on since the pull stopped: that is a commit first
    if(unsaved(screen))
    {
        say(screen, tic_color_orange, "the cart changed: commit it and PULL again");
        return;
    }

    tic_git_result result;

    if(tic_git_finish(repo(screen), gitlink_name(screen->deps.link), gitlink_email(screen->deps.link), &result))
    {
        if(take(screen, NULL))
        {
            say(screen, tic_color_light_green, "joined, PUSH sends it");
            save(screen);
        }

        screen->tab = GIT_CHANGES;
    }
    else
        say(screen, tic_color_red, result.error);

    screen->stale = true;
}

// Two sides that did not join: over what changed on both, or over an error.
static void apart(GitScreen* screen, const tic_git_result* result)
{
    if(!result->conflicts)
    {
        say(screen, tic_color_red, result->error);
        return;
    }

    s32 count = 0;
    tic_git_clashes(repo(screen), &count);

    char text[96];
    snprintf(text, sizeof text, count == 1 ? "one place changed on both sides" : "%d places changed on both sides", count);
    say(screen, tic_color_orange, text);

    screen->tab = GIT_CONFLICTS;
    screen->selected[GIT_CONFLICTS] = screen->scroll[GIT_CONFLICTS] = 0;
}

// A pull that arrived, joined to the cart as it is now.
static void join(GitScreen* screen)
{
    look(screen);

    if(!repo(screen))
        return;

    if(unsaved(screen) && screen->commits)
    {
        say(screen, tic_color_orange, "the cart changed: commit it and PULL again");
        return;
    }

    tic_git_result result;
    const bool old = screen->old || blank(screen), cloned = screen->cloning;
    static const char Here[] = "it is here, SAVE in the console makes its .tico";

    screen->cloning = false;

    if(tic_git_join(repo(screen), gitlink_name(screen->deps.link), gitlink_email(screen->deps.link), &result))
    {
        // none there, or only what a site puts in a new repository: a README, a
        // license. The cart that is here stays
        if(!tic_git_has_cart(repo(screen)))
            say(screen, tic_color_light_grey, "empty yet: COMMIT and PUSH fill it");
        else if(result.unchanged && !old)
            say(screen, cloned ? tic_color_light_green : tic_color_light_grey, cloned ? Here : "nothing new there");
        else if(take(screen, NULL))
        {
            say(screen, tic_color_light_green, cloned ? Here : "the cart is up to date");
            save(screen);
        }
    }
    else
        apart(screen, &result);

    screen->stale = true;
}

// What the thread brought, if it ended.
static void poll(GitScreen* screen)
{
    tic_git_result result;
    bool done = false;
    const gitlink_job job = gitlink_take(screen->deps.link, &result, &done);

    if(job == GITLINK_NOTHING)
        return;

    screen->stale = true;

    // another cart came meanwhile: the answer is not for it
    if(strcmp(gitlink_url(screen->deps.link), gitscreen_repo_line(screen->tic->cart.code.data, screen->view->script)) != 0)
        return;

    if(done)
    {
        if(job == GITLINK_PULL)
            join(screen);
        else if(job == GITLINK_PUSH)
            say(screen, tic_color_light_green, "sent");
        else
            sayBranch(screen, tic_color_light_green, "%s is gone from the server", screen->target);
    }
    else if(result.auth)
    {
        const bool had = gitlink_has_token(screen->deps.link);

        // where the login was taken and is not enough, the person says if there
        // is a better one
        openLogin(screen, job == GITLINK_PULL ? GIT_DO_PULL : job == GITLINK_PUSH ? GIT_DO_PUSH
                                                                                  : GIT_DO_DELETE,
                  !result.denied);
        say(screen, tic_color_orange,
            result.denied ? result.error
            : had         ? "the server did not take the login"
                          : "the server asks who you are");
    }
    else
    {
        screen->cloning = false;
        say(screen, result.behind ? tic_color_orange : tic_color_red,
            result.behind ? "PULL first: there are new commits there" : result.error);
    }
}

// --- The branches' actions --------------------------------------------------------

// What the next steps are about. The name may be one of the list's, which is
// read again.
static bool aim(GitScreen* screen, const char* branch)
{
    char name[TIC_GIT_BRANCH];
    snprintf(name, sizeof name, "%s", branch);

    if(!ready(screen))
        return false;

    memcpy(screen->target, name, sizeof name);
    return true;
}

static const tic_git_branch* targetOf(const GitScreen* screen)
{
    for(s32 i = 0; i < screen->branches; i++)
        if(strcmp(screen->branch[i].name, screen->target) == 0)
            return &screen->branch[i];

    return NULL;
}

// A row of the question, with a text or a number in it.
static void ask(GitScreen* screen, s32 row, const char* text)
{
    snprintf(screen->question[row], sizeof screen->question[row], "%s", text);
    screen->rows[row] = screen->question[row];
}

void gitscreen_show_branches(GitScreen* screen)
{
    screen->tab = GIT_BRANCHES;
}

bool gitscreen_create(GitScreen* screen, const char* branch)
{
    // a name has no spaces: what is typed with them gets lines
    char name[TIC_GIT_BRANCH];
    snprintf(name, sizeof name, "%s", branch);

    for(char* c = name; *c; c++)
        if(*c == ' ')
            *c = '-';

    if(!aim(screen, name))
        return false;

    tic_git_result result;

    if(!tic_git_create(repo(screen), name, screen->old ? screen->version.id : NULL, &result))
    {
        say(screen, tic_color_red, result.error);
        return false;
    }

    look(screen);
    screen->tab = GIT_BRANCHES;

    const tic_git_branch* made = targetOf(screen);

    if(made)
        screen->selected[GIT_BRANCHES] = (s32)(made - screen->branch);

    sayBranch(screen, tic_color_light_green, "on %s now, PUSH sends it", name);
    return true;
}

static void switchTo(void* data, bool yes)
{
    GitScreen* screen = data;

    if(!yes || !ready(screen))
        return;

    char before[TIC_GIT_BRANCH];
    memcpy(before, screen->current, sizeof before);

    tic_git_result result;

    if(!tic_git_switch(repo(screen), screen->target, &result))
        say(screen, tic_color_red, result.error);
    else if(!tic_git_has_cart(repo(screen)))
        sayBranch(screen, tic_color_light_grey, "on %s now, which has no cart yet", screen->target);
    else if(take(screen, NULL))
    {
        sayBranch(screen, tic_color_light_green, "on %s now", screen->target);
        save(screen);
    }
    else
        // its cart can't be read: back to where this one is
        tic_git_switch(repo(screen), before, &result);

    screen->stale = true;
}

void gitscreen_switch(GitScreen* screen, const char* branch)
{
    if(!aim(screen, branch))
        return;

    if(strcmp(screen->target, screen->current) == 0)
        sayBranch(screen, tic_color_light_grey, "%s is the one in use", screen->target);
    else if((targetOf(screen) || screen->branches == GIT_LIST) && unsaved(screen) && screen->deps.confirm)
    {
        char text[64], name[24];
        snprintf(text, sizeof text, "SWITCH TO %s?", fit(name, sizeof name, screen->target, 20));
        ask(screen, 0, text);
        ask(screen, 1, "");
        ask(screen, 2, "THE CART HAS CHANGES IN NO");
        ask(screen, 3, "COMMIT, AND THEY WILL BE LOST");
        screen->deps.confirm(screen->deps.host, screen->rows, 4, switchTo, screen);
    }
    else
        switchTo(screen, true);
}

void gitscreen_merge(GitScreen* screen, const char* branch)
{
    if(!aim(screen, branch))
        return;

    if(strcmp(screen->target, screen->current) == 0)
    {
        say(screen, tic_color_orange, "choose another branch: it joins the one in use");
        return;
    }

    if(unsaved(screen))
    {
        say(screen, tic_color_orange, "commit first: a MERGE joins commits");
        return;
    }

    if(!*gitlink_name(screen->deps.link))
    {
        openPanel(screen, GIT_AUTHOR, GIT_DO_MERGE);
        return;
    }

    tic_git_result result;

    if(!tic_git_merge(repo(screen), screen->target, gitlink_name(screen->deps.link), gitlink_email(screen->deps.link), &result))
        apart(screen, &result);
    else if(result.unchanged)
        sayBranch(screen, tic_color_light_grey, "all of %s is here already", screen->target);
    else if(take(screen, NULL))
    {
        sayBranch(screen, tic_color_light_green, "%s is here now, PUSH sends it", screen->target);
        save(screen);
    }

    screen->stale = true;
}

static void deleteTarget(void* data, bool yes)
{
    GitScreen* screen = data;
    const tic_git_branch* branch = yes && ready(screen) ? targetOf(screen) : NULL;

    if(!branch)
        return;

    if(!branch->here)
    {
        startJob(screen, GITLINK_DELETE, screen->target);
        return;
    }

    tic_git_result result;

    if(tic_git_delete(repo(screen), screen->target, &result))
        sayBranch(screen, tic_color_light_green, branch->there ? "%s is only on the server now" : "%s is gone", screen->target);
    else
        say(screen, tic_color_red, result.error);

    screen->stale = true;
}

void gitscreen_delete(GitScreen* screen, const char* branch)
{
    if(!aim(screen, branch))
        return;

    const tic_git_branch* target = targetOf(screen);

    if(!target)
        sayBranch(screen, tic_color_red, "there is no branch %s", screen->target);
    else if(target->current)
        say(screen, tic_color_orange, "SWITCH to another one first: this is in use");
    else if(!target->here && target->first)
        say(screen, tic_color_orange, "the server opens with this one: it stays there");
    else if(screen->deps.confirm)
    {
        const s32 lost = tic_git_lost(repo(screen), screen->target, !target->here);
        char text[64], name[24], host[16];
        s32 count = 0;

        if(target->here)
            snprintf(text, sizeof text, "DELETE %s?", fit(name, sizeof name, screen->target, 20));
        else
            snprintf(text, sizeof text, "DELETE %s FROM %s?", fit(name, sizeof name, screen->target, 12),
                     fit(host, sizeof host, gitlink_host(screen->deps.link), 13));

        ask(screen, count++, text);
        ask(screen, count++, "");

        if(lost)
        {
            snprintf(text, sizeof text, lost == 1 ? "%d COMMIT IS IN NO OTHER" : "%d COMMITS ARE IN NO OTHER", lost);
            ask(screen, count++, text);
            ask(screen, count++, "BRANCH, AND WILL BE LOST");
        }
        else
            ask(screen, count++, target->here && target->there ? "THE SERVER KEEPS ITS OWN" : "ANOTHER BRANCH HAS ALL OF IT");

        screen->deps.confirm(screen->deps.host, screen->rows, count, deleteTarget, screen);
    }
}

// --- The fields -----------------------------------------------------------------

static bool keys(const GitScreen* screen)
{
    return !screen->view->frame.captured;
}

static bool pointer(const GitScreen* screen)
{
    return !screen->view->frame.pointerOwned;
}

static bool clicked(const GitScreen* screen, tic_rect rect)
{
    return pointer(screen) && mouse_click(&screen->deps.mouse[tic_mouse_left], &rect);
}

static bool over(const GitScreen* screen, tic_rect rect)
{
    return pointer(screen) && mouse_over(screen->tic, &rect);
}

static void append(GitField* field, char c)
{
    const size_t size = strlen(field->text);

    if((u8)c >= ' ' && c != 127 && (s32)size + 1 < field->max)
    {
        field->text[size] = c;
        field->text[size + 1] = '\0';
    }
}

static void backspace(GitField* field)
{
    size_t size = strlen(field->text);

    // a character of UTF-8 goes whole
    while(size && ((u8)field->text[size - 1] & 0xc0) == 0x80)
        size--;

    field->text[size ? size - 1 : 0] = '\0';
}

static void paste(GitField* field)
{
    if(!tic_sys_clipboard_has())
        return;

    char* text = tic_sys_clipboard_get();

    if(!text)
        return;

    // one line, without the blanks a copy brings around it
    const char* from = text + strspn(text, " \t\r\n");
    size_t size = strcspn(from, "\r\n");

    while(size && (from[size - 1] == ' ' || from[size - 1] == '\t'))
        size--;

    for(size_t i = 0; i < size; i++)
        append(field, from[i]);

    tic_sys_clipboard_free(text);
}

// The field with the caret, NULL where nothing is typed.
static GitField* caretField(GitScreen* screen)
{
    switch(screen->panel)
    {
        case GIT_LINK: return &screen->url;
        case GIT_AUTHOR: return screen->focus ? &screen->email : &screen->name;
        case GIT_LOGIN: return NULL;
        case GIT_TOKEN: return &screen->token;
        case GIT_BRANCH: return &screen->label;
        default: return screen->tab == GIT_CHANGES ? &screen->message : NULL;
    }
}

static void clipboardCopy(void* app)
{
    const GitScreen* screen = app;
    const GitField* field = caretField(app);

    // a token goes in and not out
    if(field && !field->hidden && field->text[0])
        tic_sys_clipboard_set(field->text);
    else if(screen->panel == GIT_LOGIN && gitlogin_look(screen->deps.login).state == GITLOGIN_WAITING)
        tic_sys_clipboard_set(gitlogin_look(screen->deps.login).code);
}

static void clipboardCut(void* app)
{
    GitField* field = caretField(app);

    if(field && !field->hidden)
    {
        clipboardCopy(app);
        field->text[0] = '\0';
    }
}

static void clipboardPaste(void* app)
{
    GitField* field = caretField(app);

    if(field)
        paste(field);
}

// the fields keep no history
static void clipboardNothing(void* app)
{
    (void)app;
}

const ClipboardOps GitClipboard = {clipboardCut, clipboardCopy, clipboardPaste, clipboardNothing, clipboardNothing};

static void editField(GitScreen* screen, GitField* field)
{
    if(!keys(screen))
        return;

    if(keyboard_clipboard(screen->tic) == TIC_CLIPBOARD_PASTE)
    {
        paste(field);
        return;
    }

    const char c = keyboard_text(screen->tic);

    // where the system gives no text, a key with ALT reads as a space: the
    // shortcut that opened the screen is not typed in it
    if(c == ' ' && tic_api_key(screen->tic, tic_key_alt))
        return;

    if(c)
        append(field, c);
    else if(keyboard_pressed(screen->tic, tic_key_backspace))
        backspace(field);
}

static void drawField(GitScreen* screen, const GitField* field, s32 x, s32 y, s32 width, bool focused)
{
    tic_mem* tic = screen->tic;

    tic_api_rect(tic, x, y, width, 11, tic_color_black);
    tic_api_rectb(tic, x, y, width, 11, focused ? tic_color_light_grey : tic_color_grey);

    // the end of the text, where the typing is
    const s32 room = (width - 6) / TIC_FONT_WIDTH - 1;
    char text[GITLINK_TOKEN];
    snprintf(text, sizeof text, "%s", field->text);

    if(field->hidden)
        memset(text, '*', strlen(text));

    s32 count = 0;

    for(const char* c = text; *c; c++)
        count += ((u8)*c & 0xc0) != 0x80;

    const char* from = text;

    for(; count > room; count--)
        do
            from++;
        while(((u8)*from & 0xc0) == 0x80);

    tic_api_print(tic, from, x + 3, y + 3, tic_color_white, true, 1, false);

    if(focused && screen->ticks / 16 % 2 == 0)
        tic_api_rect(tic, x + 3 + count * TIC_FONT_WIDTH, y + 2, TIC_FONT_WIDTH - 1, TIC_FONT_HEIGHT + 1, tic_color_white);
}

static s32 tiny(GitScreen* screen, const char* text, s32 x, s32 y, u8 color)
{
    return tic_api_print(screen->tic, text, x, y, color, true, 1, true);
}

static s32 tinyWidth(const char* text)
{
    return (s32)strlen(text) * TIC_ALTFONT_WIDTH;
}

static void upper(char* text)
{
    for(char* c = text; *c; c++)
        if(*c >= 'a' && *c <= 'z')
            *c -= 'a' - 'A';
}

// A button, drawn and asked in one place; true when it was pressed.
static bool button(GitScreen* screen, const char* label, s32 x, s32 y, s32 width, u8 color, bool enabled)
{
    const tic_rect rect = {x, y, width, 11};
    const bool on = enabled && over(screen, rect);

    tic_api_rect(screen->tic, x, y, width, 11, enabled ? color : tic_color_dark_grey);

    if(on)
        tic_api_rectb(screen->tic, x, y, width, 11, tic_color_white);

    const s32 size = (s32)strlen(label) * TIC_FONT_WIDTH;
    tic_api_print(screen->tic, label, x + (width - size + 1) / 2, y + 3, enabled ? tic_color_white : tic_color_grey, true, 1, false);

    return enabled && clicked(screen, rect);
}

// --- The lists ------------------------------------------------------------------

static void clampList(GitScreen* screen, s32 count, s32 rows)
{
    s32* selected = &screen->selected[screen->tab];
    s32* scroll = &screen->scroll[screen->tab];

    *selected = CLAMP(*selected, 0, MAX(count - 1, 0));

    if(*selected < *scroll)
        *scroll = *selected;

    if(*selected >= *scroll + rows)
        *scroll = *selected - rows + 1;

    *scroll = CLAMP(*scroll, 0, MAX(count - rows, 0));
}

static void listTick(GitScreen* screen, s32 y, s32 count, s32 rows)
{
    const tic_rect rect = {0, y, TIC80_WIDTH, rows * ROW};
    s32* selected = &screen->selected[screen->tab];

    if(over(screen, rect))
    {
        const s32 wheel = screen->tic->ram->input.mouse.scrolly;

        if(wheel)
            *selected += wheel > 0 ? -1 : 1;

        const s32 row = (tic_api_mouse(screen->tic).y - y) / ROW + screen->scroll[screen->tab];

        if(row < count && clicked(screen, rect))
            *selected = row;
    }

    if(keys(screen))
    {
        if(keyboard_pressed(screen->tic, tic_key_up))
            --*selected;
        else if(keyboard_pressed(screen->tic, tic_key_down))
            ++*selected;
        else if(keyboard_pressed(screen->tic, tic_key_pageup))
            *selected -= rows;
        else if(keyboard_pressed(screen->tic, tic_key_pagedown))
            *selected += rows;
    }

    clampList(screen, count, rows);
}

static void drawScroll(GitScreen* screen, s32 y, s32 count, s32 rows)
{
    if(count <= rows)
        return;

    const s32 height = rows * ROW;
    const s32 size = MAX(height * rows / count, 3);
    tic_api_rect(screen->tic, TIC80_WIDTH - 1, y + (height - size) * screen->scroll[screen->tab] / (count - rows), 1, size, tic_color_light_grey);
}

// Tiles side by side, in both banks (see matchColors).
static void drawTiles(GitScreen* screen, const tic_tile* const* tiles, s32 count, s32 x, s32 y, s32 step, s32 scale)
{
    for(s32 bank = 0; bank < 2; bank++)
    {
        VBANK(screen->tic, bank)
        {
            for(s32 i = 0; i < count; i++)
                for(s32 row = 0; row < TIC_SPRITESIZE; row++)
                    for(s32 col = 0; col < TIC_SPRITESIZE; col++)
                    {
                        const u8 color = tic_tool_peek4(tiles[i]->data, row * TIC_SPRITESIZE + col);
                        tic_api_rect(screen->tic, x + i * step + col * scale, y + row * scale, scale, scale,
                                     bank ? color : screen->colors[color]);
                    }
        }
    }
}

// A path as the cart's part and what it is called there: "tiles", "sfx", or
// "code" and the script's name.
static void partOf(const char* path, char part[16], const char** name, s32* bank)
{
    static const char Assets[] = "assets/";
    *name = NULL;
    *bank = 0;

    if(strncmp(path, Assets, sizeof Assets - 1) != 0)
    {
        snprintf(part, 16, "%s", tic_script_data_file(path, (s32)strlen(path)) ? "data" : "code");
        *name = path;
        return;
    }

    snprintf(part, 16, "%.15s", path + sizeof Assets - 1);

    char* end = part + strcspn(part, "0123456789.");
    *bank = atoi(end);
    *end = '\0';
}

static const tic_tile* tilesOf(const tic_mem* tic, const char* part, s32 bank)
{
    if(bank < 0 || bank >= TIC_BANKS)
        return NULL;

    return strcmp(part, "tiles") == 0     ? tic->cart.banks[bank].tiles.data
           : strcmp(part, "sprites") == 0 ? tic->cart.banks[bank].sprites.data
                                          : NULL;
}

static void drawChange(GitScreen* screen, const tic_git_change* change, s32 y)
{
    tic_mem* tic = screen->tic;
    char part[16], text[64];
    const char* name;
    s32 bank;
    partOf(change->path, part, &name, &bank);

    const char state[] = {change->state, '\0'};
    tic_api_print(tic, state, MARGIN, y + 2, change->state == 'A' ? tic_color_light_green : change->state == 'D' ? tic_color_red
                                                                                                                 : tic_color_orange,
                  true, 1, false);

    if(bank)
        snprintf(text, sizeof text, "%s %d", part, bank);
    else
        snprintf(text, sizeof text, "%s", part);

    tic_api_print(tic, text, MARGIN + 10, y + 2, tic_color_light_grey, false, 1, false);

    if(name)
    {
        char removed[16] = "";
        s32 x = TIC80_WIDTH - MARGIN;

        if(change->removed)
        {
            snprintf(removed, sizeof removed, "-%d", change->removed);
            x -= (s32)strlen(removed) * TIC_FONT_WIDTH;
            tic_api_print(tic, removed, x, y + 2, tic_color_red, true, 1, false);
            x -= 4;
        }

        if(change->added)
        {
            char added[16];
            snprintf(added, sizeof added, "+%d", change->added);
            x -= (s32)strlen(added) * TIC_FONT_WIDTH;
            tic_api_print(tic, added, x, y + 2, tic_color_light_green, true, 1, false);
        }

        const s32 room = MAX((x - PART - 4) / TIC_FONT_WIDTH, 4);
        snprintf(text, sizeof text, (s32)strlen(name) > room ? "%.*s~" : "%.*s", (s32)strlen(name) > room ? room - 1 : room, name);
        tic_api_print(tic, text, PART, y + 2, tic_color_white, true, 1, false);
        return;
    }

    const tic_tile* tiles = tilesOf(tic, part, bank);
    const s32 shown = MIN(change->rows, TIC_GIT_ROWS);

    if(tiles)
    {
        const tic_tile* changed[TIC_GIT_ROWS];

        for(s32 i = 0; i < shown; i++)
            changed[i] = &tiles[change->row[i]];

        drawTiles(screen, changed, shown, PART, y, 10, 1);

        snprintf(text, sizeof text, "%d %.*s", change->rows, (s32)strlen(part) - (change->rows == 1), part);
    }
    else
    {
        // the rows by number: "#2 #5", or "row 5" for what is a picture
        const bool lines = strcmp(part, "map") == 0 || strcmp(part, "screen") == 0;
        const s32 most = lines ? 1 : 4;
        char* ptr = text;

        for(s32 i = 0; i < MIN(shown, most); i++)
            ptr += snprintf(ptr, text + sizeof text - ptr, lines ? "row %d " : "#%d ", change->row[i]);

        if(change->rows > most)
            snprintf(ptr, text + sizeof text - ptr, "...");

        if(strcmp(part, "lang") != 0 && strcmp(part, "palette") != 0 && strcmp(part, "flags") != 0)
            tic_api_print(tic, text, PART, y + 2, tic_color_white, false, 1, false);

        if(change->cells)
            snprintf(text, sizeof text, "%d %s", change->cells, change->cells == 1 ? "cell" : "cells");
        else if(lines)
            snprintf(text, sizeof text, "%d %s", change->rows, change->rows == 1 ? "row" : "rows");
        else
            text[0] = '\0';
    }

    const s32 width = tic_api_print(tic, text, 0, -TIC_FONT_HEIGHT * 2, tic_color_black, false, 1, false);
    tic_api_print(tic, text, TIC80_WIDTH - MARGIN - width, y + 2, tic_color_light_grey, false, 1, false);
}

static void changesTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    const s32 buttons = l->footer - 15;
    const s32 field = buttons - 15;
    const s32 label = field - 8;
    const s32 rows = (label - l->top - 1) / ROW;
    const bool free = !busy(screen);

    listTick(screen, l->top, screen->changed, rows);

    for(s32 i = 0; i < rows && i + screen->scroll[GIT_CHANGES] < screen->changed; i++)
    {
        const s32 index = i + screen->scroll[GIT_CHANGES];
        const s32 y = l->top + i * ROW;

        if(index == screen->selected[GIT_CHANGES])
            tic_api_rect(tic, 0, y, TIC80_WIDTH, ROW, tic_color_dark_grey);

        drawChange(screen, &screen->changes[index], y);
    }

    drawScroll(screen, l->top, screen->changed, rows);

    if(!screen->changed && free)
        tic_api_print(tic, screen->commits ? "Nothing changed since the last commit." : "The cart is empty.", MARGIN, l->top + 3, tic_color_grey, false, 1, false);

    tiny(screen, "MESSAGE", MARGIN, label, tic_color_grey);

    editField(screen, &screen->message);
    drawField(screen, &screen->message, MARGIN - 1, field, TIC80_WIDTH - 2 * MARGIN + 2, true);

    if(button(screen, "PULL", MARGIN, buttons, 48, tic_color_blue, free))
        gitscreen_pull(screen);

    // "enter" is the message's
    if(button(screen, "COMMIT", 58, buttons, 58, tic_color_green, free) ||
       (free && keys(screen) && (keyboard_pressed_once(tic, tic_key_return) || keyboard_pressed_once(tic, tic_key_numpadenter))))
        gitscreen_commit(screen);

    if(button(screen, "PUSH", 122, buttons, 48, tic_color_orange, free))
        gitscreen_push(screen);

    // who signs, and who the server knows, to be changed
    static const struct
    {
        const char* label;
        GitPanel panel;
    } Links[] = {{"AUTHOR", GIT_AUTHOR}, {"LOGIN", GIT_LOGIN}};

    s32 x = TIC80_WIDTH - MARGIN;

    for(s32 i = COUNT_OF(Links) - 1; i >= 0; i--)
    {
        const s32 width = tinyWidth(Links[i].label);
        x -= width;

        const tic_rect rect = {x - 2, buttons, width + 4, 11};
        tiny(screen, Links[i].label, x, buttons + 3, over(screen, rect) ? tic_color_white : tic_color_grey);

        if(free && clicked(screen, rect))
        {
            if(Links[i].panel == GIT_LOGIN)
                openLogin(screen, GIT_DO_NOTHING, !gitlink_has_token(screen->deps.link));
            else
                openPanel(screen, Links[i].panel, GIT_DO_NOTHING);
        }

        x -= 8;
    }
}

// "now", "5 min", "3 h", "12 d", as a list has room for.
static void ago(s64 seconds, char* out, size_t size)
{
    if(seconds < 60)
        snprintf(out, size, "now");
    else if(seconds < 60 * 60)
        snprintf(out, size, "%d min", (s32)(seconds / 60));
    else if(seconds < 24 * 60 * 60)
        snprintf(out, size, "%d h", (s32)(seconds / (60 * 60)));
    else
        snprintf(out, size, "%d d", (s32)(seconds / (24 * 60 * 60)));
}

static void historyTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    const s32 buttons = l->footer - 15;
    const s32 rows = (buttons - l->top - 2) / ROW;

    listTick(screen, l->top, screen->commits, rows);

    for(s32 i = 0; i < rows && i + screen->scroll[GIT_HISTORY] < screen->commits; i++)
    {
        const s32 index = i + screen->scroll[GIT_HISTORY];
        const s32 y = l->top + i * ROW;
        const tic_git_entry* entry = &screen->log[index];

        if(index == screen->selected[GIT_HISTORY])
            tic_api_rect(tic, 0, y, TIC80_WIDTH, ROW, tic_color_dark_grey);

        // the open version, and the commits origin does not have
        const bool open = screen->old ? strcmp(entry->id, screen->version.id) == 0 : !unsaved(screen) && index == 0;

        char text[64];
        snprintf(text, sizeof text, "%.7s", entry->id);
        tiny(screen, text, MARGIN, y + 2, open ? tic_color_yellow : index < screen->ahead ? tic_color_light_green
                                                                                          : tic_color_light_grey);

        char when[16];
        ago(seconds(screen) - entry->time, when, sizeof when);
        snprintf(text, sizeof text, "%.14s %6s", entry->author, when);

        s32 width = 0;

        for(const char* c = text; *c; c++)
            width += ((u8)*c & 0xc0) != 0x80 ? TIC_ALTFONT_WIDTH : 0;

        tiny(screen, text, TIC80_WIDTH - MARGIN - width, y + 2, tic_color_grey);

        tic_api_clip(tic, 36, y, TIC80_WIDTH - MARGIN - width - 40, ROW);
        tic_api_print(tic, entry->summary, 36, y + 2, tic_color_white, false, 1, false);
        tic_api_clip(tic, 0, 0, TIC80_WIDTH, TIC80_HEIGHT);
    }

    drawScroll(screen, l->top, screen->commits, rows);

    if(!screen->commits)
        tic_api_print(tic, "No commit yet.", MARGIN, l->top + 3, tic_color_grey, false, 1, false);

    if(button(screen, "OPEN THIS VERSION", MARGIN, buttons, 112, tic_color_blue, screen->commits && !busy(screen)) ||
       (screen->commits && keys(screen) && keyboard_pressed_once(tic, tic_key_return)))
        gitscreen_open_version(screen);
}

static void drawBranch(GitScreen* screen, const tic_git_branch* branch, s32 y)
{
    tic_mem* tic = screen->tic;
    char text[TIC_GIT_BRANCH];

    if(branch->current)
        tic_api_print(tic, "*", MARGIN, y + 2, tic_color_yellow, true, 1, false);

    // from the right: how old it is, what a merge of it brings, and the one
    // place it is in when it is not in both
    s32 x = TIC80_WIDTH - MARGIN;

    if(branch->time)
    {
        ago(seconds(screen) - branch->time, text, sizeof text);
        tiny(screen, text, x - tinyWidth(text), y + 2, tic_color_grey);
    }

    x -= 7 * TIC_ALTFONT_WIDTH;

    if(!branch->current)
    {
        snprintf(text, sizeof text, "+%d", branch->news);
        tiny(screen, text, x - tinyWidth(text), y + 2, branch->news ? tic_color_light_green : tic_color_grey);
    }

    x -= 5 * TIC_ALTFONT_WIDTH;

    if(!branch->there)
        snprintf(text, sizeof text, "NOT SENT");
    else if(!branch->here)
    {
        fit(text, sizeof text, gitlink_host(screen->deps.link), 14);
        upper(text);
    }
    else
        snprintf(text, sizeof text, "%s", branch->first ? "DEFAULT" : "");

    x -= tinyWidth(text);
    tiny(screen, text, x, y + 2, !branch->there ? tic_color_orange : branch->here ? tic_color_grey
                                                                                  : tic_color_light_blue);

    const s32 name = MARGIN + 10;
    fit(text, sizeof text, branch->name, (x - name - 4) / TIC_FONT_WIDTH);
    tic_api_print(tic, text, name, y + 2, branch->current ? tic_color_yellow : tic_color_white, true, 1, false);
}

static void branchesTick(GitScreen* screen, const Layout* l)
{
    static const char* const Hint[] =
        {
            "A BRANCH IS ANOTHER LINE OF VERSIONS OF THE CART: TRY",
            "SOMETHING IN A NEW ONE, AND MERGE IT IF IT WORKS. A PULL",
            "BRINGS THE BRANCHES THE OTHER DEVICES SENT.",
        };

    tic_mem* tic = screen->tic;
    const s32 buttons = l->footer - 15;
    const s32 label = buttons - 8;
    const s32 rows = (label - l->top - 1) / ROW;

    listTick(screen, l->top, screen->branches, rows);

    for(s32 i = 0; i < rows && i + screen->scroll[GIT_BRANCHES] < screen->branches; i++)
    {
        const s32 index = i + screen->scroll[GIT_BRANCHES];
        const s32 y = l->top + i * ROW;

        if(index == screen->selected[GIT_BRANCHES])
            tic_api_rect(tic, 0, y, TIC80_WIDTH, ROW, tic_color_dark_grey);

        drawBranch(screen, &screen->branch[index], y);
    }

    drawScroll(screen, l->top, screen->branches, rows);

    if(screen->branches == 1)
        for(s32 i = 0; i < COUNT_OF(Hint); i++)
            tiny(screen, Hint[i], MARGIN, l->top + 14 + i * 8, tic_color_grey);

    const bool free = !busy(screen) && screen->branches;
    const tic_git_branch* branch = &screen->branch[screen->selected[GIT_BRANCHES]];
    const bool other = free && !branch->current;
    char text[64], name[24];

    // what the buttons do with the one selected
    fit(name, sizeof name, screen->current, 20);

    if(!other)
        snprintf(text, sizeof text, "COMMIT, PULL AND PUSH ARE FOR THE ONE IN USE");
    else if(branch->news)
        snprintf(text, sizeof text, branch->news == 1 ? "MERGE BRINGS %d COMMIT TO %s" : "MERGE BRINGS %d COMMITS TO %s", branch->news, name);
    else
        snprintf(text, sizeof text, "ALL OF IT IS IN %s ALREADY", name);

    tiny(screen, text, MARGIN, label, tic_color_grey);

    if(button(screen, "SWITCH", MARGIN, buttons, 52, tic_color_blue, other) ||
       (other && keys(screen) && keyboard_pressed_once(tic, tic_key_return)))
        gitscreen_switch(screen, branch->name);

    if(button(screen, "MERGE", 60, buttons, 46, tic_color_green, other))
        gitscreen_merge(screen, branch->name);

    if(button(screen, "NEW", 110, buttons, 34, tic_color_orange, free))
        openPanel(screen, GIT_BRANCH, GIT_DO_NOTHING);

    if(button(screen, "DELETE", 148, buttons, 52, tic_color_red, other) ||
       (other && keys(screen) && keyboard_pressed_once(tic, tic_key_delete)))
        gitscreen_delete(screen, branch->name);
}

// One side of a clash, in the space the tab has for it.
static void drawSide(GitScreen* screen, const tic_git_clash* clash, bool mine, tic_rect rect)
{
    tic_mem* tic = screen->tic;
    const char* text = mine ? clash->mine : clash->theirs;
    const s32 size = mine ? clash->mineSize : clash->theirsSize;
    const char* other = mine ? clash->theirs : clash->mine;
    const s32 otherSize = mine ? clash->theirsSize : clash->mineSize;

    char part[16];
    const char* name;
    s32 bank;
    partOf(clash->path, part, &name, &bank);

    if(!text)
    {
        tic_api_print(tic, "(removed)", rect.x + 3, rect.y + 3, tic_color_red, false, 1, false);
        return;
    }

    if(tilesOf(tic, part, bank))
    {
        tic_tile tile = {{0}};

        if(size >= (s32)sizeof tile * 2)
            tic_tool_str2buf(text, sizeof tile * 2, &tile, true);

        const s32 side = TIC_SPRITESIZE * TILE_SCALE;
        const s32 x = rect.x + (rect.w - side) / 2;
        const s32 y = rect.y + (rect.h - side) / 2;
        drawTiles(screen, &(const tic_tile*){&tile}, 1, x, y, 0, TILE_SCALE);
        tic_api_rectb(tic, x - 1, y - 1, side + 2, side + 2, tic_color_light_grey);
        return;
    }

    if(strcmp(part, "map") == 0)
    {
        // the cells from the first the two do not agree on
        s32 first = 0;

        while(first + 1 < size && first + 1 < otherSize && memcmp(text + first, other + first, 2) == 0)
            first += 2;

        char where[32];
        snprintf(where, sizeof where, "from x %d", first / 2);
        tiny(screen, where, rect.x + 3, rect.y + 3, tic_color_grey);

        const tic_tile* cells[TIC80_WIDTH / TIC_SPRITESIZE];
        s32 count = 0;

        for(; count < (rect.w - 6) / TIC_SPRITESIZE; count++)
        {
            u8 cell = 0;

            if(first + count * 2 + 1 < size)
                tic_tool_str2buf(text + first + count * 2, 2, &cell, true);
            else if(first / 2 + count >= TIC_MAP_WIDTH)
                break;

            cells[count] = &tic->cart.banks[bank].tiles.data[cell];
        }

        drawTiles(screen, cells, count, rect.x + 3, rect.y + 14, TIC_SPRITESIZE, 1);
        return;
    }

    // text: a script's lines as they are, a part's digits wrapped
    const s32 columns = (rect.w - 6) / TIC_ALTFONT_WIDTH;
    const s32 lines = (rect.h - 4) / (TIC_FONT_HEIGHT + 1);
    const char* at = text;

    for(s32 row = 0; row < lines && at < text + size; row++)
    {
        const char* end = memchr(at, '\n', text + size - at);
        const s32 length = (s32)((end ? end : text + size) - at);
        const s32 shown = MIN(length, columns);

        char line[96];
        snprintf(line, sizeof line, "%.*s", MIN(shown, (s32)sizeof line - 1), at);

        for(char* c = line; *c; c++)
            if(*c == '\t')
                *c = ' ';

        const bool more = row == lines - 1 && (length > shown || (end && end + 1 < text + size));
        tiny(screen, more ? "..." : line, rect.x + 3, rect.y + 3 + row * (TIC_FONT_HEIGHT + 1), tic_color_white);

        at = name && end ? end + 1 : at + MAX(name ? length : shown, 1);
    }
}

static void conflictsTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    tic_git* git = repo(screen);
    s32 count = 0;
    tic_git_clash* clashes = git ? tic_git_clashes(git, &count) : NULL;

    const s32 rows = 2;

    if(!count)
    {
        tic_api_print(tic, "Nothing to choose.", MARGIN, l->top + 3, tic_color_grey, false, 1, false);
        tiny(screen, "WHAT A PULL OR A MERGE CAN'T JOIN SHOWS HERE, TO KEEP", MARGIN, l->top + 14, tic_color_grey);
        tiny(screen, "ONE SIDE.", MARGIN, l->top + 22, tic_color_grey);
        return;
    }

    listTick(screen, l->top, count, rows);

    s32 left = 0;

    for(s32 i = 0; i < count; i++)
        left += clashes[i].side == TIC_GIT_UNDECIDED;

    for(s32 i = 0; i < rows && i + screen->scroll[GIT_CONFLICTS] < count; i++)
    {
        const s32 index = i + screen->scroll[GIT_CONFLICTS];
        const s32 y = l->top + i * ROW;
        const tic_git_clash* clash = &clashes[index];

        if(index == screen->selected[GIT_CONFLICTS])
            tic_api_rect(tic, 0, y, TIC80_WIDTH, ROW, tic_color_dark_grey);

        char part[16], text[96];
        const char* name;
        s32 bank;
        partOf(clash->path, part, &name, &bank);

        const bool open = clash->side == TIC_GIT_UNDECIDED;
        tic_api_print(tic, open ? "!" : clash->side == TIC_GIT_MINE ? "<"
                                                                    : ">",
                      MARGIN, y + 2, open ? tic_color_red : tic_color_light_green, true, 1, false);

        if(bank)
            snprintf(text, sizeof text, "%s %d", part, bank);
        else
            snprintf(text, sizeof text, "%s", part);

        tic_api_print(tic, text, MARGIN + 10, y + 2, tic_color_light_grey, false, 1, false);

        if(!name)
            snprintf(text, sizeof text, strcmp(part, "map") == 0 || strcmp(part, "screen") == 0 ? "row %d" : "#%03d", clash->row);
        else if(clash->lines > 1)
            snprintf(text, sizeof text, "%.*s %d-%d", TIC_TREE_PATH, name, clash->line, clash->line + clash->lines - 1);
        else if(clash->mine && clash->theirs)
            snprintf(text, sizeof text, "%.*s %d", TIC_TREE_PATH, name, clash->line);
        else
            snprintf(text, sizeof text, "%.*s", TIC_TREE_PATH, name);

        tic_api_print(tic, text, PART, y + 2, tic_color_white, false, 1, false);
    }

    drawScroll(screen, l->top, count, rows);

    const s32 line = l->top + rows * ROW + 1;
    tic_api_line(tic, 0, (float)line, TIC80_WIDTH, (float)line, tic_color_dark_grey);

    tic_git_clash* clash = &clashes[screen->selected[GIT_CONFLICTS]];
    const s32 half = TIC80_WIDTH / 2;
    const s32 bottom = l->footer - 13;

    static const char* const Sides[] = {"MINE", "THEIRS"};

    for(s32 side = 0; side < 2; side++)
    {
        const tic_git_side value = side ? TIC_GIT_THEIRS : TIC_GIT_MINE;
        const bool kept = clash->side == value;
        const s32 x = side * half;
        const s32 title = (s32)strlen(Sides[side]) * TIC_FONT_WIDTH;

        tic_api_print(tic, Sides[side], x + (half - title) / 2, line + 3, kept ? tic_color_light_green : tic_color_light_grey, true, 1, false);
        drawSide(screen, clash, !side, (tic_rect){x + 2, line + 10, half - 4, bottom - line - 11});

        if(button(screen, kept ? "KEPT" : "KEEP", x + (half - 44) / 2, bottom, 44, kept ? tic_color_dark_green : tic_color_green, true) ||
           (keys(screen) && keyboard_pressed_once(tic, side ? tic_key_right : tic_key_left)))
        {
            left -= clash->side == TIC_GIT_UNDECIDED;
            clash->side = value;

            // on to the next one without a side
            for(s32 i = 1; i < count; i++)
            {
                const s32 next = (screen->selected[GIT_CONFLICTS] + i) % count;

                if(clashes[next].side == TIC_GIT_UNDECIDED)
                {
                    screen->selected[GIT_CONFLICTS] = next;
                    break;
                }
            }

            char text[64];
            snprintf(text, sizeof text, "%d of %d to choose", left, count);
            say(screen, left ? tic_color_light_grey : tic_color_light_green, left ? text : "every one has a side");
            break;
        }
    }

    static const char Finish[] = "FINISH MERGE";
    const s32 width = tinyWidth(Finish);
    const tic_rect rect = {TIC80_WIDTH - MARGIN - width - 3, l->footer - 1, width + 6, 9};

    if(!left)
        tic_api_rect(tic, rect.x, rect.y, rect.w, rect.h, over(screen, rect) ? tic_color_green : tic_color_dark_green);

    tiny(screen, Finish, rect.x + 3, rect.y + 2, left ? tic_color_dark_grey : tic_color_white);

    if(!left && (clicked(screen, rect) || (keys(screen) && keyboard_pressed_once(tic, tic_key_return))))
        gitscreen_finish(screen);
}

// --- The panels -----------------------------------------------------------------

static void resume(GitScreen* screen)
{
    const GitAction after = screen->after;
    closePanel(screen);
    say(screen, tic_color_light_grey, "");
    memcpy(screen->target, screen->held, sizeof screen->target);

    switch(after)
    {
        case GIT_DO_COMMIT: gitscreen_commit(screen); break;
        case GIT_DO_PULL: pull(screen); break;
        case GIT_DO_PUSH: gitscreen_push(screen); break;
        case GIT_DO_MERGE: gitscreen_merge(screen, screen->target); break;
        case GIT_DO_DELETE: deleteTarget(screen, true); break;
        default: break;
    }
}

static void acceptPanel(GitScreen* screen)
{
    switch(screen->panel)
    {
        case GIT_LINK:
        {
            char url[GITLINK_URL];
            snprintf(url, sizeof url, "%.*s", GITLINK_URL - 1, screen->url.text);

            if(!gitlink_url_ok(screen->deps.link, url))
                say(screen, tic_color_red, "an https:// address, without a password in it");
            else if(!gitscreen_put_repo_line(screen->tic->cart.code.data, CODE_BYTES, screen->view->script, url))
                say(screen, tic_color_red, "no room in the code for the repo line");
            else
            {
                say(screen, tic_color_light_green, "linked, the code has a \"repo:\" line now");
                closePanel(screen);
                screen->stale = true;

                if(screen->deps.loaded)
                    screen->deps.loaded(screen->deps.host);
            }
            break;
        }

        case GIT_AUTHOR:
            if(gitlink_set_author(screen->deps.link, screen->name.text, screen->email.text))
                resume(screen);
            else
                say(screen, tic_color_red, "a commit needs a name and an email");
            break;

        case GIT_TOKEN:
            if(gitlink_set_token(screen->deps.link, screen->token.text))
            {
                const bool gone = !screen->token.text[0];

                if(gone)
                    screen->after = GIT_DO_NOTHING;

                resume(screen);

                if(gone)
                    say(screen, tic_color_light_grey, "no token for this server");
            }
            else
                say(screen, tic_color_red, "that is not a token");
            break;

        case GIT_BRANCH:
            if(gitscreen_create(screen, screen->label.text))
                closePanel(screen);
            break;

        default: break;
    }
}

// Where a server makes tokens, for the ones most used.
static const char* tokenPage(const char* host)
{
    return strcmp(host, "github.com") == 0     ? "https://github.com/settings/tokens"
           : strcmp(host, "gitlab.com") == 0   ? "https://gitlab.com/-/user_settings/personal_access_tokens"
           : strcmp(host, "codeberg.org") == 0 ? "https://codeberg.org/user/settings/applications"
                                               : NULL;
}

static void center(GitScreen* screen, const char* text, s32 y, u8 color, bool alt)
{
    const s32 width = (s32)strlen(text) * (alt ? TIC_ALTFONT_WIDTH : TIC_FONT_WIDTH);
    tic_api_print(screen->tic, text, (TIC80_WIDTH - width) / 2, y, color, true, 1, alt);
}

// The login by a code: the person has it here, and types it on the server's
// page, on this device or on another.
static void loginTick(GitScreen* screen, const tic_rect* box)
{
    static const char Https[] = "https://";
    static const char* const Dots[] = {"", ".", "..", "..."};

    tic_mem* tic = screen->tic;
    tic_gitlink* link = screen->deps.link;
    const gitlogin_view view = gitlogin_look(screen->deps.login);
    const char* host = gitlink_host(link);
    const GitAction after = screen->after;

    // the cart may have gone to another server meanwhile: this login is not
    // for that one
    if(!byCode(screen) || (view.state != GITLOGIN_NOTHING && strcmp(view.host, host) != 0))
    {
        closePanel(screen);
        return;
    }

    if(view.state == GITLOGIN_DONE)
    {
        gitlink_set_token(link, view.token);
        resume(screen);

        if(after == GIT_DO_NOTHING)
            say(screen, tic_color_light_green, "signed in");

        return;
    }

    const s32 left = box->x + 8;
    const s32 right = box->x + box->w - 8;
    const s32 buttons = box->y + box->h - 15;
    const s32 y = box->y + 6;
    const bool enter = keys(screen) && (keyboard_pressed_once(tic, tic_key_return) || keyboard_pressed_once(tic, tic_key_numpadenter));
    char text[96], line[56];

    snprintf(text, sizeof text, "SIGN IN TO %.24s", host);
    upper(text);
    center(screen, text, y, tic_color_white, false);

    switch(view.state)
    {
        case GITLOGIN_ASKING:
            snprintf(text, sizeof text, "ASKING FOR A CODE%-3s", Dots[screen->ticks / 15 % 4]);
            center(screen, text, y + 26, tic_color_light_grey, true);
            break;

        case GITLOGIN_WAITING:
        {
            const s32 width = (s32)strlen(view.code) * TIC_FONT_WIDTH * 2;

            center(screen, "HERE OR ON ANOTHER DEVICE, OPEN", y + 11, tic_color_light_grey, true);
            center(screen, fit(line, sizeof line, view.page + sizeof Https - 1, box->w / TIC_FONT_WIDTH - 2), y + 19, tic_color_white, false);
            center(screen, "AND TYPE THIS CODE", y + 29, tic_color_light_grey, true);
            tic_api_print(tic, view.code, (TIC80_WIDTH - width) / 2, y + 37, tic_color_yellow, true, 2, false);

            snprintf(text, sizeof text, "WAITING FOR YOU THERE%-3s %d:%02d LEFT", Dots[screen->ticks / 15 % 4], view.left / 60, view.left % 60);
            center(screen, text, y + 53, tic_color_light_grey, true);
            center(screen, view.all ? "IT WILL WRITE TO PRIVATE REPOSITORIES TOO" : "IT WILL WRITE TO PUBLIC REPOSITORIES ONLY",
                   y + 61, tic_color_light_grey, true);

            if(button(screen, screen->deps.openPage ? "COPY AND OPEN" : "COPY", left, buttons, 88, tic_color_green, true) || enter)
            {
                tic_sys_clipboard_set(view.code);

                if(screen->deps.openPage)
                    screen->deps.openPage(screen->deps.host, view.page);

                say(screen, tic_color_light_green, "the code is copied: paste it on the page");
            }
            break;
        }

        case GITLOGIN_FAILED:
            snprintf(text, sizeof text, "%s", view.error);
            upper(text);
            center(screen, fit(line, sizeof line, text, box->w / TIC_ALTFONT_WIDTH - 2), y + 26, tic_color_orange, true);
            say(screen, tic_color_light_grey, "");

            if(button(screen, "TRY AGAIN", left, buttons, 88, tic_color_green, true) || enter)
                askCode(screen);
            break;

        default:
            center(screen, "THIS DEVICE IS SIGNED IN.", y + 16, tic_color_light_grey, true);
            center(screen, "A NEW CODE IS FOR ANOTHER ACCOUNT, OR FOR A", y + 28, tic_color_light_grey, true);
            center(screen, "REPOSITORY THAT THIS LOGIN CAN'T SEE.", y + 35, tic_color_light_grey, true);

            if(button(screen, "NEW CODE", left, buttons, 58, tic_color_green, true) || enter)
                askCode(screen);

            if(button(screen, "SIGN OUT", left + 62, buttons, 58, tic_color_orange, true))
            {
                gitlink_set_token(link, "");
                closePanel(screen);
                say(screen, tic_color_light_grey, "signed out on this device");
                return;
            }
            break;
    }

    // at the right, where nothing takes their place when the code comes
    if(view.state != GITLOGIN_NOTHING && button(screen, "TOKEN", right - 90, buttons, 40, tic_color_blue, true))
        openPanel(screen, GIT_TOKEN, after);
    else if(button(screen, "CANCEL", right - 46, buttons, 46, tic_color_grey, true))
    {
        closePanel(screen);
        say(screen, tic_color_light_grey, "");
    }
}

static void panelTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    const tic_rect box = {14, l->top + 2, TIC80_WIDTH - 28, l->footer - l->top - 7};
    const s32 x = box.x + 8;
    const s32 width = box.w - 16;
    const s32 buttons = box.y + box.h - 15;
    s32 y = box.y + 6;

    tic_api_rect(tic, box.x, box.y, box.w, box.h, tic_color_dark_grey);
    tic_api_rectb(tic, box.x, box.y, box.w, box.h, tic_color_light_grey);

    if(screen->panel == GIT_LOGIN)
    {
        loginTick(screen, &box);
        return;
    }

    GitField* fields[2] = {NULL, NULL};
    const char* labels[2] = {NULL, NULL};
    const char* page = NULL;
    char text[96];

    switch(screen->panel)
    {
        case GIT_LINK:
            center(screen, "LINK THIS CART TO A REPOSITORY", y, tic_color_white, false);
            center(screen, "MAKE AN EMPTY ONE ON GITHUB, GITLAB OR CODEBERG,", y + 12, tic_color_light_grey, true);
            center(screen, "OR TAKE ONE THAT HAS A CART, AND PUT ITS ADDRESS", y + 19, tic_color_light_grey, true);
            fields[0] = &screen->url;
            labels[0] = "HTTPS:// ADDRESS";
            y += 32;
            break;

        case GIT_AUTHOR:
            center(screen, "WHO SIGNS THE COMMITS?", y, tic_color_white, false);
            center(screen, "BOTH SHOW IN EACH COMMIT, TO ALL WHO SEE THE REPO", y + 10, tic_color_light_grey, true);
            fields[0] = &screen->name;
            labels[0] = "NAME";
            fields[1] = &screen->email;
            labels[1] = "EMAIL";
            y += 18;
            break;

        case GIT_TOKEN:
            snprintf(text, sizeof text, "SIGN IN TO %.24s", gitlink_host(screen->deps.link));

            upper(text);
            center(screen, text, y, tic_color_white, false);
            center(screen, "PASTE A TOKEN THAT CAN WRITE TO THE REPOSITORY.", y + 12, tic_color_light_grey, true);
            center(screen, "IT STAYS ON THIS DEVICE, FOR THIS SERVER ONLY.", y + 19, tic_color_light_grey, true);
            fields[0] = &screen->token;
            labels[0] = gitlink_has_token(screen->deps.link) ? "NEW TOKEN (EMPTY FORGETS THE ONE KEPT)" : "TOKEN";
            page = screen->deps.openPage ? tokenPage(gitlink_host(screen->deps.link)) : NULL;
            y += 32;
            break;

        case GIT_BRANCH:
            if(screen->old)
                snprintf(text, sizeof text, "IT STARTS FROM THE VERSION THAT IS OPEN, %.7s,", screen->version.id);
            else
            {
                char name[24];
                snprintf(text, sizeof text, "IT STARTS FROM THE LAST COMMIT OF %s,", fit(name, sizeof name, screen->current, 14));
            }

            center(screen, "A NEW BRANCH", y, tic_color_white, false);
            center(screen, text, y + 12, tic_color_light_grey, true);
            center(screen, "AND THE CART GOES ON TO IT AS IT IS NOW.", y + 19, tic_color_light_grey, true);
            fields[0] = &screen->label;
            labels[0] = "NAME";
            y += 32;
            break;

        default: break;
    }

    const s32 count = fields[1] ? 2 : 1;
    screen->focus = CLAMP(screen->focus, 0, count - 1);

    for(s32 i = 0; i < count && fields[i]; i++)
    {
        tiny(screen, labels[i], x, y, tic_color_light_grey);
        drawField(screen, fields[i], x, y + 7, width, i == screen->focus);

        if(clicked(screen, (tic_rect){x, y + 7, width, 11}))
            screen->focus = i;

        y += 21;
    }

    if(fields[0])
        editField(screen, fields[screen->focus]);

    s32 at = x;
    const bool accept = button(screen, "OK", at, buttons, 30, tic_color_green, true);
    at += 34;

    if(button(screen, "PASTE", at, buttons, 40, tic_color_blue, tic_sys_clipboard_has()) && fields[0])
    {
        fields[screen->focus]->text[0] = '\0';
        paste(fields[screen->focus]);
    }

    at += 44;

    if(page)
    {
        if(button(screen, "GET ONE", at, buttons, 52, tic_color_grey, true))
            screen->deps.openPage(screen->deps.host, page);

        at += 56;
    }

    // a cart with no repository has nothing under the panel
    const bool cancel = screen->panel != GIT_LINK && button(screen, "CANCEL", at, buttons, 46, tic_color_grey, true);

    if(keys(screen))
    {
        if(keyboard_pressed_once(tic, tic_key_tab) || keyboard_pressed_once(tic, tic_key_down) || keyboard_pressed_once(tic, tic_key_up))
            screen->focus = (screen->focus + 1) % count;
        else if(keyboard_pressed_once(tic, tic_key_return) || keyboard_pressed_once(tic, tic_key_numpadenter))
        {
            // on to the field that is still empty
            if(screen->focus + 1 < count && !fields[screen->focus + 1]->text[0])
                screen->focus++;
            else
            {
                acceptPanel(screen);
                return;
            }
        }
    }

    if(accept)
        acceptPanel(screen);
    else if(cancel)
    {
        closePanel(screen);
        say(screen, tic_color_light_grey, "");
    }
}

bool gitscreen_escape(GitScreen* screen)
{
    if(screen->panel == GIT_NO_PANEL || screen->panel == GIT_LINK)
        return false;

    closePanel(screen);
    say(screen, tic_color_light_grey, "");
    return true;
}

// --- The frame ------------------------------------------------------------------

static void drawArrow(tic_mem* tic, s32 x, s32 y, bool up, u8 color)
{
    for(s32 i = 0; i < 3; i++)
        tic_api_rect(tic, x + 2 - i, up ? y + i : y + 2 - i, 1 + i * 2, 1, color);
}

static void setTab(GitScreen* screen, GitTab tab)
{
    screen->tab = tab;

    if(!busy(screen))
        say(screen, tic_color_light_grey, "");
}

static void barTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    tic_api_rect(tic, 0, l->bar, TIC80_WIDTH, 10, tic_color_dark_grey);

    const char* url = gitlink_url(screen->deps.link);

    if(!*url)
    {
        tic_api_print(tic, "no repository", MARGIN, l->bar + 2, tic_color_light_grey, false, 1, false);
        return;
    }

    // the commits to send, and the ones to take; a branch that is not there
    // yet is to be sent even with none
    const s32 counts[] = {screen->behind, screen->ahead};
    const bool some[] = {screen->behind, screen->ahead || (screen->commits && !screen->there)};
    s32 right = TIC80_WIDTH - MARGIN;
    char text[64];

    for(s32 i = 0; i < 2; i++)
    {
        snprintf(text, sizeof text, "%d", counts[i]);
        right -= tinyWidth(text);
        tiny(screen, text, right, l->bar + 3, some[i] ? tic_color_white : tic_color_grey);
        right -= 6;
        drawArrow(tic, right, l->bar + 4, i, some[i] ? (i ? tic_color_light_green : tic_color_orange) : tic_color_grey);
        right -= 6;
    }

    // the branch, which opens the list of them, and the address in what is left
    fit(text, sizeof text, screen->current, 16);
    const s32 x = MARGIN + tic_api_print(tic, text, 0, -TIC_FONT_HEIGHT * 2, tic_color_black, false, 1, false) + 6;
    const tic_rect name = {0, l->bar, x - 2, 10};
    const bool open = screen->panel == GIT_NO_PANEL;

    tic_api_print(tic, text, MARGIN, l->bar + 2, open && over(screen, name) ? tic_color_yellow : tic_color_white, false, 1, false);

    if(open && clicked(screen, name))
        setTab(screen, GIT_BRANCHES);

    if(strncmp(url, "https://", 8) == 0)
        url += 8;

    tiny(screen, fit(text, sizeof text, url, (right - x) / TIC_ALTFONT_WIDTH), x, l->bar + 3, tic_color_light_grey);
}

static void tabsTick(GitScreen* screen, const Layout* l)
{
    tic_mem* tic = screen->tic;
    s32 x = 2, clashes = 0;
    tic_git* git = repo(screen);

    if(git)
        tic_git_clashes(git, &clashes);

    const bool open = *gitlink_url(screen->deps.link) && screen->panel == GIT_NO_PANEL;

    for(s32 i = 0; i < GIT_TABS; i++)
    {
        char text[24];

        if(i == GIT_CONFLICTS)
            snprintf(text, sizeof text, "%s %d", TabNames[i], clashes);
        else
            snprintf(text, sizeof text, "%s", TabNames[i]);

        const s32 width = (s32)strlen(text) * TIC_FONT_WIDTH + 4;
        const bool active = (s32)screen->tab == i;

        tic_api_rect(tic, x, l->tabs, width, 9, active ? tic_color_white : tic_color_dark_grey);
        tic_api_print(tic, text, x + 3, l->tabs + 2, active ? tic_color_black : clashes && i == GIT_CONFLICTS ? tic_color_orange
                                                                                                              : tic_color_light_grey,
                      true, 1, false);

        if(open && clicked(screen, (tic_rect){x, l->tabs, width, 9}))
            setTab(screen, i);

        x += width + 2;
    }

    tic_api_line(tic, 0, (float)(l->tabs + 9), TIC80_WIDTH, (float)(l->tabs + 9), tic_color_white);

    if(open && keys(screen) && keyboard_pressed_once(tic, tic_key_tab))
        setTab(screen, (screen->tab + (tic_api_key(tic, tic_key_shift) ? GIT_TABS - 1 : 1)) % GIT_TABS);
}

static void drawFooter(GitScreen* screen, const Layout* l)
{
    char text[TIC_GIT_ERROR];
    u8 color = screen->status.color;

    if(busy(screen))
    {
        static const char* const Dots[] = {"", ".", "..", "..."};
        const gitlink_job job = gitlink_running(screen->deps.link);
        snprintf(text, sizeof text, "%s %s%s", job == GITLINK_PULL ? "pulling from" : job == GITLINK_PUSH ? "pushing to"
                                                                                                          : "deleting on",
                 gitlink_host(screen->deps.link), Dots[screen->ticks / 15 % 4]);
        color = tic_color_light_grey;
    }
    else if(screen->status.text[0])
        snprintf(text, sizeof text, "%s", screen->status.text);
    else if(screen->old && screen->tab == GIT_CHANGES && screen->panel == GIT_NO_PANEL)
    {
        snprintf(text, sizeof text, "this is version %.7s, a PULL brings the last", screen->version.id);
        color = tic_color_yellow;
    }
    else
        return;

    const s32 room = (screen->tab == GIT_CONFLICTS && screen->panel == GIT_NO_PANEL ? 170 : TIC80_WIDTH - 2 * MARGIN) / TIC_ALTFONT_WIDTH;

    if((s32)strlen(text) > room)
    {
        text[room - 1] = '~';
        text[room] = '\0';
    }

    tiny(screen, text, MARGIN, l->footer + 1, color);
}

void gitscreen_tick(GitScreen* screen)
{
    if(!screen->view)
        return;

    poll(screen);

    if(screen->panel == GIT_LOGIN)
        gitlogin_update(screen->deps.login, seconds(screen));

    if(screen->stale)
        look(screen);

    const Layout l = layout(screen);

    VBANK(screen->tic, 1)
    {
        tic_api_cls(screen->tic, screen->tic->ram->vram.vars.clear = screen->clear);
        screen->tic->ram->vram.palette = *tilePalette(screen);
    }

    tic_api_rect(screen->tic, 0, screen->view->editorTop, TIC80_WIDTH, TIC80_HEIGHT - screen->view->editorTop, tic_color_black);

    barTick(screen, &l);
    tabsTick(screen, &l);

    if(screen->panel != GIT_NO_PANEL)
        panelTick(screen, &l);
    else
        switch(screen->tab)
        {
            case GIT_CHANGES: changesTick(screen, &l); break;
            case GIT_HISTORY: historyTick(screen, &l); break;
            case GIT_BRANCHES: branchesTick(screen, &l); break;
            default: conflictsTick(screen, &l); break;
        }

    drawFooter(screen, &l);

    // the letters typed where there is no field are not a field's later
    if(!caretField(screen) && keys(screen))
        keyboard_text(screen->tic);

    screen->ticks++;
}

void gitscreen_enter(GitScreen* screen)
{
    screen->stale = true;

    // to a pull over the cart as it was
    screen->agreed = false;

    if(!busy(screen) && screen->panel == GIT_NO_PANEL)
        say(screen, tic_color_light_grey, "");
}

void gitscreen_set_view(GitScreen* screen, const GitView* view)
{
    screen->view = view;
}

void initGitScreen(GitScreen* screen, const GitDeps* deps)
{
    *screen = (GitScreen){
        .deps = *deps,
        .tic = deps->tic,
        .stale = true,
        .message = {.max = 120},
        .url = {.max = GITLINK_URL},
        .name = {.max = GITLINK_NAME},
        .email = {.max = GITLINK_NAME},
        .token = {.max = GITLINK_TOKEN, .hidden = true},
        .label = {.max = 64},
    };

    dropCode(screen);
}

void freeGitScreen(GitScreen* screen)
{
    free(screen);
}
