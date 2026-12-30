/* The language server client links with nothing of the studio: this file builds
 * lsp.c alone and drives it as the editor does, a request and a later look at
 * what came back. The server is lsp_fake_server.c, whose path the build gives
 * as LSP_FAKE_SERVER.
 *
 * Target lsp-test in cmake/tests.cmake.
 */
#include "studio/lsp.h"
#include "api.h"
#include "c/tic80_lua.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
static void nap(void)
{
    Sleep(20);
}
#else
#include <unistd.h>
static void nap(void)
{
    usleep(20 * 1000);
}
#endif

// --- The tests ----------------------------------------------------------------

static const char Version[] = "Lua 5.3";

// Looks until a file has this many problems and the first one is on this line
// with this message, for half a minute.
static TypeckResult waitFor(Lsp* lsp, const char* file, s32 count, s32 line, const char* message)
{
    TypeckResult r;

    for(s32 i = 0; i < 1500; i++, nap())
    {
        lsp_take(lsp, file, &r);

        if(r.state == TypeckIdle && r.count == count && (!count || (r.problems[0].line == line && !strcmp(r.problems[0].message, message))))
            return r;
    }

    printf("%s: %d problems, the first \"%s\" on line %d; %s\n", file ? file : "all", r.count, r.problems[0].message, r.problems[0].line, r.failure);
    assert(!"the answer did not come");
    return r;
}

static TypeckResult waitFailed(Lsp* lsp)
{
    TypeckResult r;

    for(s32 i = 0; i < 1500; i++, nap())
    {
        lsp_take(lsp, NULL, &r);

        if(r.state == TypeckFailed)
            return r;
    }

    assert(!"it did not fail");
    return r;
}

static Lsp* openServer(const char* arg)
{
    Lsp* lsp = lsp_new(LSP_FAKE_SERVER, arg, "lua");
    assert(lsp);
    return lsp;
}

static void testSupport(void)
{
    char path[TYPECK_PATH];
    assert(!lsp_find("/no/such/folder", path, sizeof path) || getenv("TIC80_LUALS") || getenv("PATH"));
    assert(lsp_supported());
    printf("lsp find ok\n");
}

static void testServer(void)
{
    Lsp* lsp = openServer(NULL);

    TypeckResult r;
    lsp_take(lsp, NULL, &r);
    assert(r.state == TypeckOff && r.count == 0);

    // two files, a problem in each; a quote and a newline in the text travel whole
    const TypeckFile two[] = {
        {"main.lua", "local a = \"q\"\n  BAD line\nok\n"},
        {"util.lua", "WARN\nfine\n"},
    };
    lsp_request(lsp, two, 2, NULL, Version);

    r = waitFor(lsp, "main.lua", 1, 2, "bad here");
    assert(r.problems[0].column == 3 && r.problems[0].error && !strcmp(r.problems[0].file, "main.lua"));

    r = waitFor(lsp, "util.lua", 1, 1, "warn here");
    assert(r.problems[0].column == 1 && !r.problems[0].error);

    lsp_take(lsp, NULL, &r);
    assert(r.count == 2);
    lsp_take(lsp, "other.lua", &r);
    assert(r.count == 0);
    printf("lsp problems ok\n");

    // an edit goes whole; the old problem is gone, a new one is there
    const TypeckFile edit[] = {
        {"main.lua", "local a = 1\nok\nBAD again\nFILES\n"},
        {"util.lua", "WARN\nfine\n"},
    };
    lsp_request(lsp, edit, 2, NULL, Version);

    r = waitFor(lsp, "main.lua", 2, 3, "bad here");
    assert(!strcmp(r.problems[1].message, "2 files"));
    printf("lsp change ok\n");

    // a file that is not in the request any more is closed: its problems go,
    // and so does what the server had of it
    const TypeckFile one[] = {{"main.lua", "FILES\n"}};
    lsp_request(lsp, one, 1, NULL, Version);
    waitFor(lsp, NULL, 1, 1, "1 files");
    printf("lsp close ok\n");

    // a hint is shown when the cart asks for the unused names, as it asks. The
    // server says it once, so the level alone brings it out
    const TypeckFile unused[] = {{"main.lua", "UNUSED local\nWARN\n"}};
    lsp_request(lsp, unused, 1, NULL, Version);
    waitFor(lsp, NULL, 1, 2, "warn here");

    lsp_request(lsp, unused, 1, "implicit-any=off, unused=warn", Version);
    r = waitFor(lsp, NULL, 2, 2, "warn here");
    assert(r.problems[1].line == 1 && !r.problems[1].error);

    lsp_request(lsp, unused, 1, "unused=error", Version);
    r = waitFor(lsp, NULL, 2, 2, "warn here");
    assert(r.problems[1].line == 1 && r.problems[1].error && !r.problems[0].error);

    lsp_request(lsp, unused, 1, "unused=off", Version);
    waitFor(lsp, NULL, 1, 2, "warn here");
    printf("lsp levels ok\n");

    // however many there are, they do not leave a warning out
    char many[16 * TYPECK_PROBLEMS] = "";

    for(s32 i = 0; i < TYPECK_PROBLEMS; i++)
        strcat(many, "UNUSED\n");

    strcat(many, "WARN\n");
    lsp_request(lsp, &(TypeckFile){"main.lua", many}, 1, "unused=warn", Version);
    waitFor(lsp, NULL, TYPECK_PROBLEMS, TYPECK_PROBLEMS + 1, "warn here");
    printf("lsp many ok\n");

    // closing does not wait for anything
    lsp_free(lsp);
    printf("lsp free ok\n");
}

// All the files of the largest cart go.
static void testFiles(void)
{
    Lsp* lsp = openServer(NULL);

    char names[TYPECK_FILES][TYPECK_FILE];
    TypeckFile files[TYPECK_FILES];

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        snprintf(names[i], sizeof names[i], "file%d.lua", i);
        files[i] = (TypeckFile){names[i], "FILES\n"};
    }

    char all[32];
    snprintf(all, sizeof all, "%d files", TYPECK_FILES);

    lsp_request(lsp, files, TYPECK_FILES, NULL, Version);
    waitFor(lsp, names[TYPECK_FILES - 1], 1, 1, all);

    lsp_free(lsp);
    printf("lsp files ok\n");
}

// The server asks for its settings: the names of the API, which it would call
// undefined, and the version of the cart's Lua, which can change.
static void testSettings(void)
{
    Lsp* lsp = openServer(NULL);

    const TypeckFile files[] = {
        {"main.lua", "cls(0)\nVERSION\n"},
        {"a level, \xc3\xa9.lua", "WARN\n"}, // the name goes there and back
    };
    lsp_request(lsp, files, 2, NULL, "Lua 5.5");
    waitFor(lsp, "main.lua", 1, 2, "Lua 5.5");
    waitFor(lsp, files[1].name, 1, 1, "warn here");

    lsp_request(lsp, files, 2, NULL, Version);
    waitFor(lsp, "main.lua", 1, 2, Version);

    lsp_free(lsp);
    printf("lsp settings ok\n");
}

// Each kind has its level, and a message is its first line.
static void testKinds(void)
{
    static const struct
    {
        const char* text;
        const char* kind;
        bool byDefault;
        const char* message;
    } Cases[] = {
        {"TYPED\n", "types", true, "param-type-mismatch here"},
        {"NIL\n", "nil", true, "nil here"},
        {"NIL\n", "null", true, "nil here"},
        {"FIELD\n", "fields", true, "undefined-field here"},
        {"DEAD\n", "unreachable", false, "unreachable-code here"},
        {"UNUSED\n", "unused", false, "unused-local here"},
    };

    for(size_t i = 0; i < sizeof Cases / sizeof *Cases; i++)
    {
        // a line of another kind goes with it, and stays as it is
        char text[64];
        snprintf(text, sizeof text, "%sBAD\n", Cases[i].text);

        Lsp* lsp = openServer(NULL);
        const TypeckFile file[] = {{"main.lua", text}};

        lsp_request(lsp, file, 1, NULL, Version);
        waitFor(lsp, NULL, 2 - !Cases[i].byDefault, 2 - Cases[i].byDefault, Cases[i].byDefault ? Cases[i].message : "bad here");

        static const char* const Values[] = {"off", "warn", "error"};

        for(s32 v = 0; v < 3; v++)
        {
            char levels[64];
            snprintf(levels, sizeof levels, "other=off,  %s = %s", Cases[i].kind, Values[v]);
            lsp_request(lsp, file, 1, levels, Version);

            TypeckResult r;
            lsp_take(lsp, NULL, &r);
            assert(r.count == 1 + (v > 0));

            for(s32 n = 0; n < r.count; n++)
                if(r.problems[n].line == 1)
                    assert(r.problems[n].error == (v == 2) && !strcmp(r.problems[n].message, Cases[i].message));
                else
                    assert(r.problems[n].error);
        }

        lsp_free(lsp);
    }

    printf("lsp kinds ok\n");
}

// Every function of the API is in the document the server gets.
static void testApi(void)
{
#define TIC_API_DEF(name, ...) assert(strstr(Tic80Lua, "\nfunction " #name "("));
    TIC_API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
    printf("lsp api ok\n");
}

// Another cart: what was said about the last one goes at once. The same cart
// again has its problems again, which the server would not repeat.
static void testCarts(void)
{
    Lsp* lsp = openServer(NULL);

    const TypeckFile cart[] = {
        {"main.lua", "BAD\nFILES\n"},
        {"util.lua", "x\n"},
    };
    lsp_request(lsp, cart, 2, NULL, Version);
    waitFor(lsp, NULL, 2, 1, "bad here");

    TypeckResult r;

    for(s32 i = 0; i < 3; i++)
    {
        lsp_forget(lsp);
        lsp_take(lsp, NULL, &r);
        assert(r.count == 0);

        lsp_request(lsp, cart, 2, NULL, Version);
        r = waitFor(lsp, NULL, 2, 1, "bad here");
        assert(!strcmp(r.problems[1].message, "2 files"));
    }

    // a cart asked about just before the other came does not come back
    lsp_request(lsp, &(TypeckFile){"main.lua", "x\nBAD\n"}, 1, NULL, Version);
    lsp_forget(lsp);
    lsp_request(lsp, &(TypeckFile){"main.lua", "x\ny\nWARN\n"}, 1, NULL, Version);
    waitFor(lsp, NULL, 1, 3, "warn here");

    lsp_free(lsp);
    printf("lsp carts ok\n");
}

// A server that hangs does not hang the studio: a text bigger than a pipe waits
// for it, and closing ends both.
static void testDeaf(void)
{
    enum
    {
        Size = 1024 * 1024,
    };

    char* text = malloc(Size + 1);
    assert(text);
    memset(text, '-', Size);
    text[Size] = 0;

    Lsp* lsp = openServer("deaf");
    lsp_request(lsp, &(TypeckFile){"main.lua", text}, 1, NULL, Version);

    for(s32 i = 0; i < 25; i++)
        nap();

    const time_t start = time(NULL);
    lsp_free(lsp);
    assert(time(NULL) - start < 20);

    free(text);
    printf("lsp deaf ok\n");
}

// What went wrong is told, with the program's name.
static void testFailures(void)
{
    const TypeckFile files[] = {{"main.lua", "x = 1\n"}};

    Lsp* lsp = lsp_new("/no/such/place/lua-language-server", NULL, "lua");
    assert(lsp);
    lsp_request(lsp, files, 1, NULL, Version);
    TypeckResult r = waitFailed(lsp);
    assert(!strcmp(r.failure, "lua-language-server would not start"));
    lsp_free(lsp);

    lsp = openServer("gone");
    lsp_request(lsp, files, 1, NULL, Version);
    r = waitFailed(lsp);
    assert(strstr(r.failure, "lsp-fake-server") == r.failure && strstr(r.failure, " stopped"));
    lsp_free(lsp);

    // one that nothing was asked of was not started
    lsp_free(openServer(NULL));
    printf("lsp failures ok\n");
}

int main(void)
{
    testSupport();
    testServer();
    testFiles();
    testSettings();
    testKinds();
    testApi();
    testCarts();
    testDeaf();
    testFailures();
    printf("lsp ok\n");
    return 0;
}
