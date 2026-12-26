/* The git screen and the link under it, without the studio: a cart is linked,
 * signed, committed and pushed from the screen, a second place changes it
 * through the same repository, and what clashes is chosen in the tab. The
 * filesystem is a real one in git-screen-test-<time>, under the folder it
 * runs in; the repositories are local paths, and a server on this machine
 * asks for a login. TIC_GIT_SHOT=<prefix> saves the screens as
 * <prefix>-<name>.ppm.
 *
 * Target git-screen-test in cmake/tests.cmake; `ctest -R git-screen` runs it.
 */
#include "git_door.h"
#include "studio/editors/git/gitscreen.h"
#include "studio/fs.h"
#include "studio/net.h"
#include "studio/paths.h"
#include "script.h"
#include "core/core.h"
#include "tools.h"
#include "git_site.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#define nap(ms) Sleep(ms)
#else
#include <sys/stat.h>
#include <unistd.h>
#define nap(ms) usleep((ms) * 1000)
#endif

static GitScreen Screen;
static GitView View;
static tic_mem* Tic;
static MouseState Mouse[3];
static tic_gitlink* Link;
static char Root[64];
static char Server[128];

static char systemText;
static bool systemTextOwned;
static char Clipboard[256];

static s32 Loads, Asked, Saves;
static bool Answer = true;

// sweetie 16, TIC-80's own palette
static const u32 Colors[] = {0x1a1c2c, 0x5d275d, 0xb13e53, 0xef7d57, 0xffcd75, 0xa7f070, 0x38b764, 0x257179,
                             0x29366f, 0x3b5dc9, 0x41a6f6, 0x73eff7, 0xf4f4f4, 0x94b0c2, 0x566c86, 0x333c57};
static tic_palette Palette;

bool tic_sys_keyboard_text(char* text)
{
    if(!systemTextOwned)
        return false;

    *text = systemText;
    systemText = '\0';
    systemTextOwned = false;
    return true;
}

void tic_sys_clipboard_set(const char* text)
{
    snprintf(Clipboard, sizeof Clipboard, "%s", text);
}

bool tic_sys_clipboard_has()
{
    return Clipboard[0];
}

char* tic_sys_clipboard_get()
{
    return Clipboard;
}

void tic_sys_clipboard_free(const char* text)
{
    (void)text;
}

void tic_sys_open_path(const char* path)
{
    (void)path;
}

// The filesystem's site, which nothing here asks for.
void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    (void)url;
    (void)callback;
    (void)calldata;
    assert(false);
}

void tic_net_request(tic_net* net, net_method method, const char* url, const net_header* headers, s32 headersCount, const void* body, s32 bodySize, net_request_callback callback, void* calldata)
{
    (void)net;
    (void)method;
    (void)url;
    (void)headers;
    (void)headersCount;
    (void)body;
    (void)bodySize;
    (void)callback;
    (void)calldata;
    assert(false);
}

// The login by a code, for what the screen does with it: what it does itself
// is git-login-test's.
static struct
{
    bool known; // the server has it
    s32 asks;
    s32 updates;
    char url[GITLINK_URL];
    char host[64];
    gitlogin_view view;
} Login;

bool gitlogin_knows(const char* url)
{
    return Login.known && *url;
}

void gitlogin_cancel(tic_gitlogin* login)
{
    assert(login == (tic_gitlogin*)&Login);
    Login.view = (gitlogin_view){.host = "", .code = "", .page = "", .token = "", .error = ""};
}

void gitlogin_start(tic_gitlogin* login, const char* url, s64 seconds)
{
    gitlogin_cancel(login);
    assert(seconds > 0);
    snprintf(Login.url, sizeof Login.url, "%s", url);
    snprintf(Login.host, sizeof Login.host, "%s", gitlink_host(Link));
    Login.view.state = GITLOGIN_ASKING;
    Login.view.host = Login.host;
    Login.asks++;
}

void gitlogin_update(tic_gitlogin* login, s64 seconds)
{
    assert(login == (tic_gitlogin*)&Login && seconds > 0);
    Login.updates++;
}

gitlogin_view gitlogin_look(const tic_gitlogin* login)
{
    assert(login == (const tic_gitlogin*)&Login);
    return Login.view;
}

static char Opened[128];

static void openPage(void* host, const char* url)
{
    (void)host;
    snprintf(Opened, sizeof Opened, "%s", url);
}

static void loaded(void* host)
{
    (void)host;
    Loads++;
}

// what the cart's file would have
static tic_cartridge Saved;

static void save(void* host)
{
    (void)host;
    memcpy(&Saved, &Tic->cart, sizeof Saved);
    Saves++;
}

static void confirm(void* host, const char** rows, s32 count, GitConfirmDone done, void* data)
{
    (void)host;
    (void)rows;
    (void)count;
    Asked++;
    done(data, Answer);
}

static s64 now(void* host)
{
    (void)host;
    return (s64)time(NULL) + 3 * 60 * 60;
}

static void tickCore(void)
{
    tic_core_tick_start(Tic);
    tic_core_tick_io(Tic);
    tic_core_tick_end(Tic);
}

static const tic_script* lua(void)
{
    for(const tic_script** it = tic_scripts(); *it; it++)
        if(strcmp((*it)->name, "lua") == 0)
            return *it;

    return NULL;
}

static void frame(void)
{
    gitscreen_tick(&Screen);
    tickCore();
}

static void press(tic_key key, tic_key mod)
{
    memset(&Tic->ram->input.keyboard, 0, sizeof Tic->ram->input.keyboard);
    Tic->ram->input.keyboard.keys[0] = key;
    Tic->ram->input.keyboard.keys[1] = mod;
}

static void keyFrame(tic_key key)
{
    press(key, tic_key_unknown);
    frame();
    press(tic_key_unknown, tic_key_unknown);
    frame();
}

// A finger or the mouse, down and up in one place.
static void tap(s32 x, s32 y)
{
    tic80_mouse* mouse = &Tic->ram->input.mouse;
    const tic_point point = {x, y};

    mouse->x = (u8)(x + TIC80_OFFSET_LEFT);
    mouse->y = (u8)(y + TIC80_OFFSET_TOP);
    Mouse[tic_mouse_left] = (MouseState){.click = true, .start = point, .end = point};
    frame();
    Mouse[tic_mouse_left] = (MouseState){0};
    mouse->x = mouse->y = 0;
    frame();
}

static void type(const char* text)
{
    for(; *text; text++)
    {
        systemText = *text;
        systemTextOwned = true;
        frame();
    }
}

static void settle(void)
{
    for(s32 i = 0; i < 1000 && gitlink_running(Link) != GITLINK_NOTHING; i++)
    {
        frame();
        nap(5);
    }

    assert(gitlink_running(Link) == GITLINK_NOTHING);
    frame();
}

// The screen as it is seen: both banks, each in its colours.
static const u32* seen(void)
{
    Tic->ram->vram.palette = Palette;
    tic_core_blit_ex(Tic, (tic_blit_callback){0});
    return Tic->product.screen + TIC80_MARGIN_TOP * TIC80_FULLWIDTH + TIC80_MARGIN_LEFT;
}

// In how many places of it a tile is, in these colours.
static s32 placesOf(const tic_tile* tile, const tic_blitpal* colors, s32 scale)
{
    const u32* screen = seen();
    const s32 side = TIC_SPRITESIZE * scale;
    s32 count = 0;

    for(s32 y = 0; y <= TIC80_HEIGHT - side; y++)
        for(s32 x = 0; x <= TIC80_WIDTH - side; x++)
        {
            s32 i = 0;

            while(i < side * side && screen[(y + i / side) * TIC80_FULLWIDTH + x + i % side] ==
                                         colors->data[tic_tool_peek4(tile->data, i / side / scale * TIC_SPRITESIZE + i % side / scale)])
                i++;

            count += i == side * side;
        }

    return count;
}

static void shot(const char* name)
{
    const char* prefix = getenv("TIC_GIT_SHOT");

    if(!prefix)
        return;

    char path[512];
    snprintf(path, sizeof path, "%s-%s.ppm", prefix, name);
    FILE* file = fopen(path, "wb");

    if(!file)
        return;

    // the cursor of a field blinks: show it
    Screen.ticks = 0;
    gitscreen_tick(&Screen);

    fprintf(file, "P6\n%i %i\n255\n", TIC80_WIDTH, TIC80_HEIGHT);

    for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
        fwrite(&seen()[i / TIC80_WIDTH * TIC80_FULLWIDTH + i % TIC80_WIDTH], 1, 3, file);

    fclose(file);
}

static void start(void)
{
    const GitDeps deps = {
        .tic = Tic,
        .mouse = Mouse,
        .link = Link,
        .login = (tic_gitlogin*)&Login,
        .palette = &Palette,
        .loaded = loaded,
        .save = save,
        .confirm = confirm,
        .openPage = openPage,
        .now = now,
    };

    View = (GitView){.editorTop = 7, .script = lua()};
    initGitScreen(&Screen, &deps);
    gitscreen_set_view(&Screen, &View);
    Loads = Asked = Saves = 0;
}

static void hero(tic_tile* tile, u8 shirt)
{
    static const char* const Rows[] = {
        "..4444..",
        ".444444.",
        ".4c0c04.",
        ".444444.",
        ".443344.",
        ".xxxxxx.",
        ".4xxxx4.",
        "..x..x..",
    };

    for(s32 y = 0; y < 8; y++)
        for(s32 x = 0; x < 8; x++)
        {
            const char c = Rows[y][x];
            const u8 color = c == '.' ? 0 : c == 'x' ? shirt
                                        : c == 'c'   ? 12
                                                     : c - '0';
            tic_tool_poke4(tile->data, y * 8 + x, color);
        }
}

static void testRepoLine(void)
{
    char code[256] = "-- title: a\n-- script: lua\n-- a note\nx = 1\n";
    assert(gitscreen_put_repo_line(code, sizeof code - 1, lua(), "https://a.b/c"));
    assert(strcmp(code, "-- title: a\n-- script: lua\n-- repo: https://a.b/c\n-- a note\nx = 1\n") == 0);
    assert(strcmp(gitscreen_repo_line(code, lua()), "https://a.b/c") == 0);

    assert(gitscreen_put_repo_line(code, sizeof code - 1, lua(), "https://longer.example/c/d"));
    assert(strcmp(code, "-- title: a\n-- script: lua\n-- repo: https://longer.example/c/d\n-- a note\nx = 1\n") == 0);

    // no room: nothing changes
    char full[] = "x = 1\n";
    assert(!gitscreen_put_repo_line(full, sizeof full - 1, lua(), "https://a.b/c"));
    assert(strcmp(full, "x = 1\n") == 0);
    puts("git screen repo line ok");
}

static void testUrls(struct tic_fs* fs)
{
    tic_gitlink* link = gitlink_create(fs, false);
    assert(gitlink_url_ok(link, "https://github.com/a/b") && gitlink_url_ok(link, "https://git.example:8443/a.git"));
    assert(!gitlink_url_ok(link, "http://github.com/a/b") && !gitlink_url_ok(link, "/tmp/x"));
    assert(!gitlink_url_ok(link, "https://github.com") && !gitlink_url_ok(link, "https://github.com/"));
    assert(!gitlink_url_ok(link, "https://me:secret@github.com/a/b") && !gitlink_url_ok(link, "https://github.com/a b"));

    // a token is its server's, and is kept
    tic_git_result result;
    assert(gitlink_open(link, "https://one.example/a/b.git", &result));
    assert(!gitlink_has_token(link) && gitlink_set_token(link, "abc123") && gitlink_has_token(link));
    assert(!gitlink_set_token(link, "two words"));
    assert(gitlink_open(link, "https://two.example/a/b.git", &result) && !gitlink_has_token(link));
    assert(!gitlink_set_author(link, "Davi", "") && !gitlink_set_author(link, "Davi <x>", "a@b"));
    gitlink_close(link);

#if !defined(_WIN32)
    // no one else on the machine reads it
    struct stat info;
    assert(stat(tic_fs_pathroot(fs, TIC_LOCAL "git.txt"), &info) == 0 && (info.st_mode & 0777) == 0600);
#endif

    link = gitlink_create(fs, false);
    assert(gitlink_open(link, "https://one.example/a/b.git", &result) && gitlink_has_token(link));
    assert(gitlink_set_token(link, "") && !gitlink_has_token(link));
    gitlink_close(link);
    puts("git link settings ok");
}

static void testFlow(void)
{
    memset(&Tic->cart, 0, sizeof Tic->cart);
    strcpy(Tic->cart.code.data, "-- title: my game\n-- script: lua\nfunction TIC()\n  cls(0)\nend\n");
    memcpy(&Tic->cart.bank0.palette.vbank0, &Palette, sizeof Palette);
    hero(&Tic->cart.bank0.tiles.data[1], 9);

    start();
    frame();
    assert(Screen.panel == GIT_LINK);

    // the address, pasted with the blanks around it
    snprintf(Clipboard, sizeof Clipboard, "  %s\n", Server);
    press(tic_key_ctrl, tic_key_v);
    frame();
    press(tic_key_unknown, tic_key_unknown);
    frame();
    assert(strcmp(Screen.url.text, Server) == 0);
    shot("link");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_NO_PANEL && Loads == 1);
    assert(strstr(Tic->cart.code.data, "-- repo: "));
    assert(Screen.changed == 3 && Screen.commits == 0);
    puts("git screen link ok");

    // a commit wants a message, then an author
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_NO_PANEL && strstr(Screen.status.text, "message"));
    type("first");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_AUTHOR);
    type("Davi");
    keyFrame(tic_key_return);
    assert(Screen.focus == 1);
    type("davi@example.com");
    shot("author");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_NO_PANEL && Screen.commits == 1 && Screen.changed == 0 && Screen.ahead == 1);
    assert(Screen.message.text[0] == '\0');
    assert(Saves == 1 && strcmp(Saved.code.data, Tic->cart.code.data) == 0);
    puts("git screen commit ok");

    gitscreen_push(&Screen);
    settle();
    assert(strcmp(Screen.status.text, "sent") == 0 && Screen.ahead == 0);
    puts("git screen push ok");
}

// Another place: changes what is there and sends it.
static void elsewhere(void (*change)(tic_cartridge*), const char* message)
{
    static tic_cartridge cart;
    tic_git_result result;
    char path[128];
    snprintf(path, sizeof path, "%s/phone.git", Root);

    tic_git* git = tic_git_open(path, &result);
    assert(git && tic_git_remote(git, Server, true, &result));
    assert(tic_git_pull(git, NULL, "Ana", "ana@example.com", &result));
    assert(tic_git_load(git, &cart, lua(), &result));
    change(&cart);
    assert(tic_git_commit(git, &cart, lua(), message, "Ana", "ana@example.com", &result));
    assert(tic_git_push(git, NULL, &result));
    tic_git_close(git);
}

static void addEnemy(tic_cartridge* cart)
{
    strcat(cart->code.data, "-- @@@ file: enemy.lua\nreturn {hp = 3}\n");
}

static void redShirt(tic_cartridge* cart)
{
    hero(&cart->bank0.tiles.data[1], 6);
    char* line = strstr(cart->code.data, "cls(0)");
    memcpy(line, "cls(2)", 6);
    cart->bank0.map.data[4] = 1;
}

static void testPull(void)
{
    elsewhere(addEnemy, "an enemy");

    // with work in no commit the pull waits
    hero(&Tic->cart.bank0.tiles.data[2], 6);
    hero(&Tic->cart.bank0.tiles.data[3], 2);
    Tic->cart.bank0.map.data[TIC_MAP_WIDTH * 5 + 9] = 2;
    Tic->cart.bank0.sfx.samples.data[2].data[0].wave = 3;
    char* line = strstr(Tic->cart.code.data, "cls(0)");
    memmove(line + 14, line + 6, strlen(line + 6) + 1);
    memcpy(line, "x = 1\n  cls(0)", 14);
    gitscreen_enter(&Screen);
    type("new tiles for the hero");
    assert(Screen.changed == 4);
    shot("changes");
    gitscreen_pull(&Screen);
    assert(gitlink_running(Link) == GITLINK_NOTHING && strstr(Screen.status.text, "commit first"));

    keyFrame(tic_key_return);
    assert(Screen.changed == 0 && Screen.ahead == 1);

    gitscreen_push(&Screen);
    settle();
    assert(strstr(Screen.status.text, "PULL first"));

    Loads = Saves = 0;
    gitscreen_pull(&Screen);
    settle();
    assert(Loads == 1 && Screen.changed == 0 && Screen.behind == 0 && Screen.ahead == 2);
    assert(Saves == 1 && memcmp(&Saved.bank0, &Tic->cart.bank0, sizeof Saved.bank0) == 0);
    assert(strstr(Tic->cart.code.data, "enemy.lua") && strstr(Tic->cart.code.data, "x = 1"));
    puts("git screen pull ok");

    gitscreen_push(&Screen);
    settle();
    assert(Screen.ahead == 0);

    gitscreen_pull(&Screen);
    settle();
    assert(strstr(Screen.status.text, "nothing new"));
}

static void testHistory(void)
{
    static tic_cartridge last;
    memcpy(&last, &Tic->cart, sizeof last);

    keyFrame(tic_key_tab);
    assert(Screen.tab == GIT_HISTORY && Screen.commits == 4);
    shot("history");

    // the first commit, over a change that is in none
    Tic->cart.bank0.map.data[0] = 9;
    keyFrame(tic_key_down);
    keyFrame(tic_key_down);
    keyFrame(tic_key_down);
    assert(Screen.selected[GIT_HISTORY] == 3);

    Answer = false;
    keyFrame(tic_key_return);
    assert(Asked == 1 && Tic->cart.bank0.map.data[0] == 9);

    Answer = true;
    keyFrame(tic_key_return);
    assert(Asked == 2 && Tic->cart.bank0.map.data[0] == 0);
    assert(!strstr(Tic->cart.code.data, "enemy.lua") && Screen.old);

    // it is a version, not work to lose: a pull brings the last one back
    gitscreen_pull(&Screen);
    settle();
    assert(Asked == 2 && memcmp(&last, &Tic->cart, sizeof last) == 0);
    puts("git screen history ok");
}

static void testConflicts(void)
{
    elsewhere(redShirt, "a green shirt");

    for(s32 i = GIT_HISTORY; i < GIT_TABS; i++)
        keyFrame(tic_key_tab);

    assert(Screen.tab == GIT_CHANGES);

    hero(&Tic->cart.bank0.tiles.data[1], 2);
    memcpy(strstr(Tic->cart.code.data, "cls(0)"), "cls(1)", 6);
    Tic->cart.bank0.map.data[4] = 2;
    gitscreen_enter(&Screen);
    type("a red one");
    keyFrame(tic_key_return);

    gitscreen_pull(&Screen);
    settle();
    assert(Screen.tab == GIT_CONFLICTS && Screen.behind == 1);

    s32 count = 0;
    tic_git_clash* clashes = tic_git_clashes(gitlink_git(Link), &count);
    assert(count == 3);
    assert(clashes[0].row == 4 / TIC_MAP_WIDTH);

    shot("conflict-map");
    keyFrame(tic_key_down);
    shot("conflict-tile");

    // the two of them, to choose by
    static tic_tile red, green;
    hero(&red, 2);
    hero(&green, 6);
    const tic_blitpal colors = tic_tool_palette_blit(&Palette, TIC80_PIXEL_COLOR_RGBA8888);
    assert(placesOf(&red, &colors, 5) == 1 && placesOf(&green, &colors, 5) == 1);

    keyFrame(tic_key_down);
    shot("conflict-code");
    keyFrame(tic_key_home);

    for(s32 i = 0; i < count; i++)
    {
        // the tile from there, the rest from here
        const bool tile = strcmp(clashes[Screen.selected[GIT_CONFLICTS]].path, "assets/tiles.txt") == 0;
        keyFrame(tile ? tic_key_right : tic_key_left);
    }

    shot("conflict-done");
    keyFrame(tic_key_return);
    assert(Screen.tab == GIT_CHANGES && Screen.changed == 0);
    assert(strstr(Tic->cart.code.data, "cls(1)") && Tic->cart.bank0.map.data[4] == 2);

    assert(memcmp(&green, &Tic->cart.bank0.tiles.data[1], sizeof green) == 0);

    gitscreen_push(&Screen);
    settle();
    assert(Screen.ahead == 0 && Screen.behind == 0);
    puts("git screen conflicts ok");
}

static void testToken(void)
{
    // the panel on its own: the link here is a path, which asks for none
    Screen.panel = GIT_TOKEN;
    type("ghp_secret");
    shot("token");
    assert(gitscreen_escape(&Screen) && Screen.panel == GIT_NO_PANEL && !Screen.token.text[0]);
    assert(!gitscreen_escape(&Screen));
    puts("git screen token ok");
}

enum
{
    LOGIN_X = 226, // of the link beside PUSH
    LOGIN_Y = 118,
    MAIN_X = 40, // of the panel's buttons
    OUT_X = 110,
    TOKEN_X = 140,
    CANCEL_X = 190,
    BUTTON_Y = 113,
};

static void waiting(bool all)
{
    Login.view = (gitlogin_view){
        .state = GITLOGIN_WAITING,
        .host = Login.host,
        .code = "WDJB-MJHT",
        .page = "https://github.com/login/device",
        .left = 14 * 60 + 52,
        .all = all,
        .token = "",
        .error = "",
    };
}

// A server that asks who it is, and the login by a code: what was asked for
// waits, and goes on with the token.
static void testLogin(void)
{
    static tic_cartridge before;
    memcpy(&before, &Tic->cart, sizeof before);

    char url[64];
    Door door;
    openDoor(&door);
    snprintf(url, sizeof url, "http://127.0.0.1:%i/game.git", ntohs(door.address.sin_port));

    memset(&Tic->cart, 0, sizeof Tic->cart);
    snprintf(Tic->cart.code.data, 256, "-- title: my game\n-- script: lua\n-- repo: %s\nfunction TIC() end\n", url);
    gitscreen_enter(&Screen);
    frame();
    type("first");
    gitscreen_commit(&Screen);
    Login.known = true;
    assert(Screen.commits == 0 && !Login.asks);

    gitscreen_push(&Screen);
    settle();
    assert(Screen.panel == GIT_LOGIN && Login.asks == 1 && strcmp(Login.url, url) == 0);
    assert(strstr(Screen.status.text, "asks who you are"));
    shot("login-asking");

    // the code, copied and with its page open; what is typed is for no field
    waiting(false);
    Login.updates = 0;
    frame();
    assert(Login.updates == 1);
    shot("login");
    Clipboard[0] = Opened[0] = '\0';
    tap(MAIN_X, BUTTON_Y);
    assert(strcmp(Clipboard, "WDJB-MJHT") == 0 && strcmp(Opened, "https://github.com/login/device") == 0);
    Clipboard[0] = Opened[0] = '\0';
    keyFrame(tic_key_return);
    assert(strcmp(Clipboard, "WDJB-MJHT") == 0 && Opened[0]);
    Clipboard[0] = '\0';
    GitClipboard.cut(&Screen);
    GitClipboard.paste(&Screen);
    assert(!Clipboard[0]);
    GitClipboard.copy(&Screen);
    assert(strcmp(Clipboard, "WDJB-MJHT") == 0);
    type("abc");
    assert(Screen.panel == GIT_LOGIN && !Screen.message.text[0] && !systemTextOwned);

    // the token is kept, and the push goes on by itself: here with no luck,
    // for this server takes no one
    Login.view.state = GITLOGIN_DONE;
    Login.view.token = "gho_one";
    frame();
    assert(gitlink_running(Link) == GITLINK_PUSH && gitlink_has_token(Link));
    assert(Login.view.state == GITLOGIN_NOTHING && !*Login.view.token);
    settle();
    assert(Screen.panel == GIT_LOGIN && Login.asks == 2);
    assert(strstr(Screen.status.text, "did not take the login"));

    Login.view.state = GITLOGIN_FAILED;
    Login.view.error = "no answer from github.com: is there a network?";
    frame();
    shot("login-failed");
    Clipboard[0] = '\0';
    GitClipboard.copy(&Screen);
    assert(!Clipboard[0]);
    tap(MAIN_X, BUTTON_Y);
    assert(Login.asks == 3 && Login.view.state == GITLOGIN_ASKING);

    // a token instead, for the same push
    tap(TOKEN_X, BUTTON_Y);
    assert(Screen.panel == GIT_TOKEN && Screen.after == GIT_DO_PUSH && Login.view.state == GITLOGIN_NOTHING);
    assert(gitscreen_escape(&Screen));

    // by hand: this device has a login, which may stay
    tap(LOGIN_X, LOGIN_Y);
    assert(Screen.panel == GIT_LOGIN && Login.asks == 3 && Login.view.state == GITLOGIN_NOTHING);
    shot("login-signed");
    tap(CANCEL_X, BUTTON_Y);
    assert(Screen.panel == GIT_NO_PANEL && gitlink_has_token(Link));

    tap(LOGIN_X, LOGIN_Y);
    tap(MAIN_X, BUTTON_Y);
    assert(Login.asks == 4);
    waiting(true);
    frame();
    shot("login-private");
    Login.view.state = GITLOGIN_DONE;
    Login.view.token = "gho_two";
    frame();
    assert(Screen.panel == GIT_NO_PANEL && gitlink_running(Link) == GITLINK_NOTHING);
    assert(strcmp(Screen.status.text, "signed in") == 0);

    // out, and in again: with no login the code is asked for at once
    tap(LOGIN_X, LOGIN_Y);
    tap(OUT_X, BUTTON_Y);
    assert(Screen.panel == GIT_NO_PANEL && !gitlink_has_token(Link) && strstr(Screen.status.text, "signed out"));
    tap(LOGIN_X, LOGIN_Y);
    assert(Screen.panel == GIT_LOGIN && Login.asks == 5);
    waiting(false);
    assert(gitscreen_escape(&Screen) && Login.view.state == GITLOGIN_NOTHING);

    // a pull over a cart with no commit asks once, and not again after the
    // login; but the cart may be another when the person was elsewhere
    char other[64];
    snprintf(other, sizeof other, "http://127.0.0.1:%i/other.git", ntohs(door.address.sin_port));
    snprintf(Tic->cart.code.data, 256, "-- title: my game\n-- script: lua\n-- repo: %s\nfunction TIC() end\n", other);
    gitscreen_enter(&Screen);
    frame();
    Asked = 0;
    gitscreen_pull(&Screen);
    settle();
    assert(Asked == 1 && Screen.panel == GIT_LOGIN && Screen.after == GIT_DO_PULL);
    Login.view.state = GITLOGIN_DONE;
    Login.view.token = "gho_three";
    frame();
    assert(Asked == 1 && gitlink_running(Link) == GITLINK_PULL);
    settle();
    assert(Asked == 1 && Screen.panel == GIT_LOGIN);
    gitscreen_enter(&Screen);
    Answer = false;
    Login.view.state = GITLOGIN_DONE;
    Login.view.token = "gho_four";
    frame();
    assert(Asked == 2 && Screen.panel == GIT_NO_PANEL && gitlink_running(Link) == GITLINK_NOTHING);
    Answer = true;
    gitlink_set_token(Link, "");

    // the cart goes to another server while the code waits: the token is not
    // for that one
    tap(LOGIN_X, LOGIN_Y);
    waiting(false);
    frame();
    strcpy(Tic->cart.code.data, "-- title: my game\n-- script: lua\n-- repo: https://two.example/me/game\nfunction TIC() end\n");
    Login.view.state = GITLOGIN_DONE;
    Login.view.token = "gho_five";
    gitscreen_enter(&Screen);
    frame();
    assert(strcmp(gitlink_host(Link), "two.example") == 0 && !gitlink_has_token(Link));
    assert(Screen.panel == GIT_NO_PANEL && Login.view.state == GITLOGIN_NOTHING);

    // another cart opens over the code
    tap(LOGIN_X, LOGIN_Y);
    waiting(false);
    Login.known = false;
    start();
    assert(Login.view.state == GITLOGIN_NOTHING);

    // a server with no code: a token, as before
    frame();
    tap(LOGIN_X, LOGIN_Y);
    assert(Screen.panel == GIT_TOKEN);
    gitscreen_escape(&Screen);

    closeDoor(&door);
    assert(door.came >= 2 && !door.login);
    memcpy(&Tic->cart, &before, sizeof before);
    gitscreen_enter(&Screen);
    frame();
    puts("git screen login ok");
}

// A cart from a repository, and the line of the cart that is not there.
static void testClone(void)
{
    static tic_cartridge there;
    tic_git_result result;
    char path[128], url[160];
    snprintf(url, sizeof url, "%s/other.git", Root);
    snprintf(path, sizeof path, "%s/tablet.git", Root);

    tic_git* server = tic_git_open(url, &result);
    assert(server);
    tic_git_close(server);

    // nothing there yet: an empty cart, linked
    Loads = Asked = 0;
    gitscreen_clone(&Screen, url);
    settle();
    assert(!Asked && !Tic->cart.bank0.tiles.data[1].data[2] && Screen.commits == 0);
    assert(strcmp(gitscreen_repo_line(Tic->cart.code.data, lua()), url) == 0);

    tic_git* git = tic_git_open(path, &result);
    assert(git && tic_git_remote(git, url, true, &result));
    strcpy(there.code.data, "-- title: theirs\n-- script: lua\nfunction TIC() end\n");
    hero(&there.bank0.tiles.data[1], 6);
    assert(tic_git_commit(git, &there, lua(), "theirs", "Ana", "ana@example.com", &result));
    assert(tic_git_push(git, NULL, &result));
    tic_git_close(git);

    gitscreen_clone(&Screen, url);
    settle();
    assert(!Asked && Screen.commits == 1 && strstr(Tic->cart.code.data, "title: theirs"));
    assert(memcmp(&Tic->cart.bank0.tiles, &there.bank0.tiles, sizeof there.bank0.tiles) == 0);
    assert(strcmp(gitscreen_repo_line(Tic->cart.code.data, lua()), url) == 0);

    // the line is this cart's change, and no work to commit before a pull
    assert(Screen.changed == 1 && Screen.changes[0].added == 1 && !Screen.changes[0].removed);
    assert(Screen.lineOnly);

    git = tic_git_open(path, &result);
    hero(&there.bank0.tiles.data[2], 6);
    assert(tic_git_commit(git, &there, lua(), "more", "Ana", "ana@example.com", &result));
    assert(tic_git_push(git, NULL, &result));
    tic_git_close(git);

    gitscreen_pull(&Screen);
    settle();
    assert(Screen.commits == 2 && Screen.lineOnly && Tic->cart.bank0.tiles.data[2].data[2]);

    // a word more in the code is work
    strcat(Tic->cart.code.data, "-- mine\n");
    gitscreen_enter(&Screen);
    frame();
    assert(!Screen.lineOnly);
    gitscreen_pull(&Screen);
    assert(gitlink_running(Link) == GITLINK_NOTHING && strstr(Screen.status.text, "commit first"));

    // what this device has already comes at once, whole, network or not
    char gone[176];
    snprintf(gone, sizeof gone, "%s.gone", url);
    assert(rename(url, gone) == 0);
    gitscreen_clone(&Screen, url);
    assert(memcmp(&Tic->cart.bank0.tiles, &there.bank0.tiles, sizeof there.bank0.tiles) == 0);
    settle();
    assert(Screen.status.color == tic_color_red && Screen.commits == 2 && Screen.lineOnly);
    assert(rename(gone, url) == 0);

    // the same repository by its other name: the line stays as it was
    gitscreen_commit(&Screen);
    type("the line");
    gitscreen_commit(&Screen);
    assert(Screen.commits == 2);
    gitscreen_enter(&Screen);
    frame();
    assert(Screen.commits == 3 && !Screen.changed);
    url[strlen(url) - 4] = '\0';
    gitscreen_clone(&Screen, url);
    settle();
    assert(Screen.commits == 3 && !Screen.changed && strstr(Tic->cart.code.data, "other.git\n"));

    // an address that is not one leaves the cart alone
    gitscreen_clone(&Screen, "");
    assert(strstr(Tic->cart.code.data, "title: theirs") && Screen.status.color == tic_color_red);
    puts("git screen clone ok");
}

// Another device's side of a repository, with a cart of its own.
static tic_git* phone(const char* url, const char* folder)
{
    tic_git_result result;
    char path[128];
    snprintf(path, sizeof path, "%s/%s", Root, folder);

    tic_git* git = tic_git_open(path, &result);
    assert(git && tic_git_remote(git, url, true, &result));
    assert(tic_git_pull(git, NULL, "Ana", "ana@example.com", &result));
    return git;
}

static void publish(tic_git* git, const tic_cartridge* cart, const char* message)
{
    tic_git_result result;
    assert(tic_git_commit(git, cart, lua(), message, "Ana", "ana@example.com", &result));
    assert(tic_git_push(git, NULL, &result));
}

// A cart with no commit yet, linked to a repository.
static void newCart(const char* title, const char* url)
{
    memset(&Tic->cart, 0, sizeof Tic->cart);
    snprintf(Tic->cart.code.data, 256, "-- title: %s\n-- script: lua\nfunction TIC() end\n", title);
    assert(gitscreen_put_repo_line(Tic->cart.code.data, TIC_BANK_SIZE, lua(), url));
    hero(&Tic->cart.bank0.tiles.data[1], 9);
    Screen.tab = GIT_CHANGES;
    gitscreen_enter(&Screen);
    frame();
    Asked = Loads = Saves = 0;
}

// A repository a site made: it has a README, no cart, and a branch by another
// name. The cart that is here is not swapped for nothing.
static void testSite(void)
{
    static tic_cartridge mine;
    char url[160];

    snprintf(url, sizeof url, "%s/site.git", Root);
    siteMake(url, "master");
    siteAdd(url, "master", "README.md");
    newCart("duck", url);
    memcpy(&mine, &Tic->cart, sizeof mine);
    assert(strcmp(Screen.current, "main") == 0 && !Screen.commits);

    gitscreen_pull(&Screen);
    settle();
    assert(Asked == 1 && !Loads && !Saves && memcmp(&mine, &Tic->cart, sizeof mine) == 0);
    assert(strcmp(Screen.current, "master") == 0 && strstr(Screen.status.text, "COMMIT and PUSH"));
    assert(Screen.commits == 1 && Screen.changed == 2);

    keyFrame(tic_key_return);
    type("a duck");
    keyFrame(tic_key_return);
    assert(Screen.commits == 2 && !Screen.changed && Screen.ahead == 1);
    gitscreen_push(&Screen);
    settle();
    assert(strcmp(Screen.status.text, "sent") == 0 && !Screen.ahead && !Screen.behind);
    assert(siteHas(url, "master", "README.md") && siteHas(url, "master", "main.lua") && !siteHas(url, "main", NULL));

    // the README's version has no cart to open
    Screen.tab = GIT_HISTORY;
    Screen.selected[GIT_HISTORY] = 1;
    gitscreen_open_version(&Screen);
    assert(memcmp(&mine, &Tic->cart, sizeof mine) == 0 && Screen.status.color == tic_color_red);
    Screen.tab = GIT_CHANGES;
    Screen.selected[GIT_HISTORY] = 0;

    // committed first and sent after: a pull joins the README to it
    snprintf(url, sizeof url, "%s/site2.git", Root);
    siteMake(url, "master");
    siteAdd(url, "master", "README.md");
    newCart("goose", url);
    memcpy(&mine, &Tic->cart, sizeof mine);
    type("a goose");
    keyFrame(tic_key_return);
    gitscreen_push(&Screen);
    settle();
    assert(strstr(Screen.status.text, "PULL first") && strcmp(Screen.current, "master") == 0);
    gitscreen_pull(&Screen);
    settle();
    assert(!Asked && memcmp(&mine, &Tic->cart, sizeof mine) == 0 && Screen.commits == 3 && Screen.ahead == 2);
    gitscreen_push(&Screen);
    settle();
    assert(!Screen.ahead && siteHas(url, "master", "README.md") && siteHas(url, "master", "main.lua") && !siteHas(url, "main", NULL));

    // cloned with no cart in it: it waits for one, and takes it when it comes
    snprintf(url, sizeof url, "%s/site3.git", Root);
    siteMake(url, "master");
    siteAdd(url, "master", "README.md");

    for(s32 i = 0; i < 2; i++)
    {
        gitscreen_clone(&Screen, url);
        settle();
        assert(Screen.commits == 1 && strstr(Screen.status.text, "empty yet"));
        assert(strcmp(gitscreen_repo_line(Tic->cart.code.data, lua()), url) == 0 && !Tic->cart.bank0.tiles.data[1].data[2]);
    }

    tic_git* other = phone(url, "site-phone.git");
    publish(other, &mine, "a goose");
    tic_git_close(other);
    gitscreen_pull(&Screen);
    settle();
    assert(Screen.commits == 2 && strstr(Tic->cart.code.data, "title: goose") && Tic->cart.bank0.tiles.data[1].data[2]);
    puts("git screen site ok");
}

static s32 rowOf(const char* branch)
{
    for(s32 i = 0; i < Screen.branches; i++)
        if(strcmp(Screen.branch[i].name, branch) == 0)
            return i;

    assert(false);
    return -1;
}

enum
{
    // where the tab has them
    AT_ROWS = 33,
    AT_BUTTONS = 118,
    AT_SWITCH = 20,
    AT_MERGE = 80,
    AT_NEW = 120,
    AT_DELETE = 170,
};

static void testBranches(void)
{
    static tic_cartridge game, boss, back;
    char url[160];

    snprintf(url, sizeof url, "%s/lines.git", Root);
    siteMake(url, "main");
    newCart("lines", url);
    type("start");
    keyFrame(tic_key_return);
    gitscreen_push(&Screen);
    settle();
    memcpy(&game, &Tic->cart, sizeof game);

    // by its tab, or by its name in the bar
    tap(120, 22);
    assert(Screen.tab == GIT_BRANCHES && Screen.branches == 1);
    shot("branches-one");
    tap(20, 22);
    assert(Screen.tab == GIT_CHANGES);
    tap(8, 12);
    assert(Screen.tab == GIT_BRANCHES);

    // a new one takes the work that is in no commit along
    hero(&Tic->cart.bank0.tiles.data[2], 2);
    gitscreen_enter(&Screen);
    tap(AT_NEW, AT_BUTTONS);
    assert(Screen.panel == GIT_BRANCH);
    type("main");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_BRANCH && strstr(Screen.status.text, "already"));

    for(s32 i = 0; i < 4; i++)
        keyFrame(tic_key_backspace);

    type("a boss");
    shot("branch-new");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_NO_PANEL && strcmp(Screen.current, "a-boss") == 0 && Screen.branches == 2);
    assert(Screen.changed == 1 && !Asked && Tic->cart.bank0.tiles.data[2].data[2]);
    assert(Screen.selected[GIT_BRANCHES] == rowOf("a-boss") && !Screen.there && !Screen.ahead);

    // it can be sent with nothing new in it
    gitscreen_push(&Screen);
    settle();
    assert(strcmp(Screen.status.text, "sent") == 0 && Screen.there && siteHas(url, "a-boss", NULL));

    // the work that is in no commit would be lost by a switch
    Screen.selected[GIT_BRANCHES] = rowOf("main");
    Answer = false;
    tap(AT_SWITCH, AT_BUTTONS);
    assert(Asked == 1 && strcmp(Screen.current, "a-boss") == 0 && Tic->cart.bank0.tiles.data[2].data[2]);
    assert(strcmp(Screen.rows[0], "SWITCH TO main?") == 0);
    Answer = true;

    tap(20, 22);
    type("a boss");
    keyFrame(tic_key_return);
    assert(!Screen.changed && Screen.ahead == 1);
    memcpy(&boss, &Tic->cart, sizeof boss);
    tap(120, 22);

    Loads = Saves = 0;
    tap(100, AT_ROWS + 9 * rowOf("main"));
    assert(Screen.selected[GIT_BRANCHES] == rowOf("main"));
    keyFrame(tic_key_return);
    assert(Asked == 1 && Loads == 1 && Saves == 1 && strcmp(Screen.current, "main") == 0);
    assert(memcmp(&game, &Tic->cart, sizeof game) == 0 && memcmp(&game, &Saved, sizeof game) == 0);
    assert(Screen.branch[rowOf("a-boss")].news == 1 && !Screen.changed);

    // the tile of the other device, on this same branch
    tic_git* other = phone(url, "lines-phone.git");
    memcpy(&back, &game, sizeof back);
    hero(&back.bank0.tiles.data[7], 5);
    publish(other, &back, "a tree");
    tic_git_close(other);
    gitscreen_pull(&Screen);
    settle();
    assert(Tic->cart.bank0.tiles.data[7].data[2] && !Tic->cart.bank0.tiles.data[2].data[2]);

    // work in no commit waits for one; then both are here
    Tic->cart.bank0.map.data[3] = 1;
    gitscreen_enter(&Screen);
    frame();
    Screen.selected[GIT_BRANCHES] = rowOf("a-boss");
    tap(AT_MERGE, AT_BUTTONS);
    assert(strstr(Screen.status.text, "commit first") && !Tic->cart.bank0.tiles.data[2].data[2]);
    Tic->cart.bank0.map.data[3] = 0;
    shot("branches-two");
    tap(AT_MERGE, AT_BUTTONS);
    assert(Tic->cart.bank0.tiles.data[7].data[2] && Tic->cart.bank0.tiles.data[2].data[2]);
    assert(!Screen.changed && Screen.ahead == 2 && !Screen.branch[rowOf("a-boss")].news);
    assert(strstr(Screen.status.text, "a-boss is here now"));
    tap(AT_MERGE, AT_BUTTONS);
    assert(strstr(Screen.status.text, "already"));

    // a tile on both: a side of it, as in a pull
    gitscreen_switch(&Screen, "a-boss");
    hero(&Tic->cart.bank0.tiles.data[9], 1);
    snprintf(Screen.message.text, sizeof Screen.message.text, "nine");
    gitscreen_commit(&Screen);
    gitscreen_switch(&Screen, "main");
    hero(&Tic->cart.bank0.tiles.data[9], 3);
    snprintf(Screen.message.text, sizeof Screen.message.text, "nine too");
    gitscreen_commit(&Screen);
    gitscreen_merge(&Screen, "a-boss");
    frame();
    assert(Screen.tab == GIT_CONFLICTS && strstr(Screen.status.text, "one place"));
    keyFrame(tic_key_right);
    keyFrame(tic_key_return);
    assert(Screen.tab == GIT_CHANGES && !Screen.changed && strcmp(Screen.log[0].summary, "Merge a-boss") == 0);
    static tic_tile red;
    hero(&red, 1);
    assert(memcmp(&red, &Tic->cart.bank0.tiles.data[9], sizeof red) == 0);
    gitscreen_push(&Screen);
    settle();
    assert(!Screen.ahead);

    // a new one from a version that is open goes on from it
    Screen.tab = GIT_HISTORY;
    Screen.selected[GIT_HISTORY] = Screen.commits - 1;
    gitscreen_open_version(&Screen);
    gitscreen_enter(&Screen);
    frame();
    assert(Screen.old && memcmp(&game, &Tic->cart, sizeof game) == 0);
    assert(gitscreen_create(&Screen, "again"));
    assert(Screen.commits == 1 && !Screen.changed && memcmp(&game, &Tic->cart, sizeof game) == 0);
    gitscreen_switch(&Screen, "main");
    assert(!Screen.changed && memcmp(&red, &Tic->cart.bank0.tiles.data[9], sizeof red) == 0);

    // one goes from here, then from the server; the one in use does not
    Asked = 0;
    frame();
    tap(120, 22);
    Screen.selected[GIT_BRANCHES] = rowOf("main");
    tap(AT_DELETE, AT_BUTTONS);
    assert(!Asked && Screen.branches == 3);
    gitscreen_delete(&Screen, "main");
    assert(!Asked && strstr(Screen.status.text, "SWITCH"));
    Screen.selected[GIT_BRANCHES] = rowOf("again");
    keyFrame(tic_key_delete);
    assert(Asked == 1 && Screen.branches == 2 && strcmp(Screen.rows[2], "ANOTHER BRANCH HAS ALL OF IT") == 0);

    Screen.selected[GIT_BRANCHES] = rowOf("a-boss");
    tap(AT_DELETE, AT_BUTTONS);
    assert(Asked == 2 && !Screen.branch[rowOf("a-boss")].here && Screen.branch[rowOf("a-boss")].there);
    assert(strcmp(Screen.rows[2], "THE SERVER KEEPS ITS OWN") == 0 && siteHas(url, "a-boss", NULL));
    shot("branches-there");
    Answer = false;
    tap(AT_DELETE, AT_BUTTONS);
    assert(Asked == 3 && siteHas(url, "a-boss", NULL) && strcmp(Screen.rows[0], "DELETE a-boss FROM local?") == 0);
    Answer = true;

    // another device took it out of the server: a pull takes it out of the list
    siteDelete(url, "a-boss");
    gitscreen_pull(&Screen);
    settle();
    assert(Screen.branches == 1);

    // what is not there is said, and nothing changes
    gitscreen_switch(&Screen, "none");
    assert(Screen.status.color == tic_color_red && strcmp(Screen.current, "main") == 0);
    gitscreen_merge(&Screen, "none");
    assert(Screen.status.color == tic_color_red);
    gitscreen_delete(&Screen, "none");
    assert(Screen.status.color == tic_color_red && Asked == 3);
    assert(!Screen.changed && memcmp(&red, &Tic->cart.bank0.tiles.data[9], sizeof red) == 0);
    puts("git screen branches ok");
}

// What the tab does not say at once: a branch that moved, one with no cart, a
// name with no room, more of them than the list has.
static void testBranchEdges(void)
{
    static tic_cartridge game, other, mine;
    static const char Long[] = "a-very-long-name-for-a-branch-that-tries-the-second-boss-with-new-sounds";
    char url[160];

    snprintf(url, sizeof url, "%s/edges.git", Root);
    siteMake(url, "main");
    newCart("edges", url);
    type("start");
    keyFrame(tic_key_return);
    memcpy(&game, &Tic->cart, sizeof game);
    gitscreen_push(&Screen);
    settle();
    assert(Screen.commits == 1 && !Screen.ahead);

    // the other device has two more, and a page about the game
    tic_git_result result;
    tic_git* device = phone(url, "edges-phone.git");
    memcpy(&other, &game, sizeof other);
    assert(tic_git_create(device, "one", NULL, &result));
    hero(&other.bank0.tiles.data[2], 3);
    publish(device, &other, "one");
    assert(tic_git_switch(device, "main", &result) && tic_git_create(device, Long, NULL, &result));
    memcpy(&other, &game, sizeof other);
    hero(&other.bank0.tiles.data[3], 4);
    publish(device, &other, "long");
    siteAdd(url, "pages", "index.html");

    gitscreen_pull(&Screen);
    settle();
    gitscreen_show_branches(&Screen);
    frame();
    assert(Screen.branches == 4 && !Screen.branch[rowOf("one")].here && Screen.branch[rowOf(Long)].news == 1);

    // a branch with a name longer than its place, in the list, the question,
    // the bar and what is said
    Screen.selected[GIT_BRANCHES] = rowOf(Long);
    tap(AT_SWITCH, AT_BUTTONS);
    assert(strcmp(Screen.current, Long) == 0 && memcmp(&other, &Tic->cart, sizeof other) == 0);
    assert(strcmp(Screen.status.text, "on a-very-long-name-fo~ now") == 0);
    shot("branch-long");
    tap(AT_NEW, AT_BUTTONS);
    shot("branch-long-new");
    gitscreen_escape(&Screen);

    // one with no cart leaves the one that is here
    gitscreen_switch(&Screen, "pages");
    frame();
    assert(strcmp(Screen.current, "pages") == 0 && memcmp(&other, &Tic->cart, sizeof other) == 0);
    assert(strstr(Screen.status.text, "no cart yet") && Screen.changed == 2);
    gitscreen_switch(&Screen, "main");
    assert(memcmp(&game, &Tic->cart, sizeof game) == 0);

    // one that moved there is not deleted before what it has is seen
    Asked = 0;
    assert(tic_git_switch(device, "one", &result) && tic_git_load(device, &other, lua(), &result));
    hero(&other.bank0.tiles.data[4], 5);
    publish(device, &other, "one more");
    gitscreen_delete(&Screen, "one");
    settle();
    assert(Asked == 1 && strcmp(Screen.rows[2], "1 COMMIT IS IN NO OTHER") == 0);
    assert(strstr(Screen.status.text, "PULL first") && siteHas(url, "one", NULL));
    gitscreen_pull(&Screen);
    settle();
    gitscreen_delete(&Screen, "one");
    settle();
    assert(Asked == 2 && strcmp(Screen.rows[2], "2 COMMITS ARE IN NO OTHER") == 0 && !siteHas(url, "one", NULL));
    assert(strcmp(Screen.status.text, "one is gone from the server") == 0 && Screen.branches == 3);

    // who opens with it keeps it
    gitscreen_switch(&Screen, Long);
    gitscreen_delete(&Screen, "main");
    assert(Asked == 3 && strcmp(Screen.rows[2], "THE SERVER KEEPS ITS OWN") == 0);
    gitscreen_delete(&Screen, "main");
    assert(Asked == 3 && strstr(Screen.status.text, "opens with this one"));
    gitscreen_switch(&Screen, "main");
    assert(memcmp(&game, &Tic->cart, sizeof game) == 0);

    // more than the list: a cart with work in it is still asked about
    for(s32 i = 0; i < GIT_LIST + 4; i++)
    {
        char name[16];
        snprintf(name, sizeof name, "x%02d", i);
        siteAdd(url, name, "README.md");
    }

    gitscreen_pull(&Screen);
    settle();
    assert(Screen.branches == GIT_LIST);
    memcpy(&mine, &game, sizeof mine);
    hero(&mine.bank0.tiles.data[5], 1);
    memcpy(&Tic->cart, &mine, sizeof mine);
    Asked = 0;
    Answer = false;
    gitscreen_switch(&Screen, "x67");
    assert(Asked == 1 && memcmp(&mine, &Tic->cart, sizeof mine) == 0);
    Answer = true;
    shot("branches-many");
    tic_git_close(device);

    // who signs is asked first, and the branch is the one it was for
    char folder[128];
    tic_gitlink* before = Link;

    snprintf(url, sizeof url, "%s/unsigned/server.git", Root);
    snprintf(folder, sizeof folder, "%s/unsigned", Root);
    siteMake(url, "main");
    device = phone(url, "unsigned-phone.git");
    publish(device, &game, "start");

    for(s32 i = 0; i < 2; i++)
    {
        assert(tic_git_switch(device, "main", &result) && tic_git_create(device, i ? "blue" : "red", NULL, &result));
        memcpy(&other, &game, sizeof other);
        hero(&other.bank0.tiles.data[2 + i], 3);
        publish(device, &other, i ? "blue" : "red");
    }

    tic_git_close(device);

    struct tic_fs* fs = tic_fs_create(folder, NULL);
    Link = Screen.deps.link = gitlink_create(fs, true);
    gitscreen_clone(&Screen, url);
    settle();
    assert(Screen.commits == 1 && !*gitlink_name(Link));
    gitscreen_merge(&Screen, "red");
    assert(Screen.panel == GIT_AUTHOR);
    gitscreen_switch(&Screen, "blue");
    frame();
    assert(strcmp(Screen.current, "blue") == 0 && !Tic->cart.bank0.tiles.data[2].data[2]);
    type("Bia");
    keyFrame(tic_key_return);
    type("bia@example.com");
    keyFrame(tic_key_return);
    assert(Screen.panel == GIT_NO_PANEL && strstr(Screen.status.text, "red is here now"));
    assert(Tic->cart.bank0.tiles.data[2].data[2] && Tic->cart.bank0.tiles.data[3].data[2] && Screen.ahead == 2);

    gitlink_close(Link);
    free(fs);
    Link = Screen.deps.link = before;
    puts("git screen branch edges ok");
}

// A cart that has only the line of a clone is no one's work; with anything
// else in it, it is asked about.
static void testBlank(void)
{
    char url[160];
    snprintf(url, sizeof url, "%s/blank.git", Root);
    siteMake(url, "main");

    gitscreen_clone(&Screen, url);
    settle();
    assert(!Screen.commits);

    tic_git* device = phone(url, "blank-phone.git");
    static tic_cartridge game;
    snprintf(game.code.data, 256, "-- title: theirs\n-- repo: %s\nfunction TIC() end\n", url);
    publish(device, &game, "theirs");
    tic_git_close(device);

    Asked = 0;
    Answer = false;

    // the colours, the cover, the last bank
    u8* const Work[] = {
        &Tic->cart.bank0.palette.vbank0.data[4],
        &Tic->cart.bank0.palette.vbank1.data[4],
        &Tic->cart.bank0.screen.data[9],
        &Tic->cart.banks[TIC_BANKS - 1].map.data[1],
    };

    for(s32 i = 0; i < COUNT_OF(Work); i++)
    {
        const u8 was = *Work[i];
        *Work[i] ^= 1;
        gitscreen_pull(&Screen);
        assert(Asked == i + 1 && gitlink_running(Link) == GITLINK_NOTHING);
        *Work[i] = was;
    }

    Answer = true;
    gitscreen_pull(&Screen);
    settle();
    assert(Asked == COUNT_OF(Work) && strstr(Tic->cart.code.data, "title: theirs"));
    puts("git screen blank ok");
}

// A cart's tiles are in its own colours, whatever the studio's are.
static void testColors(void)
{
    char url[160];
    snprintf(url, sizeof url, "%s/colors.git", Root);
    siteMake(url, "main");
    gitscreen_clone(&Screen, url);
    settle();

    tic_tile* tile = &Tic->cart.bank0.tiles.data[1];
    tic_rgb* own = Tic->cart.bank0.palette.vbank0.colors;

    for(s32 i = 0; i < TIC_SPRITESIZE * TIC_SPRITESIZE; i++)
        tic_tool_poke4(tile->data, i, (u8)(i % TIC_PALETTE_SIZE));

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
        own[i] = (tic_rgb){(u8)(250 - i * 13), (u8)(i * 16), (u8)(90 + i * 37 % 128)};

    Screen.tab = GIT_CHANGES;
    gitscreen_enter(&Screen);
    frame();
    shot("colors");

    // none of them is the studio's: all but one are as they are, and that one
    // is the closest the studio has to any
    const tic_blitpal studio = tic_tool_palette_blit(&Palette, TIC80_PIXEL_COLOR_RGBA8888);
    tic_blitpal colors = tic_tool_palette_blit(&Tic->cart.bank0.palette.vbank0, TIC80_PIXEL_COLOR_RGBA8888);
    s32 closest = INT32_MAX, which = 0, match = 0;

    for(s32 i = 0; i < TIC_PALETTE_SIZE * TIC_PALETTE_SIZE; i++)
    {
        const tic_rgb *a = &own[i / TIC_PALETTE_SIZE], *b = &Palette.colors[i % TIC_PALETTE_SIZE];
        const s32 distance = (a->r - b->r) * (a->r - b->r) + (a->g - b->g) * (a->g - b->g) + (a->b - b->b) * (a->b - b->b);

        if(distance < closest)
        {
            closest = distance;
            which = i / TIC_PALETTE_SIZE;
            match = i % TIC_PALETTE_SIZE;
        }
    }

    assert(closest && !placesOf(tile, &colors, 1));
    colors.data[which] = studio.data[match];
    assert(placesOf(tile, &colors, 1) == 1);

    // with one that the studio has too, there is nothing to give up
    own[6] = Palette.colors[3];
    gitscreen_enter(&Screen);
    frame();
    colors = tic_tool_palette_blit(&Tic->cart.bank0.palette.vbank0, TIC80_PIXEL_COLOR_RGBA8888);
    assert(placesOf(tile, &colors, 1) == 1);

    // a panel is over the list, and the tiles of it are gone
    Screen.panel = GIT_AUTHOR;
    frame();
    assert(!placesOf(tile, &colors, 1));

    VBANK(Tic, 1)
    {
        for(s32 i = 0; i < TIC80_WIDTH * TIC80_HEIGHT; i++)
            assert(tic_tool_peek4(Tic->ram->vram.screen.data, i) == Tic->ram->vram.vars.clear);
    }

    assert(gitscreen_escape(&Screen));
    puts("git screen colors ok");
}

// The Edit menu over the fields: a token goes in and not out.
static void testClipboard(void)
{
    Screen.tab = GIT_CHANGES;
    gitscreen_enter(&Screen);
    frame();
    snprintf(Clipboard, sizeof Clipboard, " from the menu\n");
    GitClipboard.paste(&Screen);
    assert(strcmp(Screen.message.text, "from the menu") == 0);

    Clipboard[0] = '\0';
    GitClipboard.cut(&Screen);
    assert(!Screen.message.text[0] && strcmp(Clipboard, "from the menu") == 0);

    Screen.panel = GIT_TOKEN;
    snprintf(Clipboard, sizeof Clipboard, "abc");
    GitClipboard.paste(&Screen);
    snprintf(Clipboard, sizeof Clipboard, "other");
    GitClipboard.copy(&Screen);
    GitClipboard.cut(&Screen);
    assert(strcmp(Screen.token.text, "abc") == 0 && strcmp(Clipboard, "other") == 0);
    gitscreen_escape(&Screen);

    assert(gitlink_same("https://a.b/c", "https://a.b/c.git") && gitlink_same("https://a.b/c/", "https://a.b/c"));
    assert(!gitlink_same("https://a.b/c", "https://a.b/d") && !gitlink_same("", ""));
    puts("git screen clipboard ok");
}

int main(void)
{
    snprintf(Root, sizeof Root, "git-screen-test-%ld", (long)time(NULL));
    snprintf(Server, sizeof Server, "%s/server.git", Root);

    tic_git_result result;
    tic_git* server = tic_git_open(Server, &result);
    assert(server);
    tic_git_close(server);

    for(s32 i = 0; i < TIC_PALETTE_SIZE; i++)
        Palette.colors[i] = (tic_rgb){(u8)(Colors[i] >> 16), (u8)(Colors[i] >> 8), (u8)Colors[i]};

    Tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(Tic);

    struct tic_fs* fs = tic_fs_create(Root, NULL);
    assert(fs);

    testRepoLine();
    testUrls(fs);

    Link = gitlink_create(fs, true);
    testFlow();
    testPull();
    testHistory();
    testConflicts();
    testToken();
    testLogin();
    testClone();
    testSite();
    testBranches();
    testBranchEdges();
    testBlank();
    testColors();
    testClipboard();

    gitlink_close(Link);
    free(fs);
    tic_core_close(Tic);
    puts("git screen tests passed");
    return 0;
}
