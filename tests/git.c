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

#include "git_site.h"
#include "studio/git.h"
#include "studio/threads.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

// One more device, with the repository as a cart that was linked to it has it.
static tic_git* device(const char* name, const char* server)
{
    tic_git_result result;
    tic_git* git = tic_git_open(place(name), &result);

    check(git != NULL, &result);
    check(tic_git_remote(git, server, true, &result), &result);
    return git;
}

static void commit(tic_git* git, const tic_cartridge* cart, const char* message)
{
    tic_git_result result;
    check(tic_git_commit(git, cart, Lua, message, "Davi", "davi@example.com", &result), &result);
    assert(!result.unchanged);
}

static void pull(tic_git* git)
{
    tic_git_result result;
    check(tic_git_pull(git, NULL, "Davi", "davi@example.com", &result), &result);
}

static void push(tic_git* git)
{
    tic_git_result result;
    check(tic_git_push(git, NULL, &result), &result);
}

static void onto(tic_git* git, const char* branch)
{
    tic_git_result result;
    check(tic_git_switch(git, branch, &result), &result);
    assert(strcmp(tic_git_current(git), branch) == 0);
}

// Whether the last commit has this cart, to the byte.
static bool holds(tic_git* git, const tic_cartridge* cart)
{
    static tic_cartridge back;
    tic_git_result result;
    return tic_git_load(git, &back, Lua, &result) && memcmp(&back, cart, sizeof back) == 0;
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
    siteAdd(server, "main", "README.md");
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
    assert(siteHas(server, "main", "README.md"));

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
    siteAdd(server, "main", "README.md");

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
    assert(siteHas(server, "main", "README.md"));

    tic_git_close(a);
    puts("git strangers ok");
}

static const tic_git_branch* branchOf(const tic_git_branch* branches, s32 count, const char* name)
{
    for(s32 i = 0; i < count; i++)
        if(strcmp(branches[i].name, name) == 0)
            return &branches[i];

    return NULL;
}

// A site makes a repository with a README, on the branch its owner's account
// is set to: a cart that started here joins that branch, and makes no other.
static void testDefault(void)
{
    static tic_cartridge cart, back;
    tic_git_result result;
    tic_git_entry log[8], found;
    char server[128];
    s32 ahead, behind;

    snprintf(server, sizeof server, "%s", place("default.git"));
    siteMake(server, "master");
    siteAdd(server, "master", "README.md");
    siteAdd(server, "master", "LICENSE");

    tic_git* a = device("default-a.git", server);
    assert(strcmp(tic_git_current(a), "main") == 0);
    fill(&cart);
    commit(a, &cart, "start");

    // the server says its branch to who comes to push too
    assert(!tic_git_push(a, NULL, &result) && result.behind && !result.auth);
    assert(strcmp(tic_git_current(a), "master") == 0);
    assert(!siteHas(server, "main", NULL) && !siteHas(server, "master", "main.lua"));
    assert(!tic_git_distance(a, &ahead, &behind) && ahead == 1 && behind == 0);

    pull(a);
    assert(holds(a, &cart));
    push(a);
    assert(tic_git_distance(a, &ahead, &behind) && ahead == 0 && behind == 0);
    assert(siteHas(server, "master", "main.lua") && siteHas(server, "master", "README.md") && siteHas(server, "master", "LICENSE"));
    assert(!siteHas(server, "main", NULL));
    assert(tic_git_log(a, log, 8) == 4 && strcmp(log[0].summary, "Merge origin/master") == 0);

    // the first version of the cart is still one, though it had no README, and
    // the README's own has no cart to give
    s32 none = 0, first = 0;

    for(s32 i = 0; i < 4; i++)
        if(strcmp(log[i].summary, "start") == 0)
            first = i;
        else if(strcmp(log[i].summary, "README.md") == 0)
            none = i;

    check(tic_git_load_at(a, log[first].id, &back, Lua, &result), &result);
    tile(&cart, 5, 0x66);
    commit(a, &cart, "tile 5");
    assert(tic_git_find(a, &back, Lua, &found));
    assert(!tic_git_load_at(a, log[none].id, &back, Lua, &result) && strstr(result.error, "no cart"));

    // it is known without the network from then on
    tic_git_close(a);
    a = tic_git_open(place("default-a.git"), &result);
    assert(a && strcmp(tic_git_current(a), "master") == 0);
    push(a);

    tic_git* b = device("default-b.git", server);
    pull(b);
    assert(strcmp(tic_git_current(b), "master") == 0 && holds(b, &cart));

    // the site gives the branch another name: here it changes with it
    siteFirst(server, "trunk", true);
    tile(&cart, 6, 0x66);
    commit(a, &cart, "tile 6");
    push(a);
    assert(strcmp(tic_git_current(a), "trunk") == 0 && !siteHas(server, "master", NULL));
    pull(b);
    assert(strcmp(tic_git_current(b), "trunk") == 0 && holds(b, &cart));

    // it opens with another one, and the old one is still there: nothing moves
    siteAdd(server, "pages", "index.html");
    siteFirst(server, "pages", false);
    pull(b);
    assert(strcmp(tic_git_current(b), "trunk") == 0 && holds(b, &cart));

    tic_git_close(b);
    tic_git_close(a);
    puts("git default branch ok");
}

// A cart sent by a version that knew only main, to a site that opens with
// master: it goes to master with all it has, and main can be deleted.
static void testMoved(void)
{
    static tic_cartridge cart;
    tic_git_result result;
    tic_git_branch branches[4];
    char server[128];

    snprintf(server, sizeof server, "%s", place("moved.git"));
    siteMake(server, "main");

    tic_git* a = device("moved-a.git", server);
    fill(&cart);
    commit(a, &cart, "start");
    push(a);
    tic_git_close(a);

    // which is a repository that never heard the name of a branch
    git_repository* repo = siteOpen(place("moved-a.git"));
    git_reference_remove(repo, "refs/remotes/origin/HEAD");
    git_repository_free(repo);

    siteAdd(server, "master", "README.md");
    siteFirst(server, "master", false);

    a = device("moved-a.git", server);
    assert(strcmp(tic_git_current(a), "main") == 0);
    pull(a);
    assert(strcmp(tic_git_current(a), "master") == 0 && holds(a, &cart));
    push(a);
    assert(siteHas(server, "master", "main.lua") && siteHas(server, "master", "README.md") && siteHas(server, "main", "main.lua"));

    s32 count = tic_git_branches(a, branches, 4);
    assert(count == 2 && strcmp(branches[0].name, "main") == 0 && strcmp(branches[1].name, "master") == 0);
    assert(!branches[0].here && branches[0].there && !branches[0].first && branches[0].news == 0);
    assert(branches[1].here && branches[1].there && branches[1].first && branches[1].current);

    assert(tic_git_lost(a, "main", true) == 0);
    check(tic_git_delete_there(a, "main", NULL, &result), &result);
    assert(!siteHas(server, "main", NULL) && siteHas(server, "master", "main.lua"));
    assert(tic_git_branches(a, branches, 4) == 1);

    tic_git_close(a);
    puts("git old main ok");
}

// Two lines of work on one cart, here and on another device.
static void testBranches(void)
{
    static tic_cartridge game, boss, phone, both, back;
    tic_git_result result;
    tic_git_branch branches[8];
    tic_git_entry log[8];
    char server[128];
    s32 ahead, behind;

    snprintf(server, sizeof server, "%s", place("branches.git"));
    siteMake(server, "main");

    // before the first commit there is one, and it may have another name
    tic_git* a = device("branches-a.git", server);
    assert(tic_git_branches(a, branches, 8) == 1);
    assert(strcmp(branches[0].name, "main") == 0 && branches[0].current && branches[0].here && !branches[0].there && !branches[0].time);

    fill(&game);
    commit(a, &game, "start");
    push(a);

    // one from here has what is here, and nothing to send that is not there
    static const char* const Bad[] = {"", "two words", "-x", "a..b", "HEAD", "a/", "x~1"};

    for(s32 i = 0; i < COUNT_OF(Bad); i++)
        assert(!tic_git_create(a, Bad[i], NULL, &result) && strstr(result.error, "not a name"));

    assert(!tic_git_create(a, "main", NULL, &result) && strstr(result.error, "already"));
    check(tic_git_create(a, "boss", NULL, &result), &result);
    assert(strcmp(tic_git_current(a), "boss") == 0 && holds(a, &game));
    assert(!tic_git_distance(a, &ahead, &behind) && ahead == 0 && behind == 0);

    boss = game;
    tile(&boss, 2, 0x22);
    commit(a, &boss, "a boss");
    assert(!tic_git_distance(a, &ahead, &behind) && ahead == 1 && behind == 0);

    // each has its own cart, and its own history
    onto(a, "main");
    assert(holds(a, &game) && tic_git_log(a, log, 8) == 1);
    assert(tic_git_find(a, &boss, Lua, &log[0]) && strcmp(log[0].summary, "a boss") == 0);

    s32 count = tic_git_branches(a, branches, 8);
    assert(count == 2 && !branches[0].current && branches[0].news == 1 && branches[0].here && !branches[0].there && branches[0].time);
    assert(branches[1].current && branches[1].there);

    // it was empty when the push came: it had no branch to open with yet
    assert(!branches[1].first);

    // it goes to the server by its name, and from there to another device
    onto(a, "boss");
    push(a);
    assert(tic_git_distance(a, &ahead, &behind) && ahead == 0);
    assert(siteHas(server, "boss", "main.lua"));

    tic_git* b = device("branches-b.git", server);
    pull(b);
    assert(strcmp(tic_git_current(b), "main") == 0 && holds(b, &game));
    count = tic_git_branches(b, branches, 8);
    assert(count == 2 && !branches[0].here && branches[0].there && branches[0].news == 1);
    onto(b, "boss");
    assert(holds(b, &boss) && tic_git_distance(b, &ahead, &behind) && ahead == 0 && behind == 0);

    phone = boss;
    tile(&phone, 3, 0x33);
    commit(b, &phone, "its weapon");
    push(b);

    // what is new there shows in the list, and is here when it is chosen
    onto(a, "main");
    pull(a);
    count = tic_git_branches(a, branches, 8);
    assert(count == 2 && branches[0].news == 2 && !branches[0].first && branches[1].first);
    onto(a, "boss");
    assert(holds(a, &phone) && tic_git_distance(a, &ahead, &behind) && ahead == 0 && behind == 0);

    // a merge: only moves on when there is nothing new here, and has both when
    // there is
    onto(a, "main");
    tile(&game, 6, 0x66);
    commit(a, &game, "a tree");
    check(tic_git_merge(a, "boss", "Davi", "davi@example.com", &result), &result);
    assert(!result.unchanged);
    both = phone;
    tile(&both, 6, 0x66);
    assert(holds(a, &both) && tic_git_log(a, log, 8) == 5 && strcmp(log[0].summary, "Merge boss") == 0);
    assert(branchOf(branches, tic_git_branches(a, branches, 8), "boss")->news == 0);

    check(tic_git_merge(a, "boss", "Davi", "davi@example.com", &result), &result);
    assert(result.unchanged);
    onto(a, "boss");
    check(tic_git_merge(a, "main", "Davi", "davi@example.com", &result), &result);
    assert(!result.unchanged && holds(a, &both) && strcmp((tic_git_log(a, log, 8), log[0].summary), "Merge boss") == 0);
    assert(!tic_git_merge(a, "none", "Davi", "davi@example.com", &result) && strstr(result.error, "none"));

    // the same row on both: a side is chosen, as in a pull
    tile(&both, 9, 0x11);
    commit(a, &both, "nine here");
    onto(a, "main");
    both.banks[0].tiles.data[9] = (tic_tile){{0}};
    tile(&both, 9, 0x99);
    commit(a, &both, "nine there");
    assert(!tic_git_merge(a, "boss", "Davi", "davi@example.com", &result) && result.conflicts == 1);
    tic_git_clash* clashes = tic_git_clashes(a, &count);
    assert(count == 1 && clashes[0].row == 9 && clashes[0].mine[0] == '9' && clashes[0].theirs[0] == '1');
    clashes[0].side = TIC_GIT_THEIRS;
    check(tic_git_finish(a, "Davi", "davi@example.com", &result), &result);
    assert(tic_git_log(a, log, 8) == 8 && strcmp(log[0].summary, "Merge boss") == 0);
    check(tic_git_load(a, &back, Lua, &result), &result);
    assert(tileOf(&back, 9) == 0x11);

    // the choice is of one branch: on another it is given up
    onto(a, "boss");
    tile(&back, 9, 0x77);
    commit(a, &back, "nine again");
    onto(a, "main");
    tile(&back, 9, 0x55);
    commit(a, &back, "and again");
    assert(!tic_git_merge(a, "boss", "Davi", "davi@example.com", &result) && tic_git_clashes(a, &count));
    onto(a, "boss");
    assert(!tic_git_clashes(a, &count) && !tic_git_finish(a, "Davi", "davi@example.com", &result));

    // one that is deleted takes with it what no other has: here first, where
    // origin's is as it was
    assert(!tic_git_delete(a, "boss", &result) && strstr(result.error, "in use"));
    assert(!tic_git_delete(a, "none", &result));
    onto(a, "main");
    assert(tic_git_lost(a, "boss", false) == 1 && tic_git_lost(a, "boss", true) == 0);
    check(tic_git_delete(a, "boss", &result), &result);
    count = tic_git_branches(a, branches, 8);
    assert(count == 2 && !branches[0].here && branches[0].there);
    push(a);

    // and there, but for what no one here has seen
    onto(b, "boss");
    tile(&phone, 4, 0x44);
    commit(b, &phone, "more there");
    push(b);
    assert(!tic_git_delete_there(a, "boss", NULL, &result) && result.behind);
    assert(siteHas(server, "boss", NULL));
    pull(a);
    assert(tic_git_lost(a, "boss", true) == 1);
    check(tic_git_delete_there(a, "boss", NULL, &result), &result);
    assert(!siteHas(server, "boss", NULL) && tic_git_branches(a, branches, 8) == 1);
    assert(!tic_git_delete_there(a, "boss", NULL, &result));

    // one may start from an older version, and not from one that is not there
    static tic_git_entry all[32];
    const s32 commits = tic_git_log(a, all, 32);
    assert(!tic_git_create(a, "back", "0123456789012345678901234567890123456789", &result));
    assert(strcmp(tic_git_current(a), "main") == 0 && tic_git_branches(a, branches, 8) == 1);
    check(tic_git_create(a, "back", all[commits - 1].id, &result), &result);
    assert(strcmp(tic_git_current(a), "back") == 0 && tic_git_log(a, log, 8) == 1 && strcmp(log[0].summary, "start") == 0);
    onto(a, "main");
    assert(tic_git_log(a, all, 32) == commits && tic_git_lost(a, "back", false) == 0);
    check(tic_git_delete(a, "back", &result), &result);

    // the other device sees it gone, and still has its own
    pull(b);
    assert(!branchOf(branches, tic_git_branches(b, branches, 8), "boss")->there);

    // a name with a folder in it, where a branch of the folder's name was
    siteAdd(server, "art", "README.md");
    pull(a);
    assert(branchOf(branches, tic_git_branches(a, branches, 8), "art")->news == 1);
    siteDelete(server, "art");
    siteAdd(server, "art/tiles", "README.md");
    pull(a);
    count = tic_git_branches(a, branches, 8);
    assert(count == 2 && strcmp(branches[0].name, "art/tiles") == 0 && branches[0].there);

    // one with no cart in it is a place to put one
    onto(a, "art/tiles");
    assert(!tic_git_has_cart(a) && !tic_git_load(a, &back, Lua, &result) && strstr(result.error, "no cart"));
    commit(a, &game, "the cart");
    assert(tic_git_has_cart(a) && holds(a, &game));
    push(a);
    assert(siteHas(server, "art/tiles", "README.md") && siteHas(server, "art/tiles", "main.lua"));

    tic_git_close(b);
    tic_git_close(a);
    puts("git branches ok");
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

    tic_git_close(git);
    closeDoor(&door);
    assert(door.came >= 4 && !door.login);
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
    tic_git* b = device("b.git", place("server.git"));
    pull(b);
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
    testDefault();
    testMoved();
    testBranches();
    testLogin();

    puts("git tests passed");
    return 0;
}
