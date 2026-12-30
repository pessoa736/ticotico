/* The studio's three services without the studio: a filesystem on its own
 * temporary root, a config written and read back, and a cart saved, reloaded,
 * auto-saved and loaded from a path and from the site — every notification
 * recorded by the test. */
#include "studio/backup.h"
#include "studio/fs.h"
#include "studio/config.h"
#include "studio/net.h"
#include "studio/rom.h"
#include "studio/paths.h"
#include "studio/recent.h"
#include "core/core.h"
#include "tools.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <utime.h>

// The test's network: a request is held until the test answers it; no socket opens.
static net_get_callback NetCallback;
static void* NetCalldata;
static char NetUrl[TICNAME_MAX];

void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    assert(!NetCallback);

    NetCallback = callback;
    NetCalldata = calldata;
    snprintf(NetUrl, sizeof NetUrl, "%s", url);
}

// The shelf's requests over the primitive: one held request, answered by the
// test.
static net_request_callback RequestCallback;
static void* RequestCalldata;
static char RequestUrl[TICNAME_MAX * 2];

void tic_net_request(tic_net* net, net_method method, const char* url, const net_header* headers, s32 headersCount, const void* body, s32 bodySize, net_request_callback callback, void* calldata)
{
    (void)net;
    (void)method;
    (void)headers;
    (void)headersCount;
    (void)body;
    (void)bodySize;
    assert(!RequestCallback);

    RequestCallback = callback;
    RequestCalldata = calldata;
    snprintf(RequestUrl, sizeof RequestUrl, "%s", url);
}

static void answerRequestData(const void* data, s32 size)
{
    assert(RequestCallback);

    net_request_callback callback = RequestCallback;
    void* calldata = RequestCalldata;
    RequestCallback = NULL;

    net_request_data answer = {
        .type = net_request_done,
        .done = {.status = 200, .size = size, .data = (u8*)data},
        .calldata = calldata,
        .url = RequestUrl,
    };

    callback(&answer);
}

static bool remoteSignedIn(void* data)
{
    (void)data;
    return true;
}

static const char* remoteToken(void* data)
{
    (void)data;
    return "tok123";
}

static void answerNetData(const void* data, s32 size)
{
    assert(NetCallback);

    net_get_callback callback = NetCallback;
    void* calldata = NetCalldata;
    NetCallback = NULL;

    net_get_data answer = {
        .type = net_get_done,
        .done = {.size = size, .data = (u8*)data},
        .calldata = calldata,
        .url = NetUrl,
    };

    callback(&answer);
}

static void answerNetJson(const char* json)
{
    answerNetData(json, (s32)strlen(json));
}

// The host the services notify; every callback lands here.
typedef struct
{
    s32 changed;
    s32 loaded;
    s32 saved;
} Host;

static void onChanged(void* host)
{
    ((Host*)host)->changed++;
}

static void onLoaded(void* host)
{
    ((Host*)host)->loaded++;
}

static void onSaved(void* host)
{
    ((Host*)host)->saved++;
}

// The platform's default key mapping: here the test is the platform.
void tic_sys_default_mapping(tic_mapping* mapping)
{
    memset(mapping, 0, sizeof(tic_mapping));
}

// The file manager the editor file system asks for; the test opens nothing.
void tic_sys_open_path(const char* path)
{
    (void)path;
}

typedef struct
{
    bool sawFile;
    bool done;
} EnumData;

static bool onEnumItem(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;
    (void)dir;

    if(strcmp(name, "fs-smoke.tico") == 0)
        ((EnumData*)data)->sawFile = true;

    return true;
}

static void onEnumDone(void* data)
{
    ((EnumData*)data)->done = true;
}

static void onSaveDone(const char* name, fs_result result, void* data)
{
    (void)name;
    *(bool*)data = result.code == FS_OK;
}

static bool saveFile(tic_fs* fs, const char* name, const void* data, s32 size)
{
    bool saved = false;
    tic_fs_save(fs, name, data, size, onSaveDone, &saved);
    return saved;
}

typedef struct
{
    u8 bytes[TICNAME_MAX];
    s32 size;
    fs_result result;
} ReadAnswer;

static void onReadDone(const char* name, const u8* bytes, s32 size, fs_result result, void* data)
{
    (void)name;

    ReadAnswer* read = data;
    read->result = result;
    read->size = MIN(size, (s32)sizeof read->bytes);
    memcpy(read->bytes, bytes, read->size);
}

static ReadAnswer readFile(tic_fs* fs, const char* name)
{
    ReadAnswer read = {0};
    tic_fs_load(fs, name, onReadDone, &read);
    return read;
}

static void testFilesystem(tic_fs* fs)
{
    const char* name = "fs-smoke.tico";
    static const u8 payload[] = {0xde, 0xad, 0xbe, 0xef};

    tic_fs_delfile(fs, name);

    assert(saveFile(fs, name, payload, sizeof payload));
    assert(tic_fs_exists(fs, name));

    // A save replaces what the name held.
    assert(saveFile(fs, name, payload, sizeof payload));

    ReadAnswer read = readFile(fs, name);
    assert(read.result.code == FS_OK);
    assert(read.size == (s32)sizeof payload);
    assert(memcmp(read.bytes, payload, sizeof payload) == 0);

    EnumData enumData = {0};
    tic_fs_enum(fs, onEnumItem, onEnumDone, &enumData);
    assert(enumData.done);
    assert(enumData.sawFile);

    char dir[TICNAME_MAX];
    tic_fs_dir(fs, dir);
    assert(dir[0] == '\0');

    tic_fs_changedir(fs, "downloads");
    tic_fs_dir(fs, dir);
    assert(strcmp(dir, "downloads") == 0);
    tic_fs_dirback(fs);
    tic_fs_dir(fs, dir);
    assert(dir[0] == '\0');

    tic_fs_delfile(fs, name);
    assert(!tic_fs_exists(fs, name));

    puts("fs ok");
}

static void testSaveWorking(tic_fs* fs)
{
    // A mount with no local storage, as the site: the working-directory write
    // fails and the capture goes to the app root.
    tic_fs_changedir(fs, "site-mount");

    const char* path = tic_fs_savefile(fs, "shot.gif", "gif", 3);
    assert(path);

    char saved[TICNAME_MAX * 3];
    snprintf(saved, sizeof saved, "%s", path);
    assert(strcmp(saved, tic_fs_pathroot(fs, "shot.gif")) == 0);
    assert(fs_exists(tic_fs_pathroot(fs, "shot.gif")));

    tic_fs_homedir(fs);
    tic_fs_delfile(fs, "shot.gif");

    // A local directory keeps the capture where the prompt points.
    tic_fs_changedir(fs, "downloads");

    path = tic_fs_savefile(fs, "shot.gif", "gif", 3);
    assert(path);
    snprintf(saved, sizeof saved, "%s", path);
    assert(strcmp(saved, tic_fs_path(fs, "shot.gif")) == 0);
    assert(fs_exists(tic_fs_pathroot(fs, "downloads/shot.gif")));

    tic_fs_delfile(fs, "shot.gif");
    tic_fs_dirback(fs);

    puts("save working ok");
}

static void testConfig(tic_mem* tic, tic_fs* fs)
{
    Host host = {0};

    tic_fs_delfile(fs, CONFIG_TIC_PATH);
    tic_fs_delfile(fs, TIC_LOCAL_VERSION "options.json");

    Config* first = calloc(1, sizeof(Config));
    assert(first);
    initConfig(first, tic, fs, onChanged, &host);

    // The defaults alone notify once: the embedded config cart is read
    // through the path a written one is.
    assert(host.changed == 1);

    first->data.options.volume = 9;
#if defined(BUILD_EDITORS)
    first->data.options.codeMinimap = true;
    first->data.options.spriteBpp = tic_bpp_2;
#endif
    first->saveOptions(first);

    // config.tic is a cart whose code carries the options JSON; a save takes
    // the machine's cart, so put a different UI_SCALE there first.
    strcpy(tic->cart.code.data, "{\"UI_SCALE\":7}");
    first->saveConfigCart(first);
    assert(host.changed == 2);
    assert(first->data.uiScale == 7);

    Config* second = calloc(1, sizeof(Config));
    assert(second);
    initConfig(second, tic, fs, onChanged, &host);

    // Once for the defaults, once for the config.tic the first one wrote.
    assert(host.changed == 4);
    assert(second->data.uiScale == 7);
    assert(second->data.options.volume == 9);
#if defined(BUILD_EDITORS)
    assert(second->data.options.codeMinimap);
    assert(second->data.options.spriteBpp == tic_bpp_2);
#endif

    freeConfig(first);
    freeConfig(second);

    puts("config ok");
}

static void writeOptions(tic_fs* fs, const char* folder, const char* json, s32 date)
{
    char path[TICNAME_MAX];
    snprintf(path, sizeof path, TIC_LOCAL "%s", folder);
    tic_fs_makedir(fs, path);

    snprintf(path, sizeof path, TIC_LOCAL "%s/options.json", folder);
    assert(tic_fs_saveroot(fs, path, json, (s32)strlen(json), true));
    assert(utime(tic_fs_pathroot(fs, path), &(struct utimbuf){date, date}) == 0);
}

// The first start of a version takes the options of the one used last.
static void testOptionsOfLastVersion(tic_mem* tic, tic_fs* fs)
{
    Host host = {0};

    tic_fs_delfile(fs, TIC_LOCAL_VERSION "options.json");

    writeOptions(fs, "aaa", "{\"volume\":3}", 3000);
    writeOptions(fs, "bbb", "{\"volume\":5, \"openLast\":true}", 5000);
    writeOptions(fs, "ccc", "{\"volume\":4}", 4000);

    Config* config = calloc(1, sizeof(Config));
    initConfig(config, tic, fs, onChanged, &host);
    assert(config->data.options.volume == 5);
    assert(config->data.options.openLast);

    config->data.options.volume = 6;
    config->data.options.openLast = false;
    freeConfig(config);

    // Its own from then on, whatever the others say.
    writeOptions(fs, "aaa", "{\"volume\":3}", 2000000000);

    config = calloc(1, sizeof(Config));
    initConfig(config, tic, fs, onChanged, &host);
    assert(config->data.options.volume == 6);
    assert(!config->data.options.openLast);
    freeConfig(config);

    static const char* Folders[] = {"aaa", "bbb", "ccc"};

    for(s32 i = 0; i < COUNT_OF(Folders); i++)
    {
        char path[TICNAME_MAX];
        snprintf(path, sizeof path, TIC_LOCAL "%s/options.json", Folders[i]);
        tic_fs_delfile(fs, path);
        snprintf(path, sizeof path, TIC_LOCAL "%s", Folders[i]);
        tic_fs_deldir(fs, path);
    }

    puts("options of last version ok");
}

static void openCart(Recent* recent, tic_fs* fs, const char* name)
{
    CartName cart = {0};

    snprintf(cart.name, sizeof cart.name, "%s", name);
    snprintf(cart.path, sizeof cart.path, "%s", tic_fs_path(fs, name));
    recent_update(recent, &cart);
}

static bool labelIs(const Recent* recent, s32 index, const char* text)
{
    char label[24];

    recent_label(recent, index, label, sizeof label);

    return strcmp(label, text) == 0;
}

static void testRecent(tic_fs* fs)
{
    Recent recent;

    recent_init(&recent, fs);
    assert(!recent_path(&recent, 0));
    assert(labelIs(&recent, 0, ""));

    saveFile(fs, "one.tico", "1", 1);
    saveFile(fs, "two.tico", "2", 1);
    saveFile(fs, "downloads/one.tico", "3", 1);
    saveFile(fs, "a-very-long-name-of-a-cart-2.tico", "4", 1);

    openCart(&recent, fs, "one.tico");
    openCart(&recent, fs, "two.tico");
    assert(labelIs(&recent, 0, "two.tico"));
    assert(labelIs(&recent, 1, "one.tico"));

    // Not carts to go back to: one of the site, the config, one with no name.
    openCart(&recent, fs, "/tic80.com/play/cart.tic");
    openCart(&recent, fs, CONFIG_TIC_PATH);
    openCart(&recent, fs, "");
    assert(!recent_path(&recent, 2));

    // A cart opened again goes first, and is there once.
    openCart(&recent, fs, "one.tico");
    assert(labelIs(&recent, 0, "one.tico"));
    assert(labelIs(&recent, 1, "two.tico"));
    assert(!recent_path(&recent, 2));

    // The same name in another folder, from inside it and by its whole path.
    tic_fs_changedir(fs, "downloads");
    openCart(&recent, fs, "one.tico");
    assert(strcmp(recent_path(&recent, 0), "downloads/one.tico") == 0);
    assert(labelIs(&recent, 0, "downloads/one.tico"));
    openCart(&recent, fs, "/two.tico");
    assert(strcmp(recent_path(&recent, 0), "two.tico") == 0);
    tic_fs_homedir(fs);

    openCart(&recent, fs, "a-very-long-name-of-a-cart-2.tico");
    assert(labelIs(&recent, 0, "..name-of-a-cart-2.tico"));

    // A file from outside the folder.
    {
        CartName cart = {.name = "out.tico", .path = "/somewhere/out.tico", .launched = true};
        recent_update(&recent, &cart);
        assert(recent_outside(recent_path(&recent, 0)));
        assert(labelIs(&recent, 0, "out.tico"));
    }

    recent_free(&recent);

    // The next run has the same list.
    recent_init(&recent, fs);
    assert(strcmp(recent_path(&recent, 0), "/somewhere/out.tico") == 0);
    assert(strcmp(recent_path(&recent, 2), "two.tico") == 0);
    recent_remove(&recent, 0);
    assert(strcmp(recent_path(&recent, 1), "two.tico") == 0);

    // No more than the menu holds.
    for(s32 i = 0; i < RECENT_MAX + 2; i++)
    {
        char name[TICNAME_MAX];
        snprintf(name, sizeof name, "cart%i.tico", i);
        saveFile(fs, name, "5", 1);
        openCart(&recent, fs, name);
        tic_fs_delfile(fs, name);
    }

    assert(recent_path(&recent, RECENT_MAX - 1));
    assert(!recent_path(&recent, RECENT_MAX));

    recent_free(&recent);

    tic_fs_delfile(fs, "one.tico");
    tic_fs_delfile(fs, "two.tico");
    tic_fs_delfile(fs, "downloads/one.tico");
    tic_fs_delfile(fs, "a-very-long-name-of-a-cart-2.tico");
    tic_fs_delfile(fs, TIC_LOCAL "recent.txt");

    puts("recent ok");
}

typedef struct
{
    bool done;
    fs_result result;
} LoadAnswer;

static void onLoadAnswer(fs_result result, void* data)
{
    LoadAnswer* answer = data;
    answer->done = true;
    answer->result = result;
}

typedef struct
{
    bool done;
    char name[TICNAME_MAX];
    fs_result result;
} SaveAnswer;

static void onSaveAnswer(const char* name, fs_result result, void* data)
{
    SaveAnswer* answer = data;
    answer->done = true;
    snprintf(answer->name, sizeof answer->name, "%s", name ? name : "");
    answer->result = result;
}

// The files' bytes under two names are the same.
static bool sameFile(tic_fs* fs, const char* a, const char* b)
{
    s32 sizeA = 0, sizeB = 0;
    void* dataA = fs_read(tic_fs_path(fs, a), &sizeA);
    void* dataB = fs_read(tic_fs_path(fs, b), &sizeB);
    const bool same = dataA && dataB && sizeA == sizeB && memcmp(dataA, dataB, sizeA) == 0;

    free(dataA);
    free(dataB);
    return same;
}

// A .tic opens as it did in TIC-80 and saves as it is; converting puts a .tico
// beside it and never touches the .tic, nor a .tico that is there.
static void testConvert(RomDeps own)
{
    Host heard = {0};
    own.host = &heard;

    const RomDeps* deps = &own;
    tic_mem* tic = deps->tic;
    tic_fs* fs = deps->fs;
    CartName* cart = deps->cart;
    static const char* Files[] = {"old.tic", "old.tico", "other.tic", "other.tico"};

    for(s32 i = 0; i < COUNT_OF(Files); i++)
        tic_fs_delfile(fs, Files[i]);

    SaveAnswer save = {0};
    rom_save_cart(deps, "old.tic", onSaveAnswer, &save);
    assert(save.result.code == FS_OK && strcmp(cart->name, "old.tic") == 0);
    rom_save_cart(deps, "other.tic", onSaveAnswer, &save);

    // Another file than the open one: the bytes are copied as they are.
    SaveAnswer copied = {0};
    rom_convert_cart(deps, "old.tic", onSaveAnswer, &copied);
    assert(copied.done && copied.result.code == FS_OK);
    assert(strcmp(copied.name, "old.tico") == 0);
    assert(sameFile(fs, "old.tic", "old.tico"));
    assert(strcmp(cart->name, "other.tic") == 0);

    rom_convert_cart(deps, "old.tic", onSaveAnswer, &copied);
    assert(copied.result.code == FS_EXISTS);

    // The open one takes what was not saved along, and is the .tico from now on.
    const s32 told = heard.saved;
    tic_tool_poke4(tic->cart.bank0.tiles.data[4].data, 0, 0x5);
    SaveAnswer open = {0};
    rom_convert_cart(deps, NULL, onSaveAnswer, &open);
    assert(open.done && open.result.code == FS_OK);
    assert(strcmp(cart->name, "other.tico") == 0);
    assert(strcmp(cart->path, tic_fs_path(fs, "other.tico")) == 0);
    assert(heard.saved == told + 1);
    assert(!sameFile(fs, "other.tic", "other.tico"));
    assert(sameFile(fs, "old.tic", "other.tic"));

    // Named, the open cart is converted the same way.
    tic_fs_delfile(fs, "old.tico");
    assert(rom_load_cart(deps, "old.tic"));
    assert(tic_tool_peek4(tic->cart.bank0.tiles.data[4].data, 0) == 0);
    rom_convert_cart(deps, "old.tic", onSaveAnswer, &open);
    assert(open.result.code == FS_OK && strcmp(cart->name, "old.tico") == 0);

    // Nothing else is converted: a .tico, a missing file, the studio's own.
    static const struct
    {
        const char* name;
        fs_code code;
    } Refused[] = {{NULL, FS_UNSUPPORTED}, {"old.tico", FS_UNSUPPORTED}, {"cover.png", FS_UNSUPPORTED}, {CONFIG_TIC_PATH, FS_UNSUPPORTED}, {"nothing.tic", FS_NOT_FOUND}};

    for(s32 i = 0; i < COUNT_OF(Refused); i++)
    {
        SaveAnswer refused = {0};
        rom_convert_cart(deps, Refused[i].name, onSaveAnswer, &refused);
        assert(refused.done && refused.result.code == Refused[i].code);
        assert(strcmp(cart->name, "old.tico") == 0);
    }

    assert(!tic_fs_exists(fs, "nothing.tico"));

    for(s32 i = 0; i < COUNT_OF(Files); i++)
        tic_fs_delfile(fs, Files[i]);

    assert(rom_load_cart(deps, "smoke.tico"));
    puts("convert ok");
}

static const char SiteCartListing[] =
    "{\"folders\":[],\"files\":[{\"name\":\"Site Cart\",\"hash\":\"abc\",\"filename\":\"site.tic\",\"id\":1}]}";

// A save over another keeps that one, and it can be put back in the editors.
static void testCopies(RomDeps own)
{
    Host heard = {0};
    own.host = &heard;

    const RomDeps* deps = &own;
    char folder[TICNAME_MAX], name[TICNAME_MAX];
    BackupCopy copies[BACKUP_COPIES];
    SaveAnswer save = {0};
    u8* pixels = deps->tic->cart.bank0.tiles.data[5].data;

    snprintf(folder, sizeof folder, "%s", tic_fs_pathroot(deps->fs, ""));

    tic_tool_poke4(pixels, 0, 0x1);
    rom_save_cart(deps, "kept", onSaveAnswer, &save);
    assert(save.result.code == FS_OK);
    assert(rom_backup_name(deps, name, sizeof name) && strcmp(name, "kept.tico") == 0);
    assert(backup_list(folder, name, copies) == 0);

    tic_tool_poke4(pixels, 0, 0x2);
    rom_save_cart(deps, NULL, onSaveAnswer, &save);
    assert(backup_list(folder, name, copies) == 1);

    s32 size = 0;
    void* data = backup_read(folder, name, &copies[0], &size);
    assert(data && rom_replace_bytes(deps, copies[0].ext, data, size));
    free(data);

    assert(tic_tool_peek4(pixels, 0) == 0x1);
    assert(strcmp(deps->cart->name, "kept.tico") == 0);

    printf("copies ok\n");
}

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
    }

    assert(dir ? fs_rmdir(path) : fs_remove(path));
    return true;
}

// The open cart goes into a folder and is that folder from then on: saves,
// copies, reloads, the ways to open it, and back to one file.
static void testFolder(RomDeps own)
{
    Host heard = {0};
    own.host = &heard;

    const RomDeps* deps = &own;
    tic_mem* tic = deps->tic;
    CartName* cart = deps->cart;
    char path[TICNAME_MAX], file[TICNAME_MAX * 2], error[CARTDIR_ERROR], folder[TICNAME_MAX], name[TICNAME_MAX];
    BackupCopy copies[BACKUP_COPIES];
    SaveAnswer save = {0};

    snprintf(folder, sizeof folder, "%s", tic_fs_pathroot(deps->fs, ""));
    snprintf(path, sizeof path, "%s", tic_fs_path(deps->fs, "game"));

    if(fs_isdir(path))
    {
        snprintf(file, sizeof file, "%s/", path);
        fs_enum(file, wipeFile, file);
        fs_remove(tic_fs_path(deps->fs, "game/.gitignore"));
        fs_remove(tic_fs_path(deps->fs, "game/.gitattributes"));
        assert(fs_rmdir(path));
    }

    snprintf(file, sizeof file, "%s/main.lua", path);

    static tic_code before;
    memcpy(&before, &tic->cart.code, sizeof before);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "-- script: lua\nx=1\n");

    assert(!rom_open_folder(deps, "game", error) && !cart->folder);
    assert(rom_make_folder(deps, "game/", error));
    assert(cart->folder && strcmp(cart->name, "game") == 0 && strcmp(cart->path, path) == 0 && heard.saved == 1);

    // a save that changes nothing keeps no copy; one that does keeps one
    rom_save_cart(deps, NULL, onSaveAnswer, &save);
    assert(save.result.code == FS_OK && heard.saved == 2 && strcmp(save.name, "game") == 0);
    assert(rom_backup_name(deps, name, sizeof name) && strcmp(name, "game") == 0);

    const s32 kept = backup_list(folder, name, copies);
    snprintf(tic->cart.code.data, sizeof tic->cart.code.data, "-- script: lua\nx=22\n");
    const u64 stamp = rom_stamp(deps);

    rom_save_cart(deps, NULL, onSaveAnswer, &save);
    assert(rom_stamp(deps) != stamp && backup_list(folder, name, copies) == MIN(kept + 1, BACKUP_COPIES));

    s32 size = 0;
    void* data = backup_read(folder, name, &copies[0], &size);
    assert(data && rom_replace_bytes(deps, copies[0].ext, data, size) && cart->folder);
    assert(strcmp(tic->cart.code.data, "-- script: lua\nx=1\n") == 0);
    free(data);

    // another program wrote: it comes in, and a merge to finish does not
    assert(fs_write(file, "-- script: lua\nx=333\n", 21));
    tic->cart.binary.size = 8;
    assert(rom_reload_cart(deps, error) && strcmp(tic->cart.code.data, "-- script: lua\nx=333\n") == 0);
    assert(tic->cart.binary.size == 8);
    tic->cart.binary.size = 0;

    assert(fs_write(file, "<<<<<<< HEAD\nx=1\n", 17));
    assert(!rom_reload_cart(deps, error) && strcmp(error, "finish the merge in main.lua") == 0);
    rom_save_cart(deps, NULL, onSaveAnswer, &save);
    assert(save.result.code == FS_IO);
    assert(fs_write(file, "-- script: lua\nx=4\n", 19));

    // one file again, and the folder stays as it is
    rom_save_cart(deps, "game", onSaveAnswer, &save);
    assert(save.result.code == FS_OK && !cart->folder && strcmp(cart->name, "game.tico") == 0);
    tic_fs_delfile(deps->fs, "game.tico");

    // the launch, a drop or RECENT, by the mount's name and by a path outside
    assert(rom_load_cart(deps, "game") && cart->folder && !cart->launched);
    assert(strcmp(tic->cart.code.data, "-- script: lua\nx=4\n") == 0);
    assert(rom_load_cart(deps, path) && cart->folder && cart->launched && strcmp(cart->name, "game") == 0);

    LoadAnswer answer = {0};
    rom_load_cart_async(deps, "game", 0, onLoadAnswer, &answer);
    assert(answer.done && answer.result.code == FS_OK && cart->folder && !cart->launched);

    memcpy(&tic->cart.code, &before, sizeof before);
    assert(rom_load_cart(deps, "smoke.tico") && !cart->folder);
    puts("folder ok");
}

static void testCart(tic_mem* tic, tic_fs* fs)
{
    Host host = {0};
    CartName cart = {0};
    static CartDir dir;

    tic_fs_delfile(fs, CONFIG_TIC_PATH);

    Config* config = calloc(1, sizeof(Config));
    assert(config);
    initConfig(config, tic, fs, onChanged, &host);
    assert(host.changed == 1);

    RomDeps deps = {
        .tic = tic,
        .fs = fs,
        .cart = &cart,
        .config = config,
        .dir = &dir,
        .host = &host,
        .loaded = onLoaded,
        .saved = onSaved,
    };

    // A cart with a byte the reload has to bring back.
    tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0xa);

    // The save serializes in the host and the filesystem writes it; the stored
    // name becomes the identity and the host hears when it has.
    SaveAnswer saved = {0};
    rom_save_cart(&deps, "smoke", onSaveAnswer, &saved);
    assert(saved.done);
    assert(saved.result.code == FS_OK);
    assert(strcmp(saved.name, "smoke.tico") == 0);
    assert(host.saved == 1);
    assert(strcmp(cart.name, "smoke.tico") == 0);
    assert(strcmp(cart.path, tic_fs_path(fs, "smoke.tico")) == 0);

    // A refused write answers its message and leaves the identity alone.
    {
        SaveAnswer refused = {0};
        rom_save_cart(&deps, "missing/smoke.tico", onSaveAnswer, &refused);
        assert(refused.done);
        assert(refused.result.code == FS_NOT_FOUND);
        assert(host.saved == 1);
        assert(strcmp(cart.name, "smoke.tico") == 0);
    }

    tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0);
    char error[CARTDIR_ERROR];
    assert(rom_reload_cart(&deps, error));
    assert(host.loaded == 1);
    assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

    // The autosave goes to its own folder through the same call.
    {
        SaveAnswer autosaved = {0};
        rom_autosave(&deps, onSaveAnswer, &autosaved);
        assert(autosaved.done);
        assert(autosaved.result.code == FS_OK);
        assert(strcmp(autosaved.name, "smoke.tico") == 0);
        assert(host.saved == 2);
        assert(tic_fs_exists(fs, "downloads/smoke.tico"));
        assert(strcmp(cart.path, tic_fs_path(fs, "downloads/smoke.tico")) == 0);
    }

    // A load by name reads the file into the machine and resets the identity.
    tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0);
    assert(rom_load_cart(&deps, "smoke.tico"));
    assert(host.loaded == 2);
    assert(strcmp(cart.name, "smoke.tico") == 0);
    assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

    // A mounted cart's bare save still goes to the mount.
    {
        s32 saved = host.saved;
        SaveAnswer bare = {0};
        rom_save_cart(&deps, NULL, onSaveAnswer, &bare);
        assert(bare.done);
        assert(bare.result.code == FS_OK);
        assert(strcmp(bare.name, "smoke.tico") == 0);
        assert(host.saved == saved + 1);
        assert(!cart.launched);
    }

    testConvert(deps);
    testCopies(deps);
    testFolder(deps);

    // The site: list, hash lookup and fetch are the filesystem's; its name is the cart's.
    {
        u8* buffer = malloc(TIC_CART_SAVE_SIZE);
        assert(buffer);

        s32 size = tic_cart_save(&tic->cart, buffer);
        assert(size > 0);

        tic_fs_changedir(fs, TIC_HOST);

        s32 loaded = host.loaded;
        LoadAnswer answer = {0};

        rom_load_cart_async(&deps, "site.tic", 0, onLoadAnswer, &answer);
        assert(!answer.done);
        assert(strcmp(NetUrl, "/json?fn=dir&path=") == 0);

        answerNetJson(SiteCartListing);
        assert(strcmp(NetUrl, "/cart/abc/site.tic") == 0);

        answerNetData(buffer, size);
        assert(answer.done);
        assert(answer.result.code == FS_OK);
        assert(host.loaded == loaded + 1);
        assert(strcmp(cart.name, "site.tic") == 0);
        assert(strcmp(cart.path, tic_fs_path(fs, "site.tic")) == 0);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

        // The fetched cart is kept in the app's cache.
        {
            s32 cached = 0;
            void* data = tic_fs_loadroot(fs, TIC_CACHE "abc.tic", &cached);
            assert(data);
            assert(cached == size);
            free(data);
        }

        // A name the cached listing lacks is listed for before the refusal;
        // the cart stays.
        {
            s32 before = host.loaded;
            LoadAnswer missing = {0};

            rom_load_cart_async(&deps, "missing.tic", 0, onLoadAnswer, &missing);
            assert(!missing.done);
            assert(NetCallback);
            assert(strcmp(NetUrl, "/json?fn=dir&path=") == 0);

            answerNetJson(SiteCartListing);
            assert(missing.done);
            assert(!NetCallback);
            assert(missing.result.code == FS_NOT_FOUND);
            assert(host.loaded == before);
            assert(strcmp(cart.name, "site.tic") == 0);
        }

        // A refused autosave answers its message and leaves the cart as it was.
        {
            SaveAnswer refused = {0};
            s32 saved = host.saved;

            rom_autosave(&deps, onSaveAnswer, &refused);
            assert(refused.done);
            assert(refused.result.code == FS_DENIED);
            assert(host.saved == saved);
            assert(strcmp(cart.name, "site.tic") == 0);
        }

        free(buffer);
        tic_fs_homedir(fs);
    }

    // The listing's token reaches the provider through the one loader: a token
    // load picks its row, not the first file with that name.
    {
        u8* buffer = malloc(TIC_CART_SAVE_SIZE);
        assert(buffer);

        tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0x9);
        s32 size = tic_cart_save(&tic->cart, buffer);
        assert(size > 0);

        tic_fs_changedir(fs, TIC_HOST);

        s32 loaded = host.loaded;
        LoadAnswer answer = {0};

        rom_load_cart_async(&deps, "dup.tic", 12, onLoadAnswer, &answer);
        assert(!answer.done);
        assert(NetCallback);
        assert(strcmp(NetUrl, "/json?fn=dir&path=") == 0);

        answerNetJson("{\"folders\":[],\"files\":["
                      "{\"name\":\"First\",\"hash\":\"h1\",\"filename\":\"dup.tic\",\"id\":11},"
                      "{\"name\":\"Second\",\"hash\":\"h2\",\"filename\":\"dup.tic\",\"id\":12}]}");
        assert(strcmp(NetUrl, "/cart/h2/dup.tic") == 0);

        answerNetData(buffer, size);
        assert(answer.done);
        assert(answer.result.code == FS_OK);
        assert(host.loaded == loaded + 1);
        assert(strcmp(cart.name, "dup.tic") == 0);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0x9);

        // The later checks keep the smoke cart's byte as the machine's cart.
        tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0xa);

        free(buffer);

        tic_fs_homedir(fs);
        tic_fs_delfile(fs, TIC_CACHE "h2.tic");
    }

    // A file that is not a cart is refused; the machine keeps its cart.
    {
        static const char Notes[] = "not a cartridge";
        assert(fs_write(tic_fs_path(fs, "notes.txt"), Notes, sizeof Notes));

        s32 loaded = host.loaded;
        assert(!rom_load_cart(&deps, "notes.txt"));
        assert(host.loaded == loaded);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

        LoadAnswer answer = {0};
        rom_load_cart_async(&deps, "notes.txt", 0, onLoadAnswer, &answer);
        assert(answer.done);
        assert(answer.result.code == FS_UNSUPPORTED);
        assert(host.loaded == loaded);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

        tic_fs_delfile(fs, "notes.txt");
    }

    // A .png that is not a cart is refused too, not loaded as an empty cart.
    {
        static const char Garbage[] = "not a png cart";
        assert(fs_write(tic_fs_path(fs, "bad.png"), Garbage, sizeof Garbage));

        s32 loaded = host.loaded;
        assert(!rom_load_cart(&deps, "bad.png"));
        assert(host.loaded == loaded);

        LoadAnswer answer = {0};
        rom_load_cart_async(&deps, "bad.png", 0, onLoadAnswer, &answer);
        assert(answer.done);
        assert(answer.result.code == FS_UNSUPPORTED);
        assert(host.loaded == loaded);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);

        tic_fs_delfile(fs, "bad.png");
    }

    // A drop under the site's cwd is still the process's own file.
    {
        u8* buffer = malloc(TIC_CART_SAVE_SIZE);
        assert(buffer);

        s32 size = tic_cart_save(&tic->cart, buffer);
        assert(size > 0);

        char dropDir[] = "/tmp/tic80-drop-XXXXXX";
        assert(mkdtemp(dropDir));

        char drop[TICNAME_MAX];
        snprintf(drop, sizeof drop, "%s/drop.tic", dropDir);
        assert(fs_write(drop, buffer, size));
        free(buffer);

        tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0x5);
        tic_fs_changedir(fs, TIC_HOST);

        s32 loaded = host.loaded;
        assert(rom_load_cart(&deps, drop));

        // The site provider held a listing for the dropped path's folder.
        assert(NetCallback);
        answerNetJson("{\"folders\":[],\"files\":[]}");

        assert(host.loaded == loaded + 1);
        assert(strcmp(cart.name, "drop.tic") == 0);
        assert(strcmp(cart.path, drop) == 0);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0xa);
        assert(cart.launched);

        // A bare save goes back to the dropped file, not the mount.
        tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0x6);

        SaveAnswer back = {0};
        s32 saved = host.saved;
        rom_save_cart(&deps, NULL, onSaveAnswer, &back);
        assert(back.done);
        assert(back.result.code == FS_OK);
        assert(host.saved == saved + 1);
        assert(strcmp(cart.path, drop) == 0);

        {
            s32 writtenSize = 0;
            void* written = fs_read(drop, &writtenSize);
            assert(written);

            u8* expected = malloc(TIC_CART_SAVE_SIZE);
            assert(expected);
            const s32 expectedSize = tic_cart_save(&tic->cart, expected);

            assert(writtenSize == expectedSize);
            assert(memcmp(written, expected, writtenSize) == 0);

            free(expected);
            free(written);
        }

        tic_fs_homedir(fs);
        assert(remove(drop) == 0);
        assert(rmdir(dropDir) == 0);
    }

    // The shelf through the real chain: the provider's answer is the listed
    // name, so the one loader accepts it and the cart takes that identity.
    {
        tic_fs_set_remote(fs, &(tic_fs_remote){
                                  .signed_in = remoteSignedIn,
                                  .token = remoteToken,
                              });
        tic_fs_changedir(fs, TIC_HOST);
        tic_fs_changedir(fs, TIC_SHELF_DIR);

        char shelfCart[TIC_CART_SAVE_SIZE];
        tic_tool_poke4(tic->cart.bank0.tiles.data[3].data, 0, 0x7);
        s32 shelfSize = tic_cart_save(&tic->cart, shelfCart);
        assert(shelfSize > 0);

        s32 loaded = host.loaded;
        LoadAnswer answer = {0};

        rom_load_cart_async(&deps, "my-game.tic", 0, onLoadAnswer, &answer);
        assert(!answer.done);
        assert(RequestCallback);
        assert(strcmp(RequestUrl, "/api/v1/client/shelf/my-game/cart.tic") == 0);

        answerRequestData(shelfCart, shelfSize);

        assert(answer.done);
        assert(answer.result.code == FS_OK);
        assert(host.loaded == loaded + 1);
        assert(strcmp(cart.name, "my-game.tico") == 0);
        assert(tic_tool_peek4(tic->cart.bank0.tiles.data[3].data, 0) == 0x7);

        tic_fs_homedir(fs);
        tic_fs_set_remote(fs, NULL);
    }

    // The config's own cart is a save like any other, through the same callbacks.
    {
        SaveAnswer configSaved = {0};
        rom_save_cart(&deps, CONFIG_TIC_PATH, onSaveAnswer, &configSaved);
        assert(configSaved.done);
        assert(configSaved.result.code == FS_OK);
    }
    assert(host.saved == 5);
    assert(host.changed == 2);

    freeConfig(config);

    puts("cart ok");
}

int main(void)
{
    // A root of this run's own: two runs never share one.
    char root[] = "/tmp/tic80-services-XXXXXX";
    assert(mkdtemp(root));

    tic_fs* fs = tic_fs_create(root, NULL);
    assert(fs);

    tic_fs_makedir(fs, TIC_LOCAL);
    tic_fs_makedir(fs, TIC_LOCAL_VERSION);
    tic_fs_makedir(fs, TIC_CACHE);
    tic_fs_makedir(fs, "downloads");

    tic_mem* tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    assert(tic);

    testFilesystem(fs);
    testSaveWorking(fs);
    testConfig(tic, fs);
    testOptionsOfLastVersion(tic, fs);
    testRecent(fs);
    testCart(tic, fs);

    tic_core_close(tic);

    tic_fs_delfile(fs, "fs-smoke.tico");
    tic_fs_delfile(fs, "smoke.tico");
    tic_fs_delfile(fs, "downloads/smoke.tico");
    tic_fs_delfile(fs, CONFIG_TIC_PATH);
    tic_fs_delfile(fs, TIC_LOCAL_VERSION "options.json");
    tic_fs_delfile(fs, TIC_CACHE "abc.tic");
    tic_fs_deldir(fs, "downloads");
    tic_fs_deldir(fs, TIC_CACHE);
    tic_fs_deldir(fs, TIC_LOCAL_VERSION);
    tic_fs_deldir(fs, TIC_LOCAL);
    tic_fs_deldir(fs, "");

    puts("services ok");
    return 0;
}
