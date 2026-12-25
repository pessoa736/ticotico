/* The cart's git repository (src/studio/git.c): two places work on one cart
 * through a third repository, as a PC and a phone would through GitHub, on
 * local paths, without network. Changes to different rows of the same part
 * merge; changes to the same row stop the pull and name the file. A server of
 * its own, on this machine, refuses all who come without a login.
 * Configure with -DBUILD_GIT=ON -DBUILD_WITH_LUA=ON -DBUILD_TESTS=ON;
 * ctest -R git-test runs it. It leaves its repositories in git-test-<time>
 * under the folder it runs in.
 */
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "studio/git.h"
#include "studio/threads.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <git2.h>

extern const tic_script EXPORT_SCRIPT(Lua);

static const tic_script* Lua = &EXPORT_SCRIPT(Lua);

static char Root[64];

static const char* place(const char* name)
{
    static char paths[4][128];
    static s32 next;

    char* path = paths[next++ % 4];
    snprintf(path, sizeof paths[0], "%s/%s", Root, name);
    return path;
}

static void check(bool done, const tic_git_result* result)
{
    if(!done)
        fprintf(stderr, "git: %s\n", result->error);

    assert(done);
}

static void fill(tic_cartridge* cart)
{
    memset(cart, 0, sizeof *cart);
    snprintf(cart->code.data, sizeof cart->code.data, "%s",
             "-- script: lua\n"
             "function TIC() cls(0) end\n"
             "-- @@@ file: enemy.lua\n"
             "return {hp = 3}\n");

    memset(cart->banks[0].tiles.data[0].data, 0x11, sizeof(tic_tile));
}

static void tile(tic_cartridge* cart, s32 index, u8 value)
{
    memset(cart->banks[0].tiles.data[index].data, value, sizeof(tic_tile));
}

static u8 tileOf(const tic_cartridge* cart, s32 index)
{
    return cart->banks[0].tiles.data[index].data[0];
}

// A README on main, as a site adds it: a file that is not the cart's.
static void addReadme(const char* path)
{
    git_repository* repo = NULL;
    git_oid blob, tree, oid;
    git_reference* head = NULL;
    git_commit* parent = NULL;
    git_tree* old = NULL;
    git_tree* new = NULL;
    git_treebuilder* builder = NULL;
    git_signature* who = NULL;

    assert(git_repository_open_bare(&repo, path) == 0);
    assert(git_reference_lookup(&head, repo, "refs/heads/main") == 0);
    assert(git_commit_lookup(&parent, repo, git_reference_target(head)) == 0);
    assert(git_commit_tree(&old, parent) == 0);
    assert(git_blob_create_from_buffer(&blob, repo, "# game\n", 7) == 0);
    assert(git_treebuilder_new(&builder, repo, old) == 0);
    assert(git_treebuilder_insert(NULL, builder, "README.md", &blob, GIT_FILEMODE_BLOB) == 0);
    assert(git_treebuilder_write(&tree, builder) == 0);
    assert(git_tree_lookup(&new, repo, &tree) == 0);
    assert(git_signature_now(&who, "Site", "site@example.com") == 0);

    const git_commit* parents[] = {parent};
    assert(git_commit_create(&oid, repo, "refs/heads/main", who, who, NULL, "readme", new, 1, parents) == 0);

    git_signature_free(who);
    git_treebuilder_free(builder);
    git_tree_free(new);
    git_tree_free(old);
    git_commit_free(parent);
    git_reference_free(head);
    git_repository_free(repo);
}

static bool hasReadme(const char* path)
{
    git_repository* repo = NULL;
    git_object* object = NULL;

    assert(git_repository_open_bare(&repo, path) == 0);
    const bool has = git_revparse_single(&object, repo, "main:README.md") == 0;
    git_object_free(object);
    git_repository_free(repo);
    return has;
}

static const tic_git_change* changeOf(const tic_git_change* changes, s32 count, const char* path)
{
    for(s32 i = 0; i < count; i++)
        if(strcmp(changes[i].path, path) == 0)
            return &changes[i];

    return NULL;
}

static void testStatus(void)
{
    static tic_cartridge cart, back;
    tic_git_result result;
    tic_git_change changes[16];

    tic_git* git = tic_git_open(place("status.git"), &result);
    check(git != NULL, &result);

    // all new before the first commit
    fill(&cart);
    s32 count = tic_git_status(git, &cart, Lua, changes, 16);
    assert(count == 3);
    assert(changeOf(changes, count, "main.lua")->state == 'A' && changeOf(changes, count, "main.lua")->added == 2);
    assert(changeOf(changes, count, "enemy.lua")->state == 'A');
    assert(changeOf(changes, count, "assets/tiles.txt")->rows == 1);

    check(tic_git_commit(git, &cart, Lua, "one\n\nmore", "Davi", "davi@example.com", &result), &result);
    assert(tic_git_status(git, &cart, Lua, changes, 16) == 0);

    // a line more and one less, two tiles, two cells of a map row, a file gone
    snprintf(cart.code.data, sizeof cart.code.data, "%s",
             "-- script: lua\n"
             "function TIC() cls(1) end\n"
             "x = 1\n");
    tile(&cart, 5, 0x77);
    tile(&cart, 9, 0x77);
    cart.banks[0].map.data[TIC_MAP_WIDTH * 5 + 3] = 7;
    cart.banks[0].map.data[TIC_MAP_WIDTH * 5 + 200] = 8;

    count = tic_git_status(git, &cart, Lua, changes, 16);
    assert(count == 4);

    const tic_git_change* it = changeOf(changes, count, "main.lua");
    assert(it->state == 'M' && it->added == 2 && it->removed == 1);

    it = changeOf(changes, count, "assets/tiles.txt");
    assert(it->state == 'M' && it->rows == 2 && it->row[0] == 5 && it->row[1] == 9);

    it = changeOf(changes, count, "assets/map.txt");
    assert(it->state == 'A' && it->rows == 1 && it->row[0] == 5 && it->cells == 2);

    it = changeOf(changes, count, "enemy.lua");
    assert(it->state == 'D' && it->removed == 1);

    check(tic_git_commit(git, &cart, Lua, "two", "Davi", "davi@example.com", &result), &result);
    puts("git status ok");

    // the history, and a version from it
    tic_git_entry log[8], found;
    assert(tic_git_log(git, log, 8) == 2);
    assert(strcmp(log[0].summary, "two") == 0 && strcmp(log[1].summary, "one") == 0);
    assert(strcmp(log[0].author, "Davi") == 0 && log[0].time > 0);

    check(tic_git_load_at(git, log[1].id, &back, Lua, &result), &result);
    assert(strstr(back.code.data, "enemy.lua") && tileOf(&back, 5) == 0);
    assert(tic_git_find(git, &back, Lua, &found) && strcmp(found.id, log[1].id) == 0);

    tile(&back, 5, 0x12);
    assert(!tic_git_find(git, &back, Lua, &found));

    s32 ahead, behind;
    tic_git_distance(git, &ahead, &behind);
    assert(ahead == 2 && behind == 0);

    // a file the tree could not give back is refused by name
    strcat(back.code.data, "-- @@@ file: notes\nhi\n");
    assert(!tic_git_commit(git, &back, Lua, "three", "Davi", "davi@example.com", &result));
    assert(strstr(result.error, "notes"));

    tic_git_close(git);
    puts("git history ok");
}

// A third place, with the choice made: tiles, the map and the code clash.
static void testClashes(void)
{
    static tic_cartridge cart, mine, theirs, back;
    tic_git_result result;
    char server[128];
    snprintf(server, sizeof server, "%s", place("clash.git"));

    tic_git* origin = tic_git_open(server, &result);
    check(origin != NULL, &result);
    tic_git_close(origin);

    tic_git* a = tic_git_open(place("clash-a.git"), &result);
    check(tic_git_remote(a, server, true, &result), &result);
    fill(&cart);
    snprintf(cart.code.data, sizeof cart.code.data, "%s",
             "-- script: lua\n"
             "a = 1\n"
             "b = 1\n"
             "c = 1\n"
             "d = 1\n"
             "e = 1\n"
             "f = 1\n"
             "-- @@@ file: enemy.lua\n"
             "return {hp = 3}\n");
    cart.banks[0].map.data[0] = 1;
    check(tic_git_commit(a, &cart, Lua, "start", "Davi", "davi@example.com", &result), &result);
    check(tic_git_push(a, NULL, &result), &result);

    // the site adds a README, which stays out of the cart and in the repo
    addReadme(server);
    check(tic_git_pull(a, NULL, "Davi", "davi@example.com", &result), &result);
    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(memcmp(&back, &cart, sizeof cart) == 0);
    assert(tic_git_status(a, &cart, Lua, &(tic_git_change){0}, 1) == 0);

    tic_git* b = tic_git_open(place("clash-b.git"), &result);
    check(tic_git_remote(b, server, true, &result), &result);
    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);

    theirs = cart;
    tile(&theirs, 1, 0x44);
    tile(&theirs, 2, 0x44);
    theirs.banks[0].map.data[3] = 3;
    memcpy(strstr(theirs.code.data, "b = 1"), "b = 3", 5);
    memcpy(strstr(theirs.code.data, "hp = 3"), "hp = 4", 6);
    check(tic_git_commit(b, &theirs, Lua, "theirs", "Phone", "phone@example.com", &result), &result);
    check(tic_git_push(b, NULL, &result), &result);

    mine = cart;
    tile(&mine, 1, 0x55);
    tile(&mine, 4, 0x55);
    mine.banks[0].map.data[7] = 7;
    memcpy(strstr(mine.code.data, "b = 1"), "b = 2", 5);
    memcpy(strstr(mine.code.data, "f = 1"), "f = 2", 5);
    *strstr(mine.code.data, "-- @@@") = '\0';
    check(tic_git_commit(a, &mine, Lua, "mine", "Davi", "davi@example.com", &result), &result);

    assert(!tic_git_push(a, NULL, &result) && result.behind && !result.auth);
    assert(!tic_git_pull(a, NULL, "Davi", "davi@example.com", &result));

    s32 ahead, behind;
    tic_git_distance(a, &ahead, &behind);
    assert(ahead == 1 && behind == 1);

    // the map settled itself: each side changed another cell
    s32 count = 0;
    tic_git_clash* clashes = tic_git_clashes(a, &count);
    assert(count == 3 && result.conflicts == 3);

    for(s32 i = 0; i < count; i++)
    {
        tic_git_clash* clash = &clashes[i];

        if(strcmp(clash->path, "assets/tiles.txt") == 0)
        {
            assert(clash->row == 1 && clash->mineSize == 64 && clash->mine[0] == '5' && clash->theirs[0] == '4');
            clash->side = TIC_GIT_THEIRS;
        }
        else if(strcmp(clash->path, "main.lua") == 0)
        {
            assert(clash->row < 0 && clash->line == 3 && clash->lines == 1);
            assert(strcmp(clash->mine, "b = 2\n") == 0 && strcmp(clash->theirs, "b = 3\n") == 0);
            clash->side = TIC_GIT_MINE;
        }
        else
        {
            assert(strcmp(clash->path, "enemy.lua") == 0 && !clash->mine && strstr(clash->theirs, "hp = 4"));
        }
    }

    // one left to choose
    assert(!tic_git_finish(a, "Davi", "davi@example.com", &result) && strstr(result.error, "enemy.lua"));

    for(s32 i = 0; i < count; i++)
        if(strcmp(clashes[i].path, "enemy.lua") == 0)
            clashes[i].side = TIC_GIT_MINE;

    check(tic_git_finish(a, "Davi", "davi@example.com", &result), &result);
    assert(!tic_git_clashes(a, &count) && count == 0);

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 1) == 0x44 && tileOf(&back, 2) == 0x44 && tileOf(&back, 4) == 0x55);
    assert(back.banks[0].map.data[0] == 1 && back.banks[0].map.data[3] == 3 && back.banks[0].map.data[7] == 7);
    assert(strstr(back.code.data, "b = 2") && strstr(back.code.data, "f = 2") && !strstr(back.code.data, "enemy"));

    // the cart's tree and the merge's are the same: nothing reads as changed
    assert(tic_git_status(a, &back, Lua, &(tic_git_change){0}, 1) == 0);

    check(tic_git_push(a, NULL, &result), &result);
    assert(hasReadme(server));

    // taking the other's removal
    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);
    tic_git_distance(b, &ahead, &behind);
    assert(ahead == 0 && behind == 0);

    tic_git_close(a);
    tic_git_close(b);
    puts("git clashes ok");
}

// A repository that started on a site with a README, and a cart that started
// here: they join though they never met.
static void testStrangers(void)
{
    static tic_cartridge cart, back;
    tic_git_result result;
    char server[128];
    snprintf(server, sizeof server, "%s", place("site.git"));

    tic_git* site = tic_git_open(server, &result);
    memset(&cart, 0, sizeof cart);
    check(tic_git_commit(site, &cart, Lua, "first", "Site", "site@example.com", &result), &result);
    tic_git_close(site);
    addReadme(server);

    tic_git* a = tic_git_open(place("here.git"), &result);
    check(tic_git_remote(a, server, true, &result), &result);
    fill(&cart);
    check(tic_git_commit(a, &cart, Lua, "here", "Davi", "davi@example.com", &result), &result);

    s32 count = 0;
    const bool joined = tic_git_pull(a, NULL, "Davi", "davi@example.com", &result);
    tic_git_clash* clashes = tic_git_clashes(a, &count);
    assert(joined || (count == 1 && strcmp(clashes[0].path, "main.lua") == 0));

    if(count)
    {
        clashes[0].side = TIC_GIT_MINE;
        check(tic_git_finish(a, "Davi", "davi@example.com", &result), &result);
    }

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(memcmp(&back, &cart, sizeof cart) == 0);
    check(tic_git_push(a, NULL, &result), &result);
    assert(hasReadme(server));

    tic_git_close(a);
    puts("git strangers ok");
}

// --- A server that wants a login ------------------------------------------------

#if defined(_WIN32)
typedef SOCKET Socket;
#else
typedef int Socket;
#define closesocket close
#endif

// A private repository's door: whoever comes hears 401, which asks for a
// login. It keeps how many came, and whether one brought a login.
typedef struct
{
    Socket listener;
    struct sockaddr_in address;
    Thread thread;
    s32 came;
    bool login;
} Door;

static Socket newSocket(void)
{
    const Socket made = socket(AF_INET, SOCK_STREAM, 0);
    assert(made != (Socket)-1);
    return made;
}

static THREAD_RESULT keepDoor(void* data)
{
    static const char Answer[] = "HTTP/1.1 401 Unauthorized\r\n"
                                 "WWW-Authenticate: Basic realm=\"door\"\r\n"
                                 "Content-Length: 0\r\n"
                                 "Connection: close\r\n\r\n";

    Door* door = data;

    for(bool open = true; open;)
    {
        const Socket guest = accept(door->listener, NULL, NULL);
        assert(guest != (Socket)-1);

        char text[4096] = "";

        for(size_t size = 0; size < sizeof text - 1 && !strstr(text, "\r\n\r\n");)
        {
            const s32 got = (s32)recv(guest, text + size, (int)(sizeof text - 1 - size), 0);

            if(got <= 0)
                break;

            size += (size_t)got;
            text[size] = '\0';
        }

        // who closes the door comes by it too
        open = strncmp(text, "CLOSE", 5) != 0;

        if(open)
        {
            door->came++;
            door->login = door->login || strstr(text, "uthorization:");
            send(guest, Answer, (int)strlen(Answer), 0);
        }

        closesocket(guest);
    }

    return THREAD_RETURN;
}

static void openDoor(Door* door)
{
#if defined(_WIN32)
    WSADATA data;
    assert(WSAStartup(MAKEWORD(2, 2), &data) == 0);
#endif

    memset(door, 0, sizeof *door);
    door->listener = newSocket();
    door->address.sin_family = AF_INET;
    door->address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    // the port is one the system has free
    socklen_t size = sizeof door->address;
    struct sockaddr* address = (struct sockaddr*)&door->address;
    assert(bind(door->listener, address, size) == 0);
    assert(listen(door->listener, 8) == 0);
    assert(getsockname(door->listener, address, &size) == 0);
    assert(threadStart(&door->thread, keepDoor, door));
}

static void closeDoor(Door* door)
{
    const Socket guest = newSocket();

    assert(connect(guest, (struct sockaddr*)&door->address, sizeof door->address) == 0);
    send(guest, "CLOSE\r\n\r\n", 9, 0);
    threadJoin(door->thread);
    closesocket(guest);
    closesocket(door->listener);

#if defined(_WIN32)
    WSACleanup();
#endif
}

// A server that asks for a login is told from one that fails, on every
// system's way to the network: the screen asks for the token then. What goes
// over http:// never has the token in it.
static void testLogin(void)
{
    static tic_cartridge cart;
    tic_git_result result;
    char url[64];
    Door door;

    openDoor(&door);
    snprintf(url, sizeof url, "http://127.0.0.1:%i/game.git", ntohs(door.address.sin_port));

    tic_git* git = tic_git_open(place("login.git"), &result);
    check(git != NULL, &result);
    check(tic_git_remote(git, url, true, &result), &result);

    fill(&cart);
    check(tic_git_commit(git, &cart, Lua, "start", "Davi", "davi@example.com", &result), &result);

    static const char* const Tokens[] = {NULL, "secret"};

    for(s32 i = 0; i < COUNT_OF(Tokens); i++)
    {
        assert(!tic_git_push(git, Tokens[i], &result));
        assert(result.auth && !result.denied);
        assert(!tic_git_fetch(git, Tokens[i], &result));
        assert(result.auth && !result.denied);
    }

    assert(!tic_git_clone(url, place("login-clone.git"), NULL, true, &result));
    assert(result.auth && !result.denied);

    tic_git_close(git);
    closeDoor(&door);
    assert(door.came >= 5 && !door.login);
    puts("git login ok");
}

int main(void)
{
    snprintf(Root, sizeof Root, "git-test-%ld", (long)time(NULL));

    static tic_cartridge cart, other, back;
    tic_git_result result;

    // the server, and A, the first place, which starts the project
    tic_git* server = tic_git_open(place("server.git"), &result);
    check(server != NULL, &result);
    tic_git_close(server);

    tic_git* a = tic_git_open(place("a.git"), &result);
    check(a != NULL, &result);

    // https:// only, unless a test asks for a path
    assert(!tic_git_remote(a, "http://example.com/x.git", false, &result) && strstr(result.error, "https"));
    assert(!tic_git_remote(a, place("server.git"), false, &result));
    check(tic_git_remote(a, place("server.git"), true, &result), &result);

    // a commit needs an author
    fill(&cart);
    assert(!tic_git_commit(a, &cart, Lua, "start", "", "", &result));

    check(tic_git_commit(a, &cart, Lua, "start", "Davi", "davi@example.com", &result), &result);
    check(tic_git_commit(a, &cart, Lua, "again", "Davi", "davi@example.com", &result), &result);
    assert(result.unchanged);
    check(tic_git_push(a, NULL, &result), &result);

    // B, the second place, clones it and gets the same cart
    tic_git* b = tic_git_clone(place("server.git"), place("b.git"), NULL, true, &result);
    check(b != NULL, &result);
    check(tic_git_load(b, &back, Lua, &result), &result);
    assert(strcmp(back.code.data, cart.code.data) == 0);
    assert(memcmp(&back.banks, &cart.banks, sizeof cart.banks) == 0);
    puts("git clone ok");

    // B changes tile 1 and pushes; A changes tile 3, the row two lines away,
    // and pulls: a merge with both
    other = back;
    tile(&other, 1, 0x22);
    check(tic_git_commit(b, &other, Lua, "tile 1", "Phone", "phone@example.com", &result), &result);
    check(tic_git_push(b, NULL, &result), &result);

    tile(&cart, 2, 0x33);
    check(tic_git_commit(a, &cart, Lua, "tile 2", "Davi", "davi@example.com", &result), &result);
    check(tic_git_pull(a, NULL, "Davi", "davi@example.com", &result), &result);
    assert(!result.unchanged && result.conflicts == 0);

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 0) == 0x11 && tileOf(&back, 1) == 0x22 && tileOf(&back, 2) == 0x33);
    check(tic_git_push(a, NULL, &result), &result);
    puts("git merge ok");

    // B pulls: a fast-forward to the merge
    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);
    check(tic_git_load(b, &other, Lua, &result), &result);
    assert(memcmp(&other.banks, &back.banks, sizeof back.banks) == 0);

    check(tic_git_pull(b, NULL, "Phone", "phone@example.com", &result), &result);
    assert(result.unchanged);
    puts("git fast-forward ok");

    // both change tile 1: the pull stops, names the file, and leaves main
    tile(&other, 1, 0x44);
    check(tic_git_commit(b, &other, Lua, "tile 1 again", "Phone", "phone@example.com", &result), &result);
    check(tic_git_push(b, NULL, &result), &result);

    cart = back;
    tile(&cart, 1, 0x55);
    check(tic_git_commit(a, &cart, Lua, "tile 1 here", "Davi", "davi@example.com", &result), &result);
    assert(!tic_git_pull(a, NULL, "Davi", "davi@example.com", &result));
    assert(result.conflicts == 1 && strcmp(result.conflict[0], "assets/tiles.txt") == 0);

    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 1) == 0x55);
    puts("git conflict ok");

    tic_git_close(b);
    tic_git_close(a);

    testStatus();
    testClashes();
    testStrangers();
    testLogin();

    puts("git tests passed");
    return 0;
}
