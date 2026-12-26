/* The copies of a cart from before each save, and what was in no file when the
 * studio closed: over a folder the test makes, with no studio.
 *
 * Target backup-test in cmake/tests.cmake; `ctest -R backup` runs it.
 */
#include "studio/backup.h"
#include "studio/fs.h"
#include "studio/net.h"
#include "studio/system.h"
#include "studio/unsaved.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOLDER "backup-test-files/"

// The files of fs.c ask for the network and the file manager, and a linker
// that keeps every function wants the three of them.

void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    (void)url;
    (void)callback;
    (void)calldata;

    assert(!"no copy comes from the network");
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

    assert(!"no copy goes to the network");
}

void tic_sys_open_path(const char* path)
{
    (void)path;

    assert(!"nothing here opens a folder");
}

static bool wipeFile(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    char path[TICNAME_MAX * 2];
    snprintf(path, sizeof path, "%s%s%s", (const char*)data, name, dir ? "/" : "");

    if(dir)
        fs_enum(path, wipeFile, path);
    else
        assert(fs_remove(path));

    return true;
}

// The files an earlier run left.
static void wipe(void)
{
    char all[] = FOLDER, backup[] = FOLDER ".local/backup/", unsaved[] = FOLDER ".local/unsaved/";

    fs_enum(all, wipeFile, all);
    fs_enum(backup, wipeFile, backup);
    fs_enum(unsaved, wipeFile, unsaved);
}

// A save as the studio does it: the copy, then the file.
static void save(const char* cart, const char* text)
{
    char file[TICNAME_MAX];
    snprintf(file, sizeof file, FOLDER "%s", cart);

    assert(backup_keep(FOLDER, cart, file, text, (s32)strlen(text)));
    fs_mkdirs(file, strlen(FOLDER));
    assert(fs_replace(file, text, (s32)strlen(text)));
}

static void assertBytes(void* data, s32 size, const char* text)
{
    assert(data && size == (s32)strlen(text) && memcmp(data, text, (size_t)size) == 0);
    free(data);
}

static void assertCopy(const char* cart, const BackupCopy* copy, const char* text)
{
    s32 size = 0;
    void* data = backup_read(FOLDER, cart, copy, &size);
    assertBytes(data, size, text);
}

static void testCopies(void)
{
    BackupCopy copies[BACKUP_COPIES];

    save("games/a.tico", "one");
    assert(backup_list(FOLDER, "games/a.tico", copies) == 0);

    save("games/a.tico", "two");
    save("games/a.tico", "three");

    assert(backup_list(FOLDER, "games/a.tico", copies) == 2);
    assertCopy("games/a.tico", &copies[0], "two");
    assertCopy("games/a.tico", &copies[1], "one");
    assert(copies[0].date > 0 && strcmp(copies[0].ext, ".tico") == 0);

    // the same again is no new copy, or CTRL+S twice would push an old one out
    save("games/a.tico", "three");
    assert(backup_list(FOLDER, "games/a.tico", copies) == 2);

    // each cart has its own, and says what its bytes are
    save("a.png", "picture");
    save("a.png", "another");
    assert(backup_list(FOLDER, "a.png", copies) == 1);
    assert(strcmp(copies[0].ext, ".png") == 0);
    assertCopy("a.png", &copies[0], "picture");

    // back to the one before, and to the one before that
    s32 size = 0;
    assert(backup_restore(FOLDER, "games/a.tico"));
    void* data = fs_read(FOLDER "games/a.tico", &size);
    assertBytes(data, size, "two");
    assert(backup_restore(FOLDER, "games/a.tico"));
    data = fs_read(FOLDER "games/a.tico", &size);
    assertBytes(data, size, "one");
    assert(!backup_restore(FOLDER, "games/a.tico"));

    printf("copies ok\n");
}

static void testOldest(void)
{
    BackupCopy copies[BACKUP_COPIES];
    char text[16];

    for(s32 i = 0; i < BACKUP_COPIES + 15; i++)
    {
        snprintf(text, sizeof text, "save %d", i);
        save("long.tico", text);
    }

    assert(backup_list(FOLDER, "long.tico", copies) == BACKUP_COPIES);

    snprintf(text, sizeof text, "save %d", BACKUP_COPIES + 13);
    assertCopy("long.tico", &copies[0], text);
    assertCopy("long.tico", &copies[BACKUP_COPIES - 1], "save 14");

    // the older ones are no longer there
    BackupCopy old = copies[BACKUP_COPIES - 1];
    s32 size = 0;
    old.number--;
    assert(!backup_read(FOLDER, "long.tico", &old, &size));

    printf("oldest ok\n");
}

static void testNames(void)
{
    char name[TICNAME_MAX], other[TICNAME_MAX];

    assert(backup_name("/home/me/", "/home/me/games/a.tico", name, sizeof name));
    assert(strcmp(name, "games/a.tico") == 0);

    assert(backup_name("C:\\me\\", "C:\\me\\games\\a.tico", name, sizeof name));
    assert(strcmp(name, "games/a.tico") == 0);

    // two carts of one name in two folders
    assert(backup_name("/home/me/", "/tmp/one/a.tico", name, sizeof name));
    assert(backup_name("/home/me/", "/tmp/two/a.tico", other, sizeof other));
    assert(strncmp(name, "outside/", 8) == 0 && strcmp(name + strlen(name) - 7, "-a.tico") == 0);
    assert(strcmp(name, other) != 0);

    assert(!backup_name("/home/me/", "/home/me/games/a.tico", name, 5));

    printf("names ok\n");
}

static void testUnsaved(void)
{
    static tic_cartridge cart, back;
    const u8 one[16] = {1}, two[16] = {2};
    Unsaved mine, next;
    UnsavedCart left;

    strcpy(cart.code.data, "-- the first");

    unsaved_init(&mine, FOLDER);
    assert(!unsaved_find(&mine, &left));
    assert(unsaved_keep(&mine, "games/a.tico", false, one, &cart));

    // it is this studio's, and this studio is open: another one leaves it
    unsaved_init(&next, FOLDER);
    assert(strcmp(mine.file, next.file) != 0);
    assert(!unsaved_find(&mine, &left));
#if !defined(__EMSCRIPTEN__)
    assert(!unsaved_find(&next, &left));
#endif

    // the same cart is not written again, and another one is
    assert(fs_remove(mine.file));
    assert(unsaved_keep(&mine, "games/a.tico", false, one, &cart));
    assert(!fs_exists(mine.file));
    strcpy(cart.code.data, "-- the second");
    assert(unsaved_keep(&mine, "games/a.tico", false, two, &cart));
    assert(fs_exists(mine.file));

    // it closes with no time for anything: the system lets go of its mark
    char lock[TICNAME_MAX * 2];
    snprintf(lock, sizeof lock, "%s.lock", mine.file);
    fs_unlock(mine.lock, lock);

    assert(unsaved_find(&next, &left));
    assert(strcmp(left.cart, "games/a.tico") == 0 && !left.launched);
    tic_cart_load(&back, left.data, left.size);
    assert(strcmp(back.code.data, "-- the second") == 0);
    free(left.data);

    unsaved_remove(&left);
    assert(!unsaved_find(&next, &left));

    // a cart with no file, and then one that was saved
    assert(unsaved_keep(&next, "", true, one, &cart));
    snprintf(lock, sizeof lock, "%s.lock", next.file);
    assert(fs_exists(next.file));
    unsaved_drop(&next);
    assert(!fs_exists(next.file) && !fs_exists(lock));

    // half a file is not a cart, and does not come up at every start
    char file[TICNAME_MAX * 2];
    snprintf(file, sizeof file, FOLDER ".local/unsaved/00000abc");
    assert(fs_write(file, "ticotico uns", 12));
    assert(!unsaved_find(&next, &left));
    assert(!fs_exists(file));

    printf("unsaved ok\n");
}

int main(void)
{
    fs_mkdir(FOLDER);
    wipe();

    testCopies();
    testOldest();
    testNames();
    testUnsaved();

    wipe();
    printf("backup-test: OK\n");
    return 0;
}
