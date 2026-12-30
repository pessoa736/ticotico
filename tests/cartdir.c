// A cart as a folder of text files (studio/cartdir.h): it comes back as it
// was, a save writes what changed and takes out only what was the cart's, and
// a merge that was not finished stops both ways.

#undef NDEBUG
#include "studio/cartdir.h"
#include "studio/fs.h"
#include "script.h"
#include "tools.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct tic_net;

#include "studio/net.h"

// ASCII and accents in the path: Windows takes another way for them
#define FOLDER "cartdir-test-jo\xc3\xa3o"

void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    (void)url;
    (void)callback;
    (void)calldata;

    assert(!"nothing comes from the network");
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

    assert(!"nothing goes to the network");
}

void tic_sys_open_path(const char* path)
{
    (void)path;

    assert(!"nothing here opens a folder");
}

static const tic_script* Lua;
static tic_cartridge Cart, Back;
static CartDir Dir;
static char Error[CARTDIR_ERROR];

static bool wipeFile(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    char path[TICNAME_MAX * 2];
    snprintf(path, sizeof path, "%s%s%s", (const char*)data, name, dir ? "/" : "");

    if(dir)
    {
        fs_enum(path, wipeFile, path);
        path[strlen(path) - 1] = '\0';
        assert(fs_rmdir(path));
    }
    else
        assert(fs_remove(path));

    return true;
}

static void wipe(void)
{
    char folder[] = FOLDER "/";

    if(fs_isdir(FOLDER))
    {
        // the listing leaves out what begins with a dot
        fs_enum(folder, wipeFile, folder);
        fs_remove(FOLDER "/.gitignore");
        fs_remove(FOLDER "/.gitattributes");
        assert(fs_rmdir(FOLDER));
    }
}

static const char* file(const char* name)
{
    static char path[TICNAME_MAX];
    snprintf(path, sizeof path, FOLDER "/%s", name);
    return path;
}

static void putText(const char* name, const char* text)
{
    assert(fs_write(file(name), text, (s32)strlen(text)));
}

static bool is(const char* name, const char* text)
{
    s32 size = 0;
    char* bytes = fs_read(file(name), &size);
    const bool same = bytes && size == (s32)strlen(text) && memcmp(bytes, text, size) == 0;

    free(bytes);
    return same;
}

static void setCode(const char* code)
{
    memset(&Cart.code, 0, sizeof Cart.code);
    snprintf(Cart.code.data, sizeof Cart.code.data, "%s", code);
}

#define MAIN  "-- title: folder\n-- script: lua\nfunction TIC() cls(0) end\n"
#define ENEMY "return {hp = 3}\n"

static void newCart(void)
{
    memset(&Cart, 0, sizeof Cart);
    setCode(MAIN "-- @@@ file: enemy.lua\n" ENEMY "-- @@@ file: levels.txt\n1 2 3\n");
    memset(Cart.banks[0].tiles.data[1].data, 0x12, sizeof(tic_tile));
    memset(Cart.banks[1].map.data + TIC_MAP_WIDTH * 5, 7, TIC_MAP_WIDTH);
}

static bool load(void)
{
    return cartdir_load(&Dir, FOLDER, Lua, &Back, Error);
}

static bool save(void)
{
    return cartdir_save(&Dir, FOLDER, Lua, &Cart, Error);
}

static void testRoundTrip(void)
{
    wipe();
    newCart();

    assert(!cartdir_is(FOLDER) && cartdir_stamp(FOLDER) == 0);
    assert(cartdir_create(&Dir, FOLDER, Lua, &Cart, Error));
    assert(cartdir_is(FOLDER) && cartdir_stamp(FOLDER) != 0);

    assert(is("main.lua", MAIN) && is("enemy.lua", ENEMY) && is("levels.txt", "1 2 3\n"));
    assert(fs_exists(file("assets/tiles.txt")) && fs_exists(file("assets/map1.txt")));
    assert(is(".gitignore", "*.wasm\n") && fs_exists(file(".gitattributes")));

    assert(load() && memcmp(&Cart, &Back, sizeof Cart) == 0);

    // it is somebody's folder now
    assert(!cartdir_create(&Dir, FOLDER, Lua, &Cart, Error) && strstr(Error, "already"));
    puts("round trip ok");
}

static void testSave(void)
{
    wipe();
    newCart();
    assert(fs_mkdir(FOLDER));

    // not the cart's, before and after
    putText("LICENSE", "mine\n");
    putText(".gitignore", "*.bak\n");
    assert(cartdir_create(&Dir, FOLDER, Lua, &Cart, Error));
    assert(is(".gitignore", "*.bak\n"));

    // a file somebody else put there since is not the save's to delete
    putText("boss.lua", "return 9\n");

    // a file goes, a part goes, one comes
    setCode(MAIN "-- @@@ file: door.lua\nreturn 1\n");
    memset(&Cart.banks[1].map, 0, sizeof Cart.banks[1].map);

    const u64 before = cartdir_stamp(FOLDER);
    assert(save());
    assert(cartdir_stamp(FOLDER) != before);

    assert(!fs_exists(file("enemy.lua")) && !fs_exists(file("levels.txt")) && !fs_exists(file("assets/map1.txt")));
    assert(is("door.lua", "return 1\n") && is("boss.lua", "return 9\n") && is("LICENSE", "mine\n"));

    // only the letters' case changed: one file on some systems, two on others
    setCode(MAIN "-- @@@ file: Door.lua\nreturn 1\n");
    assert(save());
    assert(is("Door.lua", "return 1\n"));
    assert(fs_remove(file("boss.lua")));
    assert(load() && strcmp(Back.code.data, Cart.code.data) == 0);

    puts("save ok");
}

// Another editor's file: Windows' line ends, a mark at the start, no last line
// end. A save with nothing new leaves it.
static void testOtherEditors(void)
{
    wipe();
    newCart();
    assert(cartdir_create(&Dir, FOLDER, Lua, &Cart, Error));

    static const char Windows[] = "\xef\xbb\xbf-- script: lua\r\nx = 1\r\nfunction TIC() end\r\n";
    putText("main.lua", Windows);
    putText("enemy.lua", "return 4");

    assert(load());
    assert(strcmp(Back.code.data, "-- script: lua\nx = 1\nfunction TIC() end\n-- @@@ file: enemy.lua\nreturn 4\n-- @@@ file: levels.txt\n1 2 3\n") == 0);

    memcpy(&Cart, &Back, sizeof Cart);
    assert(save() && is("main.lua", Windows));
    puts("other editors ok");
}

static void testRefused(void)
{
    wipe();
    newCart();
    assert(cartdir_create(&Dir, FOLDER, Lua, &Cart, Error));

    // a merge to finish: nothing is read, and nothing is written over it
    static const char Merge[] = "<<<<<<< HEAD\nreturn 1\n=======\nreturn 2\n>>>>>>> other\n";
    putText("enemy.lua", Merge);
    memset(&Back, 0x55, sizeof Back);
    assert(!load() && strcmp(Error, "finish the merge in enemy.lua") == 0);
    assert((u8)Back.code.data[0] == 0x55);

    setCode("-- script: lua\n-- @@@ file: enemy.lua\nreturn 5\n");
    assert(!save() && strcmp(Error, "finish the merge in enemy.lua") == 0);
    assert(is("enemy.lua", Merge) && is("main.lua", MAIN));
    putText("enemy.lua", ENEMY);

    // a cart from anyone does not choose where its files go
    static const char* const Names[] = {"../out.lua", "/tmp/out.lua", "a/b.lua", "..\\out.lua", "c:out.lua", ".bashrc", "assets/tiles.txt"};

    for(s32 i = 0; i < COUNT_OF(Names); i++)
    {
        char code[128];
        snprintf(code, sizeof code, "-- script: lua\n-- @@@ file: %s\nreturn 6\n", Names[i]);
        setCode(code);
        assert(!save());
        assert(is("main.lua", MAIN));
    }

    assert(!fs_exists("out.lua") && !fs_exists("/tmp/out.lua"));

    setCode("-- script: lua\n-- @@@ file: a.lua\nreturn 1\n-- @@@ file: A.lua\nreturn 2\n");
    assert(!save() && strcmp(Error, "two files are called A.lua") == 0);

    // no main file, no cart
    assert(fs_remove(file("main.lua")));
    assert(!cartdir_is(FOLDER) && !load() && strstr(Error, "no main file"));

    // and no folder, no save
    wipe();
    newCart();
    assert(!save() && !fs_isdir(FOLDER));
    puts("refused ok");
}

// The module of a cart in C goes beside its source, and out with it.
static void testModule(void)
{
    wipe();
    newCart();
    memset(Cart.binary.data, 0xab, 1000);
    Cart.binary.size = 1000;

    assert(cartdir_create(&Dir, FOLDER, Lua, &Cart, Error));
    assert(fs_exists(file("assets/module.wasm")));
    assert(load() && memcmp(&Cart, &Back, sizeof Cart) == 0);

    memset(&Cart.binary, 0, sizeof Cart.binary);
    assert(save() && !fs_exists(file("assets/module.wasm")));
    puts("module ok");
}

// The language of the folder is its own, whatever cart was open.
static void testLanguage(void)
{
    wipe();
    assert(fs_mkdir(FOLDER));
    putText("main.js", "// script: js\nfunction TIC() {}\n");
    putText("other.js", "exports.a = 1\n");

    assert(load());
    memcpy(&Cart, &Back, sizeof Cart);
    assert(cartdir_save(&Dir, FOLDER, tic_script_for_file("main.js", 7, Lua, Cart.code.data), &Cart, Error));
    assert(!fs_isdir(file("assets")) && !fs_exists(file("main.lua")));
    assert(strcmp(Back.code.data, "// script: js\nfunction TIC() {}\n// @@@ file: other.js\nexports.a = 1\n") == 0);
    puts("language ok");
}

int main(void)
{
    FOREACH_LANG(script)
    if(strcmp(script->name, "lua") == 0)
        Lua = script;

    assert(Lua);

    testRoundTrip();
    testSave();
    testOtherEditors();
    testRefused();
    testModule();
    testLanguage();

    wipe();
    puts("cartdir-test: OK");
    return 0;
}
