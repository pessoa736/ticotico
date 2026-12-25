/* The git screen and the link under it, without the studio: a cart is linked,
 * signed, committed and pushed from the screen, a second place changes it
 * through the same repository, and what clashes is chosen in the tab. The
 * filesystem is a real one in git-screen-test-<time>, under the folder it
 * runs in; the repositories are local paths. TIC_GIT_SHOT=<prefix> saves the
 * screens as <prefix>-<name>.ppm.
 *
 * Target git-screen-test in cmake/tests.cmake; `ctest -R git-screen` runs it.
 */
#include "studio/editors/git/gitscreen.h"
#include "studio/fs.h"
#include "studio/net.h"
#include "studio/paths.h"
#include "script.h"
#include "core/core.h"
#include "tools.h"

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

// sweetie 16, the studio's palette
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
    {
        const u32 c = Colors[tic_tool_peek4(Tic->ram->vram.screen.data, i)];
        fputc(c >> 16 & 0xff, file);
        fputc(c >> 8 & 0xff, file);
        fputc(c & 0xff, file);
    }

    fclose(file);
}

static void start(void)
{
    const GitDeps deps = {
        .tic = Tic,
        .mouse = Mouse,
        .link = Link,
        .palette = &Palette,
        .loaded = loaded,
        .save = save,
        .confirm = confirm,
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

    keyFrame(tic_key_tab);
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

    static tic_tile green;
    hero(&green, 6);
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

// The Edit menu over the fields: a token goes in and not out.
static void testClipboard(void)
{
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
    testClone();
    testClipboard();

    gitlink_close(Link);
    free(fs);
    tic_core_close(Tic);
    puts("git screen tests passed");
    return 0;
}
