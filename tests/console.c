/* The console's face, one request at a time: the module links with the core and
 * the modules it names, and the host in miniature below takes what the console
 * asks for and answers it — the part of the console no running app can show.
 *
 * Target console-test in cmake/tests.cmake; `ctest -R console` runs it.
 */
#include "studio/helptext.h"
#include "studio/embed.h"
#include "studio/screens/console.h"
#include "studio/account.h"
#include "studio/fs.h"
#include "studio/fsmount.h"
#include "studio/paths.h"
#include "core/core.h"
#include "fontmap.h"
#include "tools.h"
#include "ext/png.h"
#include "studio/typecheck.h"
#include "studio/typeckfiles.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zip.h>
#include <zlib.h>

// The platform the console and the modules under it reach for: nothing opens,
// the keyboard types nothing, and the clipboard is the test's own.
static char* Clipboard;

void tic_sys_open_path(const char* path)
{
}
static char openedUrl[TICNAME_MAX];

void tic_sys_open_url(const char* url)
{
    snprintf(openedUrl, sizeof openedUrl, "%s", url);
}
bool tic_sys_keyboard_text(char* text)
{
    return false;
}
void tic_sys_clipboard_set(const char* text)
{
    free(Clipboard);
    Clipboard = text ? strdup(text) : NULL;
}
bool tic_sys_clipboard_has()
{
    return Clipboard != NULL;
}
char* tic_sys_clipboard_get()
{
    return Clipboard ? strdup(Clipboard) : NULL;
}
void tic_sys_clipboard_free(const char* text)
{
    free((void*)text);
}

// The test's network, where net.c's own no-network shape would be: a request
// is held until the test answers it, so a command that waits on one is seen
// both waiting and answered. No socket is opened here either.
static net_get_callback netCallback;
static void* netCalldata;
static char netUrl[TICNAME_MAX];

void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    assert(!netCallback);

    netCallback = callback;
    netCalldata = calldata;
    snprintf(netUrl, sizeof netUrl, "%s", url);
}

static void answerNet(net_get_data answer)
{
    assert(netCallback);

    answer.calldata = netCalldata;
    answer.url = netUrl;

    netCallback(&answer);
}

// The request is over: the callback goes before it runs, so a request this
// answer starts — the export page after its stub — is the one left pending.
static void answerNetLast(net_get_data answer)
{
    assert(netCallback);

    net_get_callback callback = netCallback;
    netCallback = NULL;

    answer.calldata = netCalldata;
    answer.url = netUrl;

    callback(&answer);
}

// The shelf's requests go through the primitive: one held request, answered
// by the test, so a pairing or a shelf command is seen both waiting and
// answered.
static net_request_callback requestCallback;
static void* requestCalldata;
static net_method requestMethod;
static char requestUrl[TICNAME_MAX * 2];
static char requestAuthorization[128];

static bool requestHeld(void)
{
    return requestCallback != NULL;
}

void tic_net_request(tic_net* net, net_method method, const char* url, const net_header* headers, s32 headersCount, const void* body, s32 bodySize, net_request_callback callback, void* calldata)
{
    (void)net;
    (void)body;
    (void)bodySize;
    assert(!requestCallback);

    requestCallback = callback;
    requestCalldata = calldata;
    requestMethod = method;
    requestAuthorization[0] = '\0';
    snprintf(requestUrl, sizeof requestUrl, "%s", url);

    for(s32 i = 0; i < headersCount; i++)
        if(strcmp(headers[i].name, "Authorization") == 0)
            snprintf(requestAuthorization, sizeof requestAuthorization, "%s", headers[i].value);
}

static void answerRequestBytes(s32 status, const u8* body, s32 size)
{
    assert(requestCallback);

    net_request_callback callback = requestCallback;
    void* calldata = requestCalldata;
    requestCallback = NULL;

    net_request_data answer = {
        .type = net_request_done,
        .done = {.status = status, .size = size, .data = (u8*)body},
        .calldata = calldata,
        .url = requestUrl,
    };

    callback(&answer);
}

static void answerRequest(s32 status, const char* json)
{
    answerRequestBytes(status, (const u8*)json, (s32)strlen(json));
}

static void answerNetProgress(s32 size, s32 total)
{
    answerNet((net_get_data){.type = net_get_progress, .progress = {.size = size, .total = total}});
}

static void answerNetDone(const void* data, s32 size)
{
    answerNetLast((net_get_data){.type = net_get_done, .done = {.size = size, .data = (u8*)data}});
}

// A player as a version of Ticotico brings it: a zip with the program in it,
// or, with a page, the files of the web one.
static void answerNetZip(const char* const files[][2], s32 count)
{
    struct zip_t* zip = zip_stream_open(NULL, 0, ZIP_DEFAULT_COMPRESSION_LEVEL, 'w');
    assert(zip);

    for(s32 i = 0; i < count; i++)
    {
        assert(zip_entry_open(zip, files[i][0]) == 0);
        assert(zip_entry_write(zip, files[i][1], strlen(files[i][1])) == 0);
        assert(zip_entry_close(zip) == 0);
    }

    void* data = NULL;
    const ssize_t size = zip_stream_copy(zip, &data, NULL);
    assert(size > 0);
    zip_stream_close(zip);

    answerNetDone(data, (s32)size);
    free(data);
}

static void answerNetPlayer(void)
{
    static const char* const Files[][2] = {{"ticotico", "stub"}};
    answerNetZip(Files, COUNT_OF(Files));
}

static void answerNetError(void)
{
    answerNetLast((net_get_data){.type = net_get_error, .error = {.code = 404}});
}

typedef struct
{
    tic_mem* tic;
    tic_fs* fs;
    tic_account* account;
    Console* console;
    ConsoleView view;
    StudioConfig config;
    MouseState mouse[3];
    char* cmd;

} Host;

// A machine, a filesystem at the root the test names, an account over it, a
// config that prints nothing, and the console made out of them.
static Host* hostNewAt(const char* root, const char* cmd)
{
    Host* host = calloc(1, sizeof(Host));

    host->tic = tic_core_create(TIC80_SAMPLERATE, TIC80_PIXEL_COLOR_RGBA8888);
    host->fs = tic_fs_create(root, NULL);
    host->account = tic_account_create(host->fs, NULL);
    host->view.inFront = true;
    host->cmd = cmd ? strdup(cmd) : NULL;

    host->console = console_create(&(ConsoleDeps){
        .tic = host->tic,
        .fs = host->fs,
        .account = host->account,
        .config = &host->config,
        .mouse = host->mouse,
        .view = &host->view,

        .args = {.cmd = host->cmd},

        .boot = false,
    });

    return host;
}

// A machine, a filesystem pointing at nothing, a config that prints nothing,
// and the console made out of them — everything a host gives a module.
static Host* hostNew(const char* cmd)
{
    return hostNewAt("/tmp/", cmd);
}

static void hostFree(Host* host)
{
    console_free(host->console);
    tic_account_close(host->account);
    tic_core_close(host->tic);
    free(host->cmd);
    free(host);
}

// A frame of the console, and what it asked for: taken and left unanswered, so
// the caller answers for its kind, the way the studio's serving loop does.
static ConsoleAsk hostTick(Host* host)
{
    ConsoleAsk ask = {0};

    console_tick(host->console);

    if(!console_take(host->console, &ask))
        ask.kind = CONSOLE_ASK_NONE;

    return ask;
}

static ConsoleAsk hostTake(Host* host)
{
    ConsoleAsk ask = {0};

    assert(console_take(host->console, &ask));

    return ask;
}

static void hostAnswer(Host* host, ConsoleAnswer answer)
{
    console_answer(host->console, &answer);
}

enum
{
    ConsoleRow = TIC80_WIDTH / TIC_FONT_WIDTH,
    ConsoleRows = TIC80_HEIGHT / (TIC_FONT_HEIGHT + 1),
    ConsoleSpan = ConsoleRow * ConsoleRows * 16, // the test's messages stay in the first screens
};

// Whether the console has put `text` in its buffer. The buffer is a screen of
// rows whose first row is empty, so it is searched as flat bytes, not a string.
static bool said(Host* host, const char* text)
{
    const s32 len = (s32)strlen(text);

    for(s32 i = 0; i + len <= ConsoleSpan; i++)
        if(memcmp(host->console->text + i, text, len) == 0)
            return true;

    return false;
}

// The buffer offset of `text`, or -1.
static s32 found(Host* host, const char* text)
{
    const s32 len = (s32)strlen(text);

    for(s32 i = 0; i + len <= ConsoleSpan; i++)
        if(memcmp(host->console->text + i, text, len) == 0)
            return i;

    return -1;
}

// The console's non-blank rows from the one holding `from`, trailing blanks
// trimmed: the screen the user sees there, without the banner above it.
static void screenFrom(Host* host, const char* from, char* out, size_t size)
{
    const char* buffer = host->console->text;
    const s32 len = (s32)strlen(from);
    s32 offset = -1;
    s32 last = -1;

    for(s32 i = 0; i + len <= ConsoleSpan; i++)
        if(memcmp(buffer + i, from, len) == 0)
        {
            offset = i - i % ConsoleRow;
            break;
        }

    assert(offset >= 0);

    for(s32 i = 0; i < ConsoleSpan; i += ConsoleRow)
        for(s32 n = 0; n < ConsoleRow; n++)
            if(buffer[i + n] && buffer[i + n] != ' ')
            {
                last = i;
                break;
            }

    assert(last >= offset);

    char* dst = out;

    for(const char* row = buffer + offset; row <= buffer + last; row += ConsoleRow)
    {
        s32 n = ConsoleRow;

        while(n && (row[n - 1] == '\0' || row[n - 1] == ' '))
            n--;

        assert(dst + n + 1 < out + size);

        memcpy(dst, row, n);
        dst += n;
        *dst++ = '\n';
    }

    *dst = '\0';
}

// The prompt is where the input starts: nothing is printed after it.
static bool promptAtInput(Host* host)
{
    return host->console->input.text > host->console->text &&
           host->console->input.text[-1] == '>';
}

static void onSaved(const char* name, fs_result result, void* data)
{
    (void)name;
    *(bool*)data = result.code == FS_OK;
}

// A cart on the filesystem the console reads: the test's own, so a load has
// something real to find.
static void putCart(Host* host, const char* name)
{
    // A cart that is not all zeroes, so there is something to save at all.
    tic_tool_poke4(host->tic->cart.bank0.tiles.data[0].data, 0, 42);

    u8 buffer[TIC_CART_SAVE_SIZE];
    s32 size = tic_cart_save(&host->tic->cart, buffer);

    assert(size > 0);

    bool saved = false;
    tic_fs_save(host->fs, name, buffer, size, onSaved, &saved);
    assert(saved);
}

// The first frame loads the language's demo cart, so the cart's name is the
// first thing the console asks for; a move is what it reports and the host
// performs, and nothing of the command is over until the answer comes.
static void testMoves(void)
{
    Host* host = hostNew("run & resume & cls & exit");
    ConsoleAsk ask;

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    assert(ask.clear);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_RUN);
    assert(console_active(host->console));
    hostAnswer(host, (ConsoleAnswer){0});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_RESUME);
    hostAnswer(host, (ConsoleAnswer){0});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE); // cls prints, asks for nothing

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_EXIT);
    hostAnswer(host, (ConsoleAnswer){0});

    hostFree(host);
}

// A command that would throw the cart away asks first, and the dialog is the
// host's to show: the console reports the rows and what a "yes" continues.
static void testConfirmNo(void)
{
    Host* host = hostNew("new");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    host->view.cartChanged = true;

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    assert(ask.rowsCount == 3);

    hostAnswer(host, (ConsoleAnswer){.yes = false});

    assert(console_active(host->console));
    assert(!said(host, "new cart has been created"));

    hostFree(host);
}

// Answered yes, the console's own flow continues — and what it needs from the
// host next is another ask, raised from inside the answer: the loaded cart's
// name, which only the answer can bring back.
static void testLoad(void)
{
    Host* host = hostNew("load smoke.tic");

    putCart(host, "smoke.tic");

    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    host->view.cartChanged = true;

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    ask = hostTake(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    assert(strcmp(ask.name, "smoke.tic") == 0);
    hostAnswer(host, (ConsoleAnswer){.name = "smoke.tic"});

    assert(said(host, "cart smoke.tic loaded!"));

    // The prompt follows the message, not the command: the load ends on the
    // host's answer, and nothing is printed after the input's `>`.
    char screen[1024];
    screenFrom(host, ">load smoke.tic", screen, sizeof screen);
    assert(strcmp(screen, ">load smoke.tic\n"
                          "cart smoke.tic loaded!\n"
                          "use RUN command to run it\n"
                          "a .tic: CONVERT makes a .tico of it\n"
                          "\n"
                          ">\n") == 0);
    assert(promptAtInput(host));

    tic_fs_delfile(host->fs, "smoke.tic");

    hostFree(host);
}

// A bare name is the .tico, and the .tic when there is no .tico.
static void testLoadBareName(void)
{
    static const char* Files[] = {"bare.tic", "bare.tico"};

    for(s32 i = 0; i < COUNT_OF(Files); i++)
    {
        Host* host = hostNew("load bare");
        putCart(host, Files[i]);

        hostTick(host);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        assert(strcmp(ask.name, Files[i]) == 0);
        hostAnswer(host, (ConsoleAnswer){.name = Files[i]});
        assert(said(host, "CONVERT") == (i == 0));

        hostFree(host);
    }

    Host* host = hostNew(NULL);

    for(s32 i = 0; i < COUNT_OF(Files); i++)
        tic_fs_delfile(host->fs, Files[i]);

    hostFree(host);
}

// The host converts; the console says which cart, and tells what came of it.
static void testConvert(void)
{
    static const struct
    {
        const char* cmd;
        const char* name;
    } Commands[] = {{"convert", NULL}, {"convert game", "game.tic"}, {"convert game.tic", "game.tic"}, {"convert my.game", "my.game.tic"}, {"convert game.tico", "game.tico"}};

    for(s32 i = 0; i < COUNT_OF(Commands); i++)
    {
        Host* host = hostNew(Commands[i].cmd);

        hostTick(host);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_CONVERT);
        assert(Commands[i].name ? strcmp(ask.name, Commands[i].name) == 0 : !ask.name);

        if(i == 0)
        {
            hostAnswer(host, (ConsoleAnswer){.result = {FS_UNSUPPORTED, "no .tic is open"}, .name = ""});
            assert(said(host, "no .tic is open"));
            assert(host->console->failed);
        }
        else
        {
            hostAnswer(host, (ConsoleAnswer){.result = {FS_OK, NULL}, .name = "game.tico"});
            assert(said(host, "cart game.tico created!"));
            assert(!host->console->failed);
        }

        assert(promptAtInput(host));
        hostFree(host);
    }
}

// The host has the copies; the console lists them, and asks for one by number.
static void testBackup(void)
{
    static const BackupCopy Copies[] = {{.number = 12, .date = 1798300000, .ext = ".tico"}, {.number = 11, .ext = ".tico"}};

    Host* host = hostNew("backup & backup & backup 2");

    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_COPIES);
    hostAnswer(host, (ConsoleAnswer){0});
    assert(said(host, "no copies of this cart yet"));

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_COPIES);
    hostAnswer(host, (ConsoleAnswer){.copies = Copies, .copiesCount = COUNT_OF(Copies)});
    assert(said(host, "   1  2026-12-2") && said(host, "   2  "));

    // what is not saved would be lost, so it asks first
    host->view.cartChanged = true;
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    ask = hostTake(host);
    assert(ask.kind == CONSOLE_ASK_CART_BACK && ask.index == 2);
    hostAnswer(host, (ConsoleAnswer){.ok = true});
    assert(said(host, "the copy is open and not saved"));
    assert(promptAtInput(host));

    hostFree(host);
}

// `project` has the host open the folder or make it, and `load` gets there when
// no cart has the name. Only a folder with a cart takes the open one away.
static void testProject(void)
{
    Host* host = hostNew("project a.tico & project .. & project game & project game & load game");
    const char* folder = "project-test";

    tic_fs_makedir(host->fs, folder);
    tic_fs_changedir(host->fs, folder);
    tic_fs_makedir(host->fs, "game");
    fs_remove(tic_fs_path(host->fs, "game/main.lua"));

    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    host->view.cartChanged = true;

    ConsoleAsk ask = {0};
    for(s32 i = 0; i < 16 && ask.kind == CONSOLE_ASK_NONE; i++)
        ask = hostTick(host);

    assert(said(host, "name a folder"));
    assert(ask.kind == CONSOLE_ASK_CART_FOLDER && strcmp(ask.name, "game") == 0);
    hostAnswer(host, (ConsoleAnswer){.name = "game"});
    assert(said(host, "the cart is in the folder game"));

    assert(fs_write(tic_fs_path(host->fs, "game/main.lua"), "-- script: lua\n", 15));

    for(s32 pass = 0; pass < 2; pass++)
    {
        ask = (ConsoleAsk){0};
        for(s32 i = 0; i < 16 && ask.kind == CONSOLE_ASK_NONE; i++)
            ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CONFIRM);
        hostAnswer(host, (ConsoleAnswer){.yes = true});
        ask = hostTake(host);

        for(s32 i = 0; i < 16 && ask.kind == CONSOLE_ASK_NONE; i++)
            ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_FOLDER && strcmp(ask.name, "game") == 0);
        hostAnswer(host, pass ? (ConsoleAnswer){.result = {FS_IO, "finish the merge in main.lua"}}
                              : (ConsoleAnswer){.ok = true, .name = "game"});
    }

    assert(said(host, "game loaded!") && said(host, "finish the merge in main.lua"));
    hostFree(host);
    puts("project ok");
}

// `convert all` asks for the folder's .tic files one by one.
static void testConvertAll(void)
{
    static const char* Files[] = {"one.tic", "two.tic", "three.tico", "four.png"};

    Host* host = hostNew("mkdir convert-test & cd convert-test & convert all & convert all");
    tic_fs_makedir(host->fs, "convert-test");
    tic_fs_changedir(host->fs, "convert-test");

    for(s32 i = 0; i < COUNT_OF(Files); i++)
        putCart(host, Files[i]);

    tic_fs_dirback(host->fs);

    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ConsoleAsk ask = {0};

    for(s32 i = 0; i < 6 && ask.kind == CONSOLE_ASK_NONE; i++)
        ask = hostTick(host);

    bool one = false, two = false;

    for(s32 i = 0; i < 2; i++)
    {
        assert(ask.kind == CONSOLE_ASK_CART_CONVERT);
        one |= strcmp(ask.name, "one.tic") == 0;
        two |= strcmp(ask.name, "two.tic") == 0;

        // The second is there already, which is said and is no failure.
        hostAnswer(host, (ConsoleAnswer){.result = i ? (fs_result){FS_EXISTS, "already there"} : (fs_result){FS_OK, NULL}, .name = ""});

        if(i == 0)
            ask = hostTake(host);
    }

    assert(one && two);
    assert(said(host, "already there"));
    assert(said(host, "1 of 2 converted"));

    tic_fs_delfile(host->fs, "one.tic");
    tic_fs_delfile(host->fs, "two.tic");

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);
    assert(said(host, "no .tic files in this folder"));
    assert(promptAtInput(host));

    tic_fs_delfile(host->fs, "three.tico");
    tic_fs_delfile(host->fs, "four.png");
    tic_fs_dirback(host->fs);
    tic_fs_deldir(host->fs, "convert-test");
    hostFree(host);
}

// A command's error marks the console; a clean command does not. The CLI run
// turns the mark into its exit status.
static void testCommandFailure(void)
{
    {
        Host* host = hostNew("load no-such-cart.tic");
        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        hostTick(host);
        assert(console_failed(host->console));
        hostFree(host);
    }

    {
        Host* host = hostNew("help ls");
        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        hostTick(host);
        assert(!console_failed(host->console));
        hostFree(host);
    }

    {
        Host* host = hostNew("load");
        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        hostTick(host);
        assert(console_failed(host->console));
        hostFree(host);
    }

    {
        Host* setup = hostNew(NULL);
        static const u8 Data = 0;
        bool saved = false;
        tic_fs_save(setup->fs, "not-a-folder.tic", &Data, 1, onSaved, &saved);
        assert(saved);
        hostFree(setup);
    }

    {
        Host* host = hostNew("cd not-a-folder.tic");
        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        hostTick(host);
        assert(console_failed(host->console));
        tic_fs_delfile(host->fs, "not-a-folder.tic");
        hostFree(host);
    }
}

// A section load replaces one part and keeps the cart's name: the message says
// which part, and points at no RUN.
static void testLoadSection(void)
{
    Host* host = hostNew("load smoke.tic screen");
    putCart(host, "smoke.tic");

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    host->view.cartChanged = true;

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    ask = hostTake(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    assert(ask.name == NULL);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    assert(said(host, "screen loaded!"));
    assert(!said(host, "use RUN"));

    tic_fs_delfile(host->fs, "smoke.tic");

    hostFree(host);
}

// A file the decoder rejects reports the file, whatever broke it.
static void assertScreenImportRejected(const char* file, const void* data, s32 size)
{
    char cmd[TICNAME_MAX + sizeof "import screen "];
    snprintf(cmd, sizeof cmd, "import screen %s", file);

    Host* host = hostNew(cmd);
    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    bool saved = false;
    tic_fs_save(host->fs, file, data, size, onSaved, &saved);
    assert(saved);

    hostTick(host);

    char message[TICNAME_MAX + 64];
    snprintf(message, sizeof message, "%s is not a valid PNG file", file);
    assert(said(host, message));
    assert(!said(host, "not imported"));

    tic_fs_delfile(host->fs, file);
    hostFree(host);
}

// A screen import that fails says why: a file the decoder rejects, or one that
// is not the screen's size.
static void testImportScreenErrors(void)
{
    static const u8 NotPng[] = "not a png";
    static const u8 ShortPng[] = "abc";
    static const u8 CutPng[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a, 0x00};

    assertScreenImportRejected("bad.png", NotPng, sizeof NotPng - 1);
    assertScreenImportRejected("abc.png", ShortPng, sizeof ShortPng - 1);
    assertScreenImportRejected("cut.png", CutPng, sizeof CutPng);

    Host* host = hostNew("import screen small.png");
    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    png_rgba* pixels = calloc(4, sizeof(png_rgba));
    assert(pixels);
    png_img img = {.width = 2, .height = 2, .pixels = pixels};
    png_buffer png = png_write(img, (png_buffer){NULL, 0});
    free(pixels);
    assert(png.data);

    bool saved = false;
    tic_fs_save(host->fs, "small.png", png.data, png.size, onSaved, &saved);
    assert(saved);

    free(png.data);

    hostTick(host);
    assert(said(host, "small.png is 2x2, need 240x136"));
    assert(!said(host, "not imported"));

    tic_fs_delfile(host->fs, "small.png");
    hostFree(host);
}

// A full-size screen imports; the same file cut inside its image data fails
// after the decoder has allocated the image.
static void testImportScreenData(void)
{
    const s32 Pixels = TIC80_WIDTH * TIC80_HEIGHT;
    png_img img = {.width = TIC80_WIDTH, .height = TIC80_HEIGHT, .pixels = calloc(Pixels, sizeof(png_rgba))};
    assert(img.pixels);

    for(s32 i = 0; i < Pixels; i++)
        img.pixels[i] = (png_rgba){.r = (u8)i, .g = (u8)(i >> 8), .b = (u8)(i >> 16), .a = 0xff};

    png_buffer png = png_write(img, (png_buffer){NULL, 0});
    assert(png.data);
    assert(png.size > 100);

    free(img.pixels);

    {
        Host* host = hostNew("import screen full.png");
        ConsoleAsk ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        bool saved = false;
        tic_fs_save(host->fs, "full.png", png.data, png.size, onSaved, &saved);
        assert(saved);

        hostTick(host);
        assert(said(host, "full.png imported :)"));

        tic_fs_delfile(host->fs, "full.png");
        hostFree(host);
    }

    assertScreenImportRejected("idat.png", png.data, png.size / 2);

    free(png.data);
}

// The cart the console saves is the host's to write; the answer carries what
// the console prints, and the host's other way in is its functions.
static void testSave(void)
{
    Host* host = hostNew("save smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_SAVE);
    assert(strcmp(ask.name, "smoke") == 0);

    hostAnswer(host, (ConsoleAnswer){.result = {FS_OK, NULL}, .name = "smoke.tic"});
    assert(said(host, "cart smoke.tic saved!"));

    char screen[1024];
    screenFrom(host, ">save smoke", screen, sizeof screen);
    assert(strcmp(screen, ">save smoke\ncart smoke.tic saved!\n\n>\n") == 0);
    assert(promptAtInput(host));

    console_trace(host->console, "traced", tic_color_white);
    assert(said(host, "traced"));

    console_error(host->console, "gone wrong");
    assert(said(host, "gone wrong"));

    console_done(host->console);
    assert(console_active(host->console));

    hostFree(host);
}

// A config's demo cart is loaded through the same answer as `load`: the message
// and the prompt wait for the host's name, and neither comes before it.
static void testConfigDefault(void)
{
    Host* host = hostNew("config default");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);

    char name[TICNAME_MAX];
    strcpy(name, ask.name);
    hostAnswer(host, (ConsoleAnswer){.name = name});

    assert(said(host, "loaded!"));

    // The demo's name can wrap the message, so the screen is checked by its
    // ends: the command first, the prompt alone at the end.
    char screen[1024];
    screenFrom(host, ">config default", screen, sizeof screen);
    assert(strncmp(screen, ">config default\ncart ", strlen(">config default\ncart ")) == 0);
    assert(strcmp(screen + strlen(screen) - strlen("\n>\n"), "\n>\n") == 0);
    assert(promptAtInput(host));

    hostFree(host);
}

// A native export's answer arrives on the network, after the command's own
// line is over: the result is one line under it, and then the prompt.
static void testExportNative(void)
{
    Host* host = hostNew("export linuxarm smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host); // the command goes out and its request becomes the test's
    assert(netCallback);
    assert(strcmp(netUrl, TIC_PLAYERS "ticotico-linux-arm64.zip") == 0);

    answerNetPlayer();

    char screen[1024];
    screenFrom(host, ">export linuxarm smoke", screen, sizeof screen);
    assert(strcmp(screen, ">export linuxarm smoke\nsmoke exported :)\n>\n") == 0);
    assert(promptAtInput(host));

    // The program left the zip, with the cart after it.
    s32 size = 0;
    char* game = fs_read(tic_fs_path(host->fs, "smoke"), &size);
    assert(game && size > 4 && memcmp(game, "stub", 4) == 0);

    s32 cartSize = 0;
    void* cart = embed_find_cart((u8*)game, size, &cartSize);
    assert(cart && cartSize > 0);
    free(cart);
    free(game);

    tic_fs_delfile(host->fs, "smoke");

    hostFree(host);
}

// What arrives and is not a player leaves no game behind.
static void testExportNotPlayer(void)
{
    Host* host = hostNew("export linuxarm smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);

    const u8 page[] = "<html>not here</html>";
    answerNetDone(page, sizeof page - 1);

    assert(said(host, "not exported"));
    assert(!fs_exists(tic_fs_path(host->fs, "smoke")));
    assert(promptAtInput(host));

    hostFree(host);
}

static char* zipText(const char* path, const char* name)
{
    struct zip_t* zip = zip_open(path, 0, 'r');
    assert(zip);

    char* text = NULL;

    if(zip_entry_open(zip, name) == 0)
    {
        const size_t size = (size_t)zip_entry_size(zip);
        text = calloc(1, size + 1);
        assert(zip_entry_noallocread(zip, text, size) >= 0);
        zip_entry_close(zip);
    }

    zip_close(zip);
    return text;
}

// The web player brings its page: one request, and the game's zip has the
// player's files, the page with the game's name and cart, and the cart.
static void testExportHtml(void)
{
    static const char* const Files[][2] =
        {
            {"tic80.js", "player"},
            {"index.html", "<head><title>Ticotico</title></head> var Module = {arguments: []};"},
            {"favicon.ico", "bird"},
        };

    Host* host = hostNew("export html smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);
    assert(strcmp(netUrl, TIC_PLAYERS "ticotico-html.zip") == 0);

    // Two languages in one cart: this player runs them, so there is no warning.
    snprintf(host->tic->cart.code.data, sizeof host->tic->cart.code.data, "%s",
             "-- script: lua\nfunction TIC() end\n-- @@@ file: b.js\nfunction b(){}\n");

    answerNetZip(Files, COUNT_OF(Files));
    assert(!netCallback);
    assert(said(host, "smoke.zip exported :)"));
    assert(!said(host, "warning"));

    char path[TICNAME_MAX];
    snprintf(path, sizeof path, "%s", tic_fs_path(host->fs, "smoke.zip"));

    struct zip_t* zip = zip_open(path, 0, 'r');
    assert(zip && zip_entries_total(zip) == 4);
    zip_close(zip);

    char* page = zipText(path, "index.html");
    assert(page && strcmp(page, "<head><title>smoke</title></head> var Module = {arguments: ['cart.tic']};") == 0);
    free(page);

    char* js = zipText(path, "tic80.js");
    assert(js && strcmp(js, "player") == 0);
    free(js);

    char* cart = zipText(path, "cart.tic");
    assert(cart);
    free(cart);

    tic_fs_delfile(host->fs, "smoke.zip");
    hostFree(host);

    puts("export html ok");
}

#if defined(TIC_BUILD_WITH_RHAI)
// The web player has no Rhai: the export says so and downloads nothing.
static void testExportHtmlRhai(void)
{
    static const char* const Carts[] =
        {
            "// script: rhai\nfn TIC() {}\n",
            "-- script: lua\nfunction TIC() end\n-- @@@ file: b.rhai\nfn b() {}\n",
        };

    for(s32 i = 0; i < COUNT_OF(Carts); i++)
    {
        Host* host = hostNew("export html smoke");
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        snprintf(host->tic->cart.code.data, sizeof host->tic->cart.code.data, "%s", Carts[i]);
        *netUrl = '\0';
        hostAnswer(host, (ConsoleAnswer){.name = ""});
        hostTick(host);

        assert(!*netUrl);
        assert(said(host, "the web player doesn't have Rhai yet"));
        hostFree(host);
    }

    puts("export html rhai ok");
}
#endif

// An export named a .tic targets a cartridge's own path, whatever the case:
// the command refuses it before any request (#2508).
static void testExportOverCart(void)
{
    static const char* Commands[] = {"export linuxarm smoke.tic", "export linuxarm smoke.TIC", "export linuxarm smoke.tico"};

    for(s32 i = 0; i < COUNT_OF(Commands); i++)
    {
        Host* host = hostNew(Commands[i]);
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        netCallback = NULL;
        netUrl[0] = '\0';
        hostTick(host);

        // Nothing was fetched, so nothing could have been written over the cart.
        assert(netCallback == NULL);
        assert(said(host, "is a cartridge"));

        hostFree(host);
    }
}

// The loaded cart is protected whatever its format: the console knows the
// name it loaded, so a PNG cart cannot be overwritten by a sprites export.
static void testExportOverLoadedCart(void)
{
    Host* host = hostNew("export sprites smoke.png");
    snprintf(host->console->loadedName, sizeof host->console->loadedName, "%s", "smoke.png");

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "is a cartridge"));

    hostFree(host);
}

// An export that appends its extension is refused by the final name too: a
// sprites export named `game` would write `game.png`, the loaded PNG cart.
static void testExportBareNameOverLoadedCart(void)
{
    char root[] = "/tmp/tic80-export-XXXXXX";
    assert(mkdtemp(root));

    Host* host = hostNewAt(root, "export sprites game");
    snprintf(host->console->loadedName, sizeof host->console->loadedName, "%s", "game.png");

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    char path[TICNAME_MAX];
    snprintf(path, sizeof path, "%s/game.png", root);

    assert(!fs_exists(path));
    assert(said(host, "is a cartridge"));

    hostFree(host);
    rmdir(root);
}

// The fetch reports every chunk; the console redraws one GET line instead of
// appending one per report, and the result takes its place.
static void testExportProgress(void)
{
    Host* host = hostNew("export linuxarm smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);
    assert(netCallback);

    answerNetProgress(10, 100);
    answerNetProgress(100, 100);

    assert(!said(host, "[10%]"));
    assert(said(host, "[100%]"));

    answerNetPlayer();

    char expected[TICNAME_MAX * 2];
    sprintf(expected, ">export linuxarm smoke\nGET %s [100%%]\nsmoke exported :)\n>\n", netUrl + STRLEN(TIC_PLAYERS));

    char screen[1024];
    screenFrom(host, ">export linuxarm smoke", screen, sizeof screen);
    assert(strcmp(screen, expected) == 0);
    assert(promptAtInput(host));

    tic_fs_delfile(host->fs, "smoke");

    hostFree(host);
}

// An error after a progress report gets its own line, not the tail of the GET
// line, and the prompt still comes last.
static void testExportError(void)
{
    Host* host = hostNew("export linuxarm smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);
    assert(netCallback);

    answerNetProgress(50, 100);

    // Every failure is tried again; the error is reported when the attempts
    // are spent.
    answerNetError();
    assert(netCallback);
    answerNetError();
    assert(netCallback);
    answerNetError();
    assert(!netCallback);

    char expected[TICNAME_MAX * 2];
    sprintf(expected, ">export linuxarm smoke\nGET %s [50%%]\nfile downloading error :(\n>\n", netUrl + STRLEN(TIC_PLAYERS));

    char screen[1024];
    screenFrom(host, ">export linuxarm smoke", screen, sizeof screen);
    assert(strcmp(screen, expected) == 0);
    assert(promptAtInput(host));

    hostFree(host);
}

// A sporadic download failure is tried again, and a later success is not
// reported as an error.
static void testExportRetry(void)
{
    Host* host = hostNew("export linuxarm smoke");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);
    assert(netCallback);
    assert(strcmp(netUrl, TIC_PLAYERS "ticotico-linux-arm64.zip") == 0);

    answerNetError();
    assert(netCallback);
    assert(strcmp(netUrl, TIC_PLAYERS "ticotico-linux-arm64.zip") == 0);

    answerNetError();
    assert(netCallback);

    answerNetPlayer();

    assert(said(host, "smoke exported :)"));
    assert(!said(host, "file downloading error"));

    tic_fs_delfile(host->fs, "smoke");
    hostFree(host);

    puts("export retry ok");
}

#if defined(TIC80_PRO)
// The player without the editors is TIC-80's, and its page comes apart.
// The export's page stage retries its own request, not the stub's.
static void testExportHtmlPageRetry(void)
{
    Host* host = hostNew("export html smoke alone=1");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);
    assert(netCallback);
    assert(strcmp(netUrl, TIC_ASSETS "/export/" TIC_VERSION_DIR "/htmllua") == 0);

    // The stub arrives; the page is asked for.
    const u8 stub[] = "stub";
    answerNetDone(stub, sizeof stub - 1);
    assert(netCallback);

    char page[TICNAME_MAX];
    sprintf(page, TIC_ASSETS "/js/" TIC_VERSION_DIR "/index.html");
    assert(strcmp(netUrl, page) == 0);

    answerNetError();
    assert(netCallback);
    assert(strcmp(netUrl, page) == 0);

    answerNetError();
    assert(netCallback);

    answerNetError();
    assert(!netCallback);
    assert(said(host, "file downloading error"));

    hostFree(host);

    puts("export page retry ok");
}

// A stub that needed a retry does not spend the page's attempts: the page
// stage starts its own three.
static void testExportHtmlStubRetry(void)
{
    Host* host = hostNew("export html smoke alone=1");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);
    assert(netCallback);

    answerNetError();
    assert(netCallback);

    // The stub arrives on its second attempt; the page is then asked for.
    const u8 stub[] = "stub";
    answerNetDone(stub, sizeof stub - 1);
    assert(netCallback);

    char page[TICNAME_MAX];
    sprintf(page, TIC_ASSETS "/js/" TIC_VERSION_DIR "/index.html");
    assert(strcmp(netUrl, page) == 0);

    // The page's own three attempts, none spent by the stub's retry.
    answerNetError();
    assert(netCallback);
    answerNetError();
    assert(netCallback);

    answerNetError();
    assert(!netCallback);
    assert(said(host, "file downloading error"));

    hostFree(host);

    puts("export stub retry ok");
}
#endif

// The --cmd batch: when the launch keeps its commands and every one of them has
// run, the host is told to show the console again for the next run.
static void testReplay(void)
{
    Host* host = hostNew("run");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_RUN);
    hostAnswer(host, (ConsoleAnswer){0});

    host->console->args.keepcmd = true;
    assert(console_replay(host->console));

    host->console->args.keepcmd = false;
    assert(!console_replay(host->console));

    hostFree(host);
}

// A batch's own run must not count itself before the host has run the cart:
// runGame reads that count the moment it is asked, for the rewind --keepcmd
// does, and a command already counted there would rewind instead of running.
static void testRunCountsOnAnswer(void)
{
    Host* host = hostNew("cls & run");
    ConsoleAsk ask = hostTick(host);

    host->console->args.keepcmd = true;

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host); // cls asks nothing, so it counts here
    assert(ask.kind == CONSOLE_ASK_NONE);
    assert(host->console->commands.current == 1);

    ask = hostTick(host); // run
    assert(ask.kind == CONSOLE_ASK_RUN);
    assert(host->console->commands.current == 1);
    assert(!console_replay(host->console)); // the host may start the cart

    hostAnswer(host, (ConsoleAnswer){0}); // ... and it counts now
    assert(host->console->commands.current == 2);
    assert(!host->console->counting);

    hostFree(host);
}

// The export's answer is the host's word for the file it wrote, and the
// console's message is the one that follows from it.
static void testExport(bool written)
{
    Host* host = hostNew("export sfx smoke.wav id=1");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_EXPORT_SFX);
    assert(strcmp(ask.name, "smoke.wav") == 0);
    assert(ask.index == 1);

    hostAnswer(host, (ConsoleAnswer){.ok = written});

    assert(written ? said(host, "smoke.wav exported :)") : said(host, "not exported"));

    hostFree(host);
}

// An alias names the same command, so help on it shows that command's page.
static void testHelpAlias(void)
{
    Host* host = hostNew("help ls");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "---=== COMMAND ===---"));
    assert(!said(host, "unknown topic"));

    hostFree(host);
}

// `news` has the newest version alone, one line to a title, and `news all` every
// one. The words of the badges are on their color.
static void testNews(void)
{
    s32 filled[2] = {0};

    for(s32 all = 0; all < 2; all++)
    {
        Host* host = hostNew(all ? "news all" : "news");
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});
        hostTick(host);

        bool shown = true;

        for(s32 i = 0; i < HelpNewsCount; i++)
        {
            const HelpNewsRow* row = &HelpNews[i];

            // the first of a version, and only it, may name one: the newest none
            assert(row->first ? !row->version == !i : !row->version);
            assert(strlen(row->title) <= ConsoleRow - strlen(" NEW  "));

            shown = shown && (i == 0 || !row->first || all);

            char line[64];
            snprintf(line, sizeof line, " %s  %s", row->fix ? "FIX" : "NEW", row->title);
            assert(said(host, line) == shown);
        }

        assert(said(host, "new in Ticotico"));

        for(s32 i = 0; i < ConsoleSpan; i++)
            filled[all] += host->console->color[i] > 0xf;

        hostFree(host);
    }

    assert(filled[0] >= ConsoleRow && filled[1] > filled[0]);

    Host* host = hostNew("news old");
    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);
    assert(said(host, "unknown parameter"));
    hostFree(host);

    puts("news ok");
}

// A .tgz as npm packs one, on the heap: each file a header, its bytes, and
// zeros up to a block; two blocks of zeros end it.
static u8* packTgz(const char* const files[][2], s32 count, s32* size)
{
    enum
    {
        Block = 512,
        Room = 64 * 1024
    };

    u8* tar = calloc(1, Room);
    u8* tgz = malloc(Room);
    s32 length = 0;

    for(s32 i = 0; i < count; i++)
    {
        const s32 bytes = (s32)strlen(files[i][1]);

        snprintf((char*)tar + length, 100, "%s", files[i][0]);
        snprintf((char*)tar + length + 124, 12, "%011o", (unsigned)bytes);
        tar[length + 156] = '0';
        memcpy(tar + length + Block, files[i][1], (size_t)bytes);
        length += Block + (bytes + Block - 1) / Block * Block;
        assert(length < Room - 2 * Block);
    }

    z_stream stream = {.next_in = tar, .avail_in = (uInt)(length + 2 * Block), .next_out = tgz, .avail_out = Room};

    assert(deflateInit2(&stream, Z_BEST_SPEED, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    assert(deflate(&stream, Z_FINISH) == Z_STREAM_END);
    *size = (s32)stream.total_out;
    deflateEnd(&stream);
    free(tar);

    return tgz;
}

static bool fileIs(const char* path, const char* text)
{
    s32 size = 0;
    char* data = fs_read(path, &size);
    const bool same = data && size == (s32)strlen(text) && memcmp(data, text, (size_t)size) == 0;

    free(data);
    return same;
}

#define INSTALL_ROOT "/tmp/ticotico-install"

static void wipeInstall(void)
{
    static const char* const Files[] = {"typescript.js", "lib.es5.d.ts", "LICENSE.txt"};
    char path[TICNAME_MAX];

    for(s32 i = 0; i < COUNT_OF(Files); i++)
    {
        snprintf(path, sizeof path, INSTALL_ROOT "/typescript/%s", Files[i]);
        fs_remove(path);
    }

    rmdir(INSTALL_ROOT "/typescript");
}

// The package npm publishes: whether it is that one, and what of it is kept.
static void testTypescriptPackage(void)
{
    static const struct
    {
        const char* text;
        s32 times;
        const char* digest; // its first bytes, from sha512sum
    } Digests[] =
        {
            {"", 1, "cf83e1357eefb8bd"},
            {"abc", 1, "ddaf35a193617aba"},
            {"a", 111, "fa9121c7b32b9e01"},
            {"a", 112, "c01d080efd492776"},
            {"a", 128, "b73d1929aa615934"},
            {"a", 1000, "67ba5535a46e3f86"},
        };

    for(s32 i = 0; i < COUNT_OF(Digests); i++)
    {
        char text[1024] = "";
        char hex[17];
        u8 digest[TYPECK_DIGEST];

        for(s32 n = 0; n < Digests[i].times; n++)
            strcat(text, Digests[i].text);

        typeck_digest(text, strlen(text), digest);

        for(s32 n = 0; n < 8; n++)
            snprintf(hex + n * 2, 3, "%02x", digest[n]);

        assert(strcmp(hex, Digests[i].digest) == 0);
    }

    fs_mkdir(INSTALL_ROOT);
    wipeInstall();

    static const char* const Files[][2] =
        {
            {"package/lib/typescript.js", "the compiler"},
            {"package/lib/tsc.js", "not needed"},
            {"package/lib/lib.es5.d.ts", "interface Array {}"},
            {"package/lib/lib.dom.d.ts", "a browser's"},
            {"package/lib/lib./../../../escaped.d.ts", "out of the folder"},
            {"package/lib/cs/lib.es5.d.ts", "of a folder inside"},
            {"package/LICENSE.txt", "Apache"},
        };

    s32 size = 0;
    u8* tgz = packTgz(Files, COUNT_OF(Files), &size);

    // cut anywhere, it is broken, and there is no compiler to find
    for(s32 cut = 0; cut < size - 8; cut += 7)
    {
        typeck_unpack(INSTALL_ROOT, tgz, cut);
        assert(typeck_unpack(INSTALL_ROOT, tgz, cut) || cut > size - 32);
    }

    wipeInstall();
    assert(typeck_unpack(INSTALL_ROOT, tgz, size / 2));
    assert(!fs_exists(INSTALL_ROOT "/typescript/typescript.js"));

    assert(!typeck_unpack(INSTALL_ROOT, tgz, size));
    assert(fileIs(INSTALL_ROOT "/typescript/typescript.js", "the compiler"));
    assert(fileIs(INSTALL_ROOT "/typescript/lib.es5.d.ts", "interface Array {}"));
    assert(fileIs(INSTALL_ROOT "/typescript/LICENSE.txt", "Apache"));
    assert(!fs_exists(INSTALL_ROOT "/typescript/tsc.js"));
    assert(!fs_exists(INSTALL_ROOT "/typescript/lib.dom.d.ts"));
    assert(!fs_exists("/tmp/escaped.d.ts") && !fs_exists(INSTALL_ROOT "/escaped.d.ts"));

    // a good .tgz that is not the version asked for
    assert(typeck_install(INSTALL_ROOT, tgz, size));
    free(tgz);

    // without the compiler in it, it is not the package
    wipeInstall();
    tgz = packTgz(Files + 1, 2, &size);
    assert(typeck_unpack(INSTALL_ROOT, tgz, size));
    free(tgz);
    wipeInstall();

    puts("typescript package ok");
}

static Host* installStart(const char* cmd)
{
    Host* host = hostNewAt(INSTALL_ROOT "/", cmd);
    const ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);

    return host;
}

static void testInstall(void)
{
    unsetenv("TIC80_TYPESCRIPT");
    fs_mkdir(INSTALL_ROOT);
    wipeInstall();

    // where it is looked for: under the folder, or where the variable says
    char path[TYPECK_PATH];
    assert(!typeck_find("/no/such/folder", path, sizeof path) && strcmp(path, "/no/such/folder/typescript/typescript.js") == 0);
    assert(!typeck_find("/no/such/folder/", path, sizeof path) && strcmp(path, "/no/such/folder/typescript/typescript.js") == 0);
    setenv("TIC80_TYPESCRIPT", "/bin/sh", 1);
    assert(typeck_find("/no/such/folder", path, sizeof path) && strcmp(path, "/bin/sh") == 0);
    unsetenv("TIC80_TYPESCRIPT");

    Host* host = installStart("install");
    assert(said(host, "usage: install typescript") && !netCallback);
    hostFree(host);

    host = installStart("install luals");
    assert(said(host, "unknown parameter") && !netCallback);
    hostFree(host);

    // the network fails, again and again
    host = installStart("install typescript");
    assert(strcmp(netUrl, TYPECK_PACKAGE) == 0);
    answerNetProgress(1, 4);
    assert(said(host, "GET TypeScript " TYPECK_VERSION " [25%]"));
    answerNetProgress(4, 0); // a server that does not say how much
    answerNetError();
    answerNetError();
    assert(!said(host, "file downloading error"));
    answerNetError();
    assert(!netCallback && said(host, "file downloading error"));
    hostFree(host);

    // what arrives is something else, as a page to sign in to a network
    host = installStart("install typescript");
    answerNetDone("<html>", 6);
    assert(said(host, "what arrived is not TypeScript " TYPECK_VERSION));
    assert(!fs_exists(INSTALL_ROOT "/typescript/typescript.js"));
    hostFree(host);

    // here already: nothing is downloaded
    fs_mkdir(INSTALL_ROOT "/typescript");
    assert(fs_write(INSTALL_ROOT "/typescript/typescript.js", "x", 1));
    host = installStart("install typescript");
    assert(said(host, "TypeScript is already here") && !netCallback);
    hostFree(host);
    wipeInstall();

    // the package itself, where the test has it
    const char* package = getenv("TYPESCRIPT_TGZ");

    if(package)
    {
        s32 size = 0;
        void* data = fs_read(package, &size);
        assert(data);

        host = installStart("install typescript");
        answerNetDone(data, size);
        free(data);

        assert(said(host, "TypeScript " TYPECK_VERSION " is here :)"));
        assert(fs_exists(INSTALL_ROOT "/typescript/typescript.js"));
        assert(hostTake(host).kind == CONSOLE_ASK_TYPESCRIPT);
        hostAnswer(host, (ConsoleAnswer){0});
        hostFree(host);
    }

    puts(package ? "install ok" : "install ok (no TYPESCRIPT_TGZ: the package itself was not tried)");
}

// The fill help is one topic: the API pages point at it, and the document
// carries it once instead of in every primitive's row.
static void testHelpFill(void)
{
    Host* host = hostNew("help fill");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "Fill patterns:"));
    assert(said(host, "Ordered-dither"));
    assert(said(host, "0x0001"));
    assert(said(host, "0xEFFF"));
    assert(!said(host, "$FILL_PATTERNS$"));

    hostFree(host);

    host = hostNew("help rect");
    ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "`help fill`"));
    assert(!said(host, "$FILL_PATTERNS$"));

    hostFree(host);
}

// Every page of the help fits the console: its code keeps its lines, and its
// paragraphs are one line each, which the console wraps.
static void testHelpPages(void)
{
    enum
    {
        Columns = ConsoleRow - 1,
    };

    for(s32 i = 0; i < HELP_PAGES; i++)
    {
        const HelpPage* page = &HelpPages[i];
        bool blank = true;

        for(const char* line = page->text; *line;)
        {
            const s32 size = (s32)strcspn(line, "\n");

            if(strncmp(line, "  ", 2) == 0)
                assert(size <= Columns);
            else if(size && *line != '-')
                assert(blank);

            blank = !size;
            line += size + (line[size] == '\n');
        }

        char command[TICNAME_MAX];
        snprintf(command, sizeof command, "help %s", page->name);

        Host* host = hostNew(command);
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});
        hostTick(host);

        char start[16];
        snprintf(start, sizeof start, "%s", page->text);
        assert(said(host, start));
        assert(!said(host, "unknown topic"));
        hostFree(host);
    }

    Host* host = hostNew("help");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);

    for(s32 i = 0; i < HELP_PAGES; i++)
        assert(said(host, HelpPages[i].name));

    hostFree(host);
    puts("help pages ok");
}

// The RAM and VRAM layouts draw with the extended box bytes, one byte a
// glyph: the rules are 37 cells wide, so the sizes the rows report stay put.
static void assertTablePrompt(Host* host)
{
    const char* bottom = "\x0F"
                         "\x0B\x0B\x0B\x0B\x0B\x0B\x0B"
                         "\x14"
                         "\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B"
                         "\x14"
                         "\x0B\x0B\x0B\x0B\x0B\x0B\x0B"
                         "\x10";
    s32 at = found(host, bottom);
    assert(at >= 0);

    const char* buffer = host->console->text;
    s32 i = at - at % ConsoleRow + ConsoleRow;

    for(; i < ConsoleSpan && buffer[i] != '>'; i++)
        assert(buffer[i] == '\0' || buffer[i] == ' ');

    assert(i < ConsoleSpan);
    assert(host->console->input.text == buffer + i + 1);
}

static void testHelpRam(void)
{
    Host* host = hostNew("help ram");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "\x0D\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x0E"));

    const s32 rule = found(host, "\x0D\x0B");
    assert(rule >= 0 && host->console->color[rule] == tic_color_dark_grey);
    assert(said(host, "\x11\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x13"));
    assert(said(host, "\x11\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x15"));
    assert(said(host, "\x0C ADDR  \x0C INFO              \x0C BYTES \x0C"));
    assert(said(host, "\x0C 14604 \x0C FONT"));
    assert(said(host, "\x0C 14EA4 \x0C ALT FONT"));
    assert(!said(host, "+-----------------------------------+"));
    assertTablePrompt(host);

    hostFree(host);

    host = hostNew("help vram");
    ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    assert(said(host, "\x0C          16KB VRAM LAYOUT         \x0C"));
    assert(said(host, "\x0C 00000 \x0C SCREEN"));
    assert(!said(host, "+-------+-------------------+-------+"));
    assertTablePrompt(host);

    hostFree(host);
}

static bool validUtf8(const char* text)
{
    for(s32 i = 0; text[i];)
    {
        u32 codepoint = 0;
        const s32 length = tic_font_utf8_next(text + i, 4, &codepoint);

        if(codepoint == 0xFFFD)
            return false;

        i += length;
    }

    return true;
}

static void pressKey(Host* host, tic_key key, tic_key mod)
{
    memset(&host->tic->ram->input.keyboard, 0, sizeof host->tic->ram->input.keyboard);
    host->tic->ram->input.keyboard.keys[0] = key;

    if(mod)
        host->tic->ram->input.keyboard.keys[1] = mod;
}

// The RAM table copies as a UTF-8 document: every box byte becomes its code
// point, and the bottom rule is its last line.
static void testHelpRamCopy(void)
{
    Host* host = hostNew("help ram");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
    hostTick(host);

    const s32 top = found(host, "\x0D\x0B");
    const s32 bottom = found(host, "\x0F\x0B\x0B\x0B\x0B\x0B\x0B\x0B\x14");
    assert(top >= 0 && bottom > top);

    host->console->select.start = host->console->text + top;
    host->console->select.end = host->console->text + bottom + 37;

    host->mouse[tic_mouse_middle].click = true;
    hostTick(host);
    memset(host->mouse, 0, sizeof host->mouse);

    assert(Clipboard);
    assert(validUtf8(Clipboard));
    assert(strstr(Clipboard, "\xE2\x95\x94\xE2\x95\x90")); // ╔═
    assert(strstr(Clipboard, "\xE2\x95\x91"));             // ║

    const char* end = Clipboard + strlen(Clipboard);
    const char* last = end;

    while(last > Clipboard && last[-1] != '\n')
        last--;

    assert(strncmp(last, "\xE2\x95\x9A", 3) == 0);    // ╚
    assert(strncmp(end - 3, "\xE2\x95\x9D", 3) == 0); // ╝
    assert(end - last == 37 * 3);

    // The console's own grid holds the same cells.
    assert(host->console->text[top] == 0x0D);
    assert(host->console->text[bottom] == 0x0F);
    assert(host->console->text[bottom + 36] == 0x10);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("help ram copy ok");
}

// A selection that crosses a row boundary has room for the newline the copy
// adds, even when both cells are four-byte glyphs.
static void testSelectionRowBreak(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    char* buffer = host->console->text;
    const s32 at = ConsoleRow - 1;

    buffer[at] = (char)0xD5;     // the key, four UTF-8 bytes
    buffer[at + 1] = (char)0xD6; // the coin, four too

    host->console->select.start = buffer + at;
    host->console->select.end = buffer + at + 2;

    pressKey(host, tic_key_c, tic_key_ctrl);
    hostTick(host);

    assert(Clipboard);
    assert(validUtf8(Clipboard));
    assert(strcmp(Clipboard, "\xF0\x9F\x94\x91\n\xF0\x9F\xAA\x99") == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("selection row break ok");
}

// Printed UTF-8 takes one cell per code point; a paste maps it back to slots.
static void testUtf8Input(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    console_trace(host->console, "cart "
                                 "\xE2\x94\x82"
                                 ".tic",
                  tic_color_white);
    assert(said(host, "\x01"
                      ".tic"));
    assert(!said(host, "\xE2\x94\x82"));

    // The printed path copies back as the same UTF-8.
    {
        const s32 at = found(host, "cart \x01.tic");
        assert(at >= 0);

        host->console->select.start = host->console->text + at;
        host->console->select.end = host->console->text + at + (s32)strlen("cart \x01.tic");

        pressKey(host, tic_key_c, tic_key_ctrl);
        hostTick(host);

        assert(Clipboard && strcmp(Clipboard, "cart \xE2\x94\x82.tic") == 0);
    }

    tic_sys_clipboard_set("\xE2\x94\x82"
                          "x");

    pressKey(host, tic_key_v, tic_key_ctrl);
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);

    assert(host->console->input.pos == 2);
    assert(host->console->input.text[0] == (char)0x01);
    assert(host->console->input.text[1] == 'x');
    assert(host->console->input.text[2] == '\0');
    assert(promptAtInput(host));

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("utf8 input ok");
}

// A pasted command with a newline or a tab must not run or break the line.
static void testPasteControls(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    tic_sys_clipboard_set("run\n");
    pressKey(host, tic_key_v, tic_key_ctrl);
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);
    assert(host->console->input.pos == 3);
    assert(memcmp(host->console->input.text, "run", 3) == 0);
    assert(host->console->input.text[3] == 0);

    tic_sys_clipboard_set("a\tb");
    pressKey(host, tic_key_v, tic_key_ctrl);
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);
    assert(host->console->input.pos == 5);
    assert(memcmp(host->console->input.text, "runab", 5) == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("paste controls ok");
}

// The line is a glyph of its own, while a cell of zero is the empty one: the
// console keeps ─ under a cell no font slot uses and copies it back as UTF-8.
static void testCellLine(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    console_trace(host->console, "a\xE2\x94\x80"
                                 "b",
                  tic_color_white);
    assert(said(host, "a\xFF"
                      "b"));

    const s32 at = found(host, "a\xFF"
                               "b");
    assert(at >= 0);

    host->console->select.start = host->console->text + at;
    host->console->select.end = host->console->text + at + 3;

    pressKey(host, tic_key_c, tic_key_ctrl);
    hostTick(host);

    assert(Clipboard && strcmp(Clipboard, "a\xE2\x94\x80"
                                          "b") == 0);

    // A paste maps the code point back to the same cell.
    tic_sys_clipboard_set("a\xE2\x94\x80"
                          "b");

    pressKey(host, tic_key_v, tic_key_ctrl);
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);

    assert(host->console->input.pos == 3);
    assert(host->console->input.text[0] == 'a');
    assert((u8)host->console->input.text[1] == 0xFF);
    assert(host->console->input.text[2] == 'b');
    assert(host->console->input.text[3] == '\0');

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("cell line ok");
}

// A collection glyph whose cell byte is a control character stays a glyph:
// ┼ is the newline byte but not a newline.
static void testCellBoxJunction(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    console_trace(host->console, "c\xE2\x94\xBC"
                                 "d",
                  tic_color_white);
    assert(said(host, "c\x0A"
                      "d"));

    const s32 at = found(host, "c\x0A"
                               "d");
    assert(at >= 0);

    host->console->select.start = host->console->text + at;
    host->console->select.end = host->console->text + at + 3;

    pressKey(host, tic_key_c, tic_key_ctrl);
    hostTick(host);

    assert(Clipboard && strcmp(Clipboard, "c\xE2\x94\xBC"
                                          "d") == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("cell box junction ok");
}

// The middle-click pastes the selection's text, not its UTF-8 bytes: the
// console maps the code points back to cells.
static void testMiddlePaste(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    console_trace(host->console, "\xE2\x94\x82"
                                 "x",
                  tic_color_white);

    const s32 at = found(host, "\x01"
                               "x");
    assert(at >= 0);

    host->console->select.start = host->console->text + at;
    host->console->select.end = host->console->text + at + 2;

    host->mouse[tic_mouse_middle].click = true;
    hostTick(host);
    memset(host->mouse, 0, sizeof host->mouse);

    assert(host->console->input.pos == 2);
    assert(host->console->input.text[0] == 0x01);
    assert(host->console->input.text[1] == 'x');
    assert(host->console->input.text[2] == '\0');
    assert(Clipboard && strcmp(Clipboard, "\xE2\x94\x82"
                                          "x") == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("middle paste ok");
}

// Prints `text` until a message no longer moves the cursor: the tail is
// pinned to the buffer's last row. The row it returns holds the prompt.
static s32 fillToBufferEnd(Host* host, const char* text)
{
    s32 row = -1;

    for(s32 i = 0; i < 2000; i++)
    {
        row = host->console->cursor.pos.y;
        console_trace(host->console, text, tic_color_white);

        if(host->console->cursor.pos.y == row)
            break;
    }

    assert(host->console->cursor.pos.y == row);
    return row;
}

// A full buffer wraps on its last row, and the line's first letter stays: it
// used to be written past the buffer and lost by the next scroll.
static void testWrapAtBufferEnd(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    static const char Message[] = "This message confirms that the trace command does the proper line wrapping.";
    static const char Wrapped[] = "command does the proper line wrapping.";

    const s32 row = fillToBufferEnd(host, Message);

    // The wrapped line is the row above the prompt, its first letter intact.
    const char* line = host->console->text + (row - 1) * ConsoleRow;
    assert(memcmp(line, Wrapped, sizeof Wrapped - 1) == 0);

    hostFree(host);
    puts("wrap at buffer end ok");
}

// Types a command, and presses ENTER.
static void enterCommand(Host* host, const char* command)
{
    tic_sys_clipboard_set(command);
    pressKey(host, tic_key_v, tic_key_ctrl);
    hostTick(host);
    pressKey(host, tic_key_return, 0);
    hostTick(host);
    pressKey(host, 0, 0);
    hostTick(host);
}

static const char* recall(Host* host, tic_key key)
{
    pressKey(host, key, 0);
    hostTick(host);
    pressKey(host, 0, 0);
    hostTick(host);

    return host->console->input.text;
}

// The commands typed are there in the next run, all but one with a password.
static void testHistoryKept(void)
{
    char root[] = "/tmp/tic80-history-XXXXXX";
    assert(mkdtemp(root));

    Host* host = hostNewAt(root, NULL);
    tic_fs_makedir(host->fs, TIC_LOCAL);
    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    enterCommand(host, "nothing one");
    enterCommand(host, "nothing https://name:secret@site/cart");
    enterCommand(host, "nothing https://site/@two");
    enterCommand(host, "nothing https://site/@two");

    // In the same run, the one with the password is there too.
    assert(strcmp(recall(host, tic_key_up), "nothing https://site/@two") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing https://name:secret@site/cart") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing one") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing one") == 0);
    assert(strcmp(recall(host, tic_key_down), "nothing https://name:secret@site/cart") == 0);
    assert(strcmp(recall(host, tic_key_down), "nothing https://site/@two") == 0);
    assert(strcmp(recall(host, tic_key_down), "") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing https://site/@two") == 0);

    hostFree(host);

    host = hostNewAt(root, NULL);
    hostTick(host);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    assert(strcmp(recall(host, tic_key_up), "nothing https://site/@two") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing one") == 0);
    assert(strcmp(recall(host, tic_key_up), "nothing one") == 0);

    // The oldest go when there are too many.
    for(s32 i = 0; i < 120; i++)
    {
        char command[32];
        snprintf(command, sizeof command, "nothing %i", i);
        enterCommand(host, command);
    }

    assert(host->console->history.lines.count == 100);
    assert(strcmp(host->console->history.lines.items[0], "nothing 20") == 0);

    remove(tic_fs_pathroot(host->fs, TIC_LOCAL "history.txt"));
    tic_fs_deldir(host->fs, TIC_LOCAL);
    tic_fs_deldir(host->fs, "");

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("history kept ok");
}

// A cart the host opened for this start stays, and the console says its name.
static void testOpened(void)
{
    Host* host = hostNew(NULL);

    snprintf(host->console->opened, sizeof host->console->opened, "%s", "last.tico");
    strcpy(host->tic->cart.code.data, "-- mine");

    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_NONE);
    assert(strcmp(host->tic->cart.code.data, "-- mine") == 0);
    assert(said(host, "cart last.tico loaded"));

    hostFree(host);

    puts("opened cart ok");
}

// On the buffer's last row the prompt has room for one line: a recalled
// command longer than that must be cut, not copied past the buffer.
static void testHistoryAtBufferEnd(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    static char command[200];
    memset(command, 'a', sizeof command - 1);

    // Type and run it: the console keeps it in its history.
    tic_sys_clipboard_set(command);
    pressKey(host, tic_key_v, tic_key_ctrl);
    hostTick(host);
    pressKey(host, tic_key_return, 0);
    hostTick(host);

    fillToBufferEnd(host, "fill the console buffer to its last row");

    // Recall it: the prompt has ConsoleRow - 1 cells left, less the terminator.
    pressKey(host, tic_key_up, 0);
    hostTick(host);

    assert(host->console->input.pos <= ConsoleRow - 2);
    assert(memcmp(host->console->input.text, command, host->console->input.pos) == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("history at buffer end ok");
}

// The prompt at the buffer's last row holds one line: a paste that would push
// the input's end past the buffer is refused, not written out of bounds.
static void testPasteAtBufferEnd(void)
{
    Host* host = hostNew(NULL);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    fillToBufferEnd(host, "fill the console buffer to its last row");

    static char line[ConsoleRow - 1];
    memset(line, 'b', sizeof line - 1);

    tic_sys_clipboard_set(line);
    pressKey(host, tic_key_v, tic_key_ctrl);
    hostTick(host);

    assert(host->console->input.pos == ConsoleRow - 2);
    assert(host->console->input.text[ConsoleRow - 2] == '\0');

    // One cell into the line, a paste would move the terminator past the buffer.
    pressKey(host, tic_key_left, 0);
    hostTick(host);

    tic_sys_clipboard_set("x");
    pressKey(host, tic_key_v, tic_key_ctrl);
    hostTick(host);

    assert(host->console->input.pos == ConsoleRow - 3);
    assert(host->console->input.text[ConsoleRow - 2] == '\0');

    free(Clipboard);
    Clipboard = NULL;
    hostFree(host);

    puts("paste at buffer end ok");
}

static void testExportHelp(void)
{
    Host* host = hostNew("export help smoke.md");
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    hostTick(host);

    s32 size = 0;
    char* raw = fs_read(tic_fs_path(host->fs, "smoke.md"), &size);
    assert(raw);

    char* text = malloc(size + 1);
    memcpy(text, raw, size);
    text[size] = '\0';
    free(raw);

    s32 sections = 0, paragraphs = 0, refs = 0, tables = 0;

    for(const char* at = text; (at = strstr(at, "## Fill patterns")); at++)
        sections++;
    for(const char* at = text; (at = strstr(at, "The color may pack a fill pattern")); at++)
        paragraphs++;
    for(const char* at = text; (at = strstr(at, "see [Fill patterns](#fill-patterns)")); at++)
        refs++;
    for(const char* at = text; (at = strstr(at, "Ordered-dither masks by coverage:")); at++)
        tables++;

    assert(sections == 1);
    assert(paragraphs == 1);
    assert(refs == 12);
    assert(tables == 1);
    assert(strstr(text, "masks by coverage:\n\n| Coverage | Mask |"));
    assert(strstr(text, "| 1/16 | `0x0001` |"));
    assert(strstr(text, "| 15/16 | `0xEFFF` |"));
    assert(!strstr(text, "$FILL_PATTERNS$"));

    // The pages, with their code in fences that all close.
    for(s32 i = 0; i < HELP_PAGES; i++)
    {
        char title[TICNAME_MAX];
        snprintf(title, sizeof title, "\n### %s: %s\n\n", HelpPages[i].name, HelpPages[i].about);
        assert(strstr(text, title));
    }

    s32 fences = 0;
    for(const char* at = text; (at = strstr(at, "```\n")); at++)
        fences++;

    assert(fences && fences % 2 == 0);
    assert(strstr(text, "\n```\n-- @@@ file: enemy.lua\n```\n"));

    // The platform-only commands are in the document, after the table.
    const char* commands = strstr(text, "## Console commands");
    const char* note = strstr(text, "also have `add <file>`");
    const char* api = strstr(text, "## API functions");
    assert(commands && note && api && commands < note && note < api);

    free(text);
    tic_fs_delfile(host->fs, "smoke.md");

    hostFree(host);
}

// The console asks the current script where an error sits: this one places
// "line 8" and nothing else. A NULL hook is a language that cannot place them.
static s32 placedErrorLine(tic_mem* memory, const char* text)
{
    (void)memory;
    return strstr(text, "line 8") ? 8 : 0;
}

static const tic_script PlacedScript =
    {
        .id = 200,
        .name = "placed",
        .fileExtension = ".placed",
        .singleComment = "--",
        .errorLine = placedErrorLine,
};

static const tic_script UnplacedScript =
    {
        .id = 201,
        .name = "unplaced",
        .fileExtension = ".unplaced",
        .singleComment = "--",
};

// A pointer point in the console's own coordinates, as the studio ticks them.
static void mouseAt(Host* host, tic_point point, bool click)
{
    host->tic->ram->input.mouse.x = point.x + TIC80_OFFSET_LEFT;
    host->tic->ram->input.mouse.y = point.y + TIC80_OFFSET_TOP;
    host->mouse[tic_mouse_left].click = click;
    host->mouse[tic_mouse_left].start = point;
    host->mouse[tic_mouse_left].end = point;
}

// A placed error is a target: a click inside its block asks for the code
// editor at the line; a click outside, a drag and an unplaced error do not.
static void testErrorLink(void)
{
    Host* host = hostNew(NULL);

    tic_add_script(&PlacedScript);
    tic_add_script(&UnplacedScript);
    host->tic->cart.lang = PlacedScript.id;

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    // The first frame's demo load zeroes the cart, its language included: the
    // test's script is the one that answers the error.
    host->tic->cart.lang = PlacedScript.id;

    console_error(host->console, "line 8: boom");
    assert(host->console->errors.count == 1);
    assert(host->console->errors.line == 8);
    assert(console_error_line(host->console) == 8);

    ConsoleErrorLink link = host->console->errors.items[0];

    assert(link.line == 8);
    assert(link.size > 0);

    {
        s32 row = link.block / ConsoleRow;
        host->console->scroll.pos = row > 2 ? row - 2 : 0;

        tic_point inside =
            {
                (link.block % ConsoleRow) * TIC_FONT_WIDTH,
                (row - host->console->scroll.pos) * (TIC_FONT_HEIGHT + 1),
            };

        mouseAt(host, inside, true);
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_CODE);
        assert(ask.line == 8);
        hostAnswer(host, (ConsoleAnswer){0});

        // The whole block is the target, its last cell included.
        {
            s32 last = link.block + link.size - 1;
            s32 endRow = last / ConsoleRow;
            tic_point end =
                {
                    (last % ConsoleRow) * TIC_FONT_WIDTH,
                    (endRow - host->console->scroll.pos) * (TIC_FONT_HEIGHT + 1),
                };

            mouseAt(host, end, true);
            ask = hostTick(host);
            assert(ask.kind == CONSOLE_ASK_CODE);
            assert(ask.line == 8);
            hostAnswer(host, (ConsoleAnswer){0});
        }

        // A click outside the block asks nothing.
        mouseAt(host, (tic_point){0, 0}, true);
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_NONE);

        // A drag inside the block is a selection, not a click.
        host->mouse[tic_mouse_left].start = inside;
        host->mouse[tic_mouse_left].end = (tic_point){inside.x + 4, inside.y};
        host->mouse[tic_mouse_left].click = true;
        host->tic->ram->input.mouse.x = inside.x + 4 + TIC80_OFFSET_LEFT;
        host->tic->ram->input.mouse.y = inside.y + TIC80_OFFSET_TOP;
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_NONE);

        // A drag from inside to outside is a selection, not a click.
        host->mouse[tic_mouse_left].start = inside;
        host->mouse[tic_mouse_left].end = (tic_point){0, 0};
        host->mouse[tic_mouse_left].click = true;
        host->tic->ram->input.mouse.x = TIC80_OFFSET_LEFT;
        host->tic->ram->input.mouse.y = TIC80_OFFSET_TOP;
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_NONE);

        // A pending ask keeps the click away from the code editor.
        host->console->ask = (ConsoleAsk){.kind = CONSOLE_ASK_MENU};
        mouseAt(host, inside, true);
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_MENU);
        hostAnswer(host, (ConsoleAnswer){0});

        // An ask being served does too.
        host->console->waiting = true;
        mouseAt(host, inside, true);
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_NONE);
        host->console->waiting = false;

        // The menubar's pointer never jumps.
        host->view.pointerOwned = true;
        mouseAt(host, inside, true);
        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_NONE);
        host->view.pointerOwned = false;
    }

    // An error the binding cannot place clears the line and adds no link.
    console_error(host->console, "nothing here");
    assert(host->console->errors.count == 1);
    assert(host->console->errors.line == 0);
    assert(console_error_line(host->console) == 0);

    console_clear_errors(host->console);
    assert(host->console->errors.count == 0);

    hostFree(host);

    // A language without the hook offers no target at all.
    host = hostNew(NULL);
    host->tic->cart.lang = UnplacedScript.id;

    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});

    host->tic->cart.lang = UnplacedScript.id;

    console_error(host->console, "line 8: boom");
    assert(host->console->errors.count == 0);
    assert(console_error_line(host->console) == 0);

    mouseAt(host, (tic_point){10, 10}, true);
    ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);

    hostFree(host);
}

// The console's file commands over a fake filesystem: each operation is a
// scripted answer, held until the test pumps it (or answered inline).
typedef enum
{
    FakeList,
    FakeLoad,
    FakeStat,
    FakeDelete,
    FakeMkdir,
    FakeOpen,
    FakeSave,
} FakeKind;

typedef struct FakeOp
{
    struct FakeOp* next;
    FakeKind kind;
    char path[TICNAME_MAX];

    fs_list_item_cb onItem;
    fs_list_done_cb onListDone;
    fs_load_done_cb onLoadDone;
    fs_stat_done_cb onStatDone;
    fs_done_cb onDone;
    fs_save_done_cb onSaveDone;
    void* data;
} FakeOp;

static struct
{
    FakeOp* head;
    FakeOp* tail;
    s32 pending;
    bool inlineAnswers;

    fs_result result;
    fs_item item;
    char itemName[TICNAME_MAX];
    char loadName[TICNAME_MAX];
    const u8* bytes;
    s32 size;
    char stored[TICNAME_MAX];
    fs_item items[8];
    char names[8][TICNAME_MAX];
    s32 count;
    fs_usage usage;
    bool hasUsage;
} Fake;

static void fakeReset(void)
{
    assert(Fake.head == NULL);
    memset(&Fake, 0, sizeof Fake);
}

static void fakeList(fs_result result, const char* const* names, const bool* dirs, s32 count)
{
    Fake.result = result;
    Fake.count = count;

    for(s32 i = 0; i < count && i < (s32)COUNT_OF(Fake.items); i++)
    {
        snprintf(Fake.names[i], sizeof Fake.names[i], "%s", names[i]);
        Fake.items[i] = (fs_item){Fake.names[i], NULL, dirs[i], -1, 0, 0};
    }
}

static void fakeUsage(s32 count, s32 maxCount, s64 bytes, s64 maxBytes)
{
    Fake.hasUsage = true;
    Fake.usage = (fs_usage){true, count, maxCount, bytes, maxBytes};
}

static void fakeStatResult(fs_result result, const char* name, bool dir)
{
    Fake.result = result;
    snprintf(Fake.itemName, sizeof Fake.itemName, "%s", name);
    Fake.item = (fs_item){Fake.itemName, NULL, dir, -1, 0, 0};
}

static void fakeLoadResult(fs_result result, const char* name, const u8* bytes, s32 size)
{
    Fake.result = result;
    snprintf(Fake.loadName, sizeof Fake.loadName, "%s", name);
    Fake.bytes = bytes;
    Fake.size = size;
}

static void fakeDone(fs_result result)
{
    Fake.result = result;
}

static FakeOp* fakePush(FakeKind kind, const char* path, void* data)
{
    FakeOp* op = calloc(1, sizeof(FakeOp));
    assert(op);

    op->kind = kind;
    snprintf(op->path, sizeof op->path, "%s", path);
    op->data = data;

    if(Fake.tail)
        Fake.tail->next = op;
    else
        Fake.head = op;

    Fake.tail = op;
    Fake.pending++;

    return op;
}

static void fakeServe(FakeOp* op)
{
    fs_result result = Fake.result;

    switch(op->kind)
    {
        case FakeList:
            if(result.code == FS_OK)
                for(s32 i = 0; i < Fake.count; i++)
                    if(!op->onItem(&Fake.items[i], op->data))
                        break;

            op->onListDone(Fake.hasUsage ? &Fake.usage : NULL, result, op->data);
            break;

        case FakeLoad:
            op->onLoadDone(Fake.loadName, Fake.bytes, Fake.size, result, op->data);
            break;

        case FakeStat:
            op->onStatDone(result.code == FS_OK ? &Fake.item : NULL, result, op->data);
            break;

        case FakeDelete:
        case FakeMkdir:
        case FakeOpen:
            op->onDone(result, op->data);
            break;

        case FakeSave:
            op->onSaveDone(Fake.stored, result, op->data);
            break;
    }
}

static bool fakePump(void)
{
    FakeOp* op = Fake.head;

    if(!op)
        return false;

    Fake.head = op->next;

    if(!Fake.head)
        Fake.tail = NULL;

    Fake.pending--;
    fakeServe(op);

    free(op);
    return true;
}

static void fakeOpDone(FakeKind kind, void* data, fs_done_cb done)
{
    fakePush(kind, "", data)->onDone = done;

    if(Fake.inlineAnswers)
        fakePump();
}

static void fakeListOp(tic_fs* fs, const char* path, fs_list_item_cb onItem, fs_list_done_cb onDone, void* data)
{
    (void)fs;
    FakeOp* op = fakePush(FakeList, path, data);
    op->onItem = onItem;
    op->onListDone = onDone;

    if(Fake.inlineAnswers)
        fakePump();
}

static void fakeLoadOp(tic_fs* fs, const char* path, s32 token, fs_load_done_cb onDone, void* data)
{
    (void)fs;
    (void)token;
    fakePush(FakeLoad, path, data)->onLoadDone = onDone;

    if(Fake.inlineAnswers)
        fakePump();
}

static void fakeSaveOp(tic_fs* fs, const char* path, const void* bytes, s32 size, fs_save_done_cb onDone, void* data)
{
    (void)fs;
    (void)bytes;
    (void)size;
    fakePush(FakeSave, path, data)->onSaveDone = onDone;

    if(Fake.inlineAnswers)
        fakePump();
}

static void fakeDeleteOp(tic_fs* fs, const char* path, fs_done_cb onDone, void* data)
{
    (void)fs;
    fakeOpDone(FakeDelete, data, onDone);
    (void)path;
}

static void fakeStatOp(tic_fs* fs, const char* path, fs_stat_done_cb onDone, void* data)
{
    (void)fs;
    fakePush(FakeStat, path, data)->onStatDone = onDone;

    if(Fake.inlineAnswers)
        fakePump();
}

static void fakeMkdirOp(tic_fs* fs, const char* path, fs_done_cb onDone, void* data)
{
    (void)fs;
    fakeOpDone(FakeMkdir, data, onDone);
    (void)path;
}

static void fakeOpenOp(tic_fs* fs, const char* path, fs_done_cb onDone, void* data)
{
    (void)fs;
    fakeOpDone(FakeOpen, data, onDone);
    (void)path;
}

static void fakeCoverOp(tic_fs* fs, const char* path, s32 token, fs_cover_done_cb onDone, void* data)
{
    (void)fs;
    (void)path;
    (void)token;
    onDone(NULL, 0, (fs_result){FS_NOT_FOUND, "no cover"}, data);
}

static const fs_mount_ops FakeMount = {
    .list = fakeListOp,
    .load = fakeLoadOp,
    .save = fakeSaveOp,
    .delete = fakeDeleteOp,
    .stat = fakeStatOp,
    .mkdir = fakeMkdirOp,
    .openfolder = fakeOpenOp,
    .cover = fakeCoverOp,
};

static Host* fakeHost(const char* cmd, bool inlineAnswers)
{
    Host* host = hostNew(cmd);

    fakeReset();
    Fake.inlineAnswers = inlineAnswers;
    tic_fs_set_mount(host->fs, &FakeMount);

    return host;
}

// The first frame loads the language's demo cart and asks for its name.
static void firstFrame(Host* host)
{
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
}

// `dir` prints the items, the mount's optional usage line and the prompt, the
// same code path for a local or a remote listing.
static void testFakeDir(void)
{
    static const char* names[] = {"sub", "cart.tic"};
    static const bool dirs[] = {true, false};

    {
        Host* host = fakeHost("dir", false);
        firstFrame(host);

        hostTick(host);
        assert(Fake.pending == 1);

        fakeList((fs_result){FS_OK, NULL}, names, dirs, 2);
        fakeUsage(2, 10, 100, 1000);
        assert(fakePump());

        assert(said(host, "[sub]"));
        assert(said(host, "cart.tic"));
        assert(said(host, "2/10 carts, 100 bytes/1000 bytes"));
        assert(promptAtInput(host));

        hostFree(host);
    }

    {
        // A mount with no usage numbers leaves the line out.
        Host* host = fakeHost("dir", false);
        firstFrame(host);

        hostTick(host);
        fakeList((fs_result){FS_OK, NULL}, names, dirs, 2);
        assert(fakePump());

        assert(said(host, "[sub]"));
        assert(said(host, "cart.tic"));
        assert(!said(host, "carts,"));
        assert(promptAtInput(host));

        hostFree(host);
    }
}

static void testFakeCd(void)
{
    Host* host = fakeHost("cd sub & cd nope & cd cart.tic", false);
    firstFrame(host);

    hostTick(host);
    fakeStatResult((fs_result){FS_OK, NULL}, "sub", true);
    assert(fakePump());
    assert(said(host, "sub>"));

    hostTick(host);
    fakeStatResult((fs_result){FS_NOT_FOUND, "not found"}, "nope", false);
    assert(fakePump());
    assert(said(host, "not found"));

    hostTick(host);
    fakeStatResult((fs_result){FS_OK, NULL}, "cart.tic", false);
    assert(fakePump());
    assert(said(host, "not a folder"));

    hostFree(host);
}

// A refused delete shows the mount's message and changes nothing.
static void testFakeDelRefused(void)
{
    Host* host = fakeHost("del cart.tic", false);
    firstFrame(host);

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    fakeStatResult((fs_result){FS_OK, NULL}, "cart.tic", false);
    assert(fakePump());
    assert(Fake.pending == 1);

    fakeDone((fs_result){FS_DENIED, "access denied"});
    assert(fakePump());

    assert(said(host, "access denied"));
    assert(promptAtInput(host));

    hostFree(host);
}

static void testFakeMkdir(void)
{
    Host* host = fakeHost("mkdir sub & mkdir sub", false);
    firstFrame(host);

    hostTick(host);
    fakeDone((fs_result){FS_OK, NULL});
    assert(fakePump());
    assert(said(host, "created [sub] folder :)"));

    hostTick(host);
    fakeDone((fs_result){FS_IO, "the folder exists"});
    assert(fakePump());
    assert(said(host, "the folder exists"));

    hostFree(host);
}

static void testFakeFolder(void)
{
    Host* host = fakeHost("folder", false);
    firstFrame(host);

    hostTick(host);
    fakeDone((fs_result){FS_UNSUPPORTED, "not supported on the site"});
    assert(fakePump());

    assert(said(host, "Storage path:"));
    assert(said(host, "not supported on the site"));

    hostFree(host);
}

// One outstanding filesystem operation per command: the next command waits for
// the answer, and a pending save keeps a file command from starting.
static void testFakePending(void)
{
    static const char* names[] = {"cart.tic"};
    static const bool dirs[] = {false};

    {
        Host* host = fakeHost("dir & dir", false);
        firstFrame(host);

        hostTick(host);
        assert(Fake.pending == 1);

        hostTick(host); // the second dir must wait for the first answer
        assert(Fake.pending == 1);

        fakeList((fs_result){FS_OK, NULL}, names, dirs, 1);
        assert(fakePump());
        assert(Fake.pending == 0);

        hostTick(host); // the first command is done; the second starts
        assert(Fake.pending == 1);

        fakeList((fs_result){FS_OK, NULL}, names, dirs, 1);
        assert(fakePump());
        assert(Fake.pending == 0);

        hostFree(host);
    }

    {
        Host* host = fakeHost("save smoke & dir", false);
        firstFrame(host);

        // The save checks its target through the filesystem first.
        hostTick(host);
        assert(Fake.pending == 1);
        fakeStatResult((fs_result){FS_NOT_FOUND, "not found"}, "smoke", false);
        assert(fakePump());
        assert(Fake.pending == 1);
        fakeStatResult((fs_result){FS_NOT_FOUND, "not found"}, "smoke.tic", false);
        assert(fakePump());

        ConsoleAsk save = hostTick(host);
        assert(save.kind == CONSOLE_ASK_CART_SAVE);
        assert(strcmp(save.name, "smoke") == 0);

        hostTick(host); // the pending save refuses the dir
        assert(Fake.pending == 0);

        hostAnswer(host, (ConsoleAnswer){.result = {FS_OK, NULL}, .name = "smoke.tic"});

        hostTick(host); // the save answered; now the dir starts
        assert(Fake.pending == 1);
        fakeList((fs_result){FS_OK, NULL}, names, dirs, 1);
        assert(fakePump());

        hostFree(host);
    }
}

// A local mount answers inline: the command completes inside its own tick.
static void testFakeInline(void)
{
    static const char* names[] = {"cart.tic"};
    static const bool dirs[] = {false};

    Host* host = fakeHost("dir", true);
    firstFrame(host);

    fakeList((fs_result){FS_OK, NULL}, names, dirs, 1);
    hostTick(host);

    assert(Fake.pending == 0);
    assert(said(host, "cart.tic"));
    assert(promptAtInput(host));

    hostFree(host);
}

// A load answers through the one call and asks for the resolved name; a local
// mount answers inside the command's tick.
static void testFakeLoad(void)
{
    Host* host = fakeHost("load cart.tic", true);
    firstFrame(host);

    static tic_cartridge cart;
    memset(&cart, 0, sizeof cart);
    tic_tool_poke4(cart.bank0.tiles.data[0].data, 0, 0x7);

    u8 buffer[TIC_CART_SAVE_SIZE];
    s32 size = tic_cart_save(&cart, buffer);
    assert(size > 0);

    fakeLoadResult((fs_result){FS_OK, NULL}, "cart.tic", buffer, size);
    ConsoleAsk ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    assert(strcmp(ask.name, "cart.tic") == 0);
    hostAnswer(host, (ConsoleAnswer){.name = "cart.tic"});

    assert(said(host, "cart cart.tic loaded!"));
    assert(promptAtInput(host));

    hostFree(host);
}

// A session that ended points at signing in, whatever the command.
static void testFakeSession(void)
{
    Host* host = fakeHost("dir", false);
    firstFrame(host);

    hostTick(host);
    fakeList((fs_result){FS_SESSION, "the session ended"}, NULL, NULL, 0);
    assert(fakePump());

    assert(said(host, "the session ended, please sign in"));

    hostFree(host);
}

// ---- the shelf in the console ----

#define SHELF_START_JSON       "{\"device_code\":\"dev-code\",\"user_code\":\"ABCD-EFGH\",\"verification_uri\":\"https://dev.tic80.com/link\",\"expires_in\":600,\"interval\":1}"
#define SHELF_START_PROD_JSON  "{\"device_code\":\"dev-code\",\"user_code\":\"ABCD-EFGH\",\"verification_uri\":\"https://tic80.com/link\",\"expires_in\":600,\"interval\":1}"
#define SHELF_START_QUERY_JSON "{\"device_code\":\"dev-code\",\"user_code\":\"ABCD-EFGH\",\"verification_uri\":\"https://tic80.com/link?x=1\",\"expires_in\":600,\"interval\":1}"
#define SHELF_START_FIT_JSON   "{\"device_code\":\"dev-code\",\"user_code\":\"ABCDEF\",\"verification_uri\":\"https://tic80.com/link\",\"expires_in\":600,\"interval\":1}"
#define SHELF_START_EDGE_JSON  "{\"device_code\":\"dev-code\",\"user_code\":\"ABCDEFG\",\"verification_uri\":\"https://tic80.com/link\",\"expires_in\":600,\"interval\":1}"
#define SHELF_APPROVED_JSON    "{\"status\":\"approved\",\"token\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\",\"user\":\"member\"}"
#define SHELF_CARTS_JSON       "{\"carts\":[{\"key\":\"my-game\",\"title\":\"My Game\",\"author\":\"Me\",\"lang\":\"lua\",\"size\":123,\"created\":1,\"updated\":1794940745061}],\"count\":1,\"bytes\":123,\"max_count\":100,\"max_bytes\":33554432}"

static const char* consoleRoot(void)
{
    static char root[TICNAME_MAX];
    snprintf(root, sizeof root, "/tmp/tic80-console-XXXXXX");
    assert(mkdtemp(root));
    return root;
}

static void hostBoot(Host* host)
{
    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    hostAnswer(host, (ConsoleAnswer){.name = ""});
}

// The site's root listing a cd into the shelf asks for; the parser adds the
// shelf row to an empty answer.
static void answerSiteRoot(Host* host)
{
    for(s32 i = 0; i < 8 && !netCallback; i++)
        hostTick(host);

    assert(netCallback);
    assert(strcmp(netUrl, "/json?fn=dir&path=") == 0);

    answerNetDone("{\"folders\":[],\"files\":[]}", (s32)strlen("{\"folders\":[],\"files\":[]}"));
}

// The command that enters the site and then its shelf folder.
static void shelfCommand(char* command, s32 size, const char* rest)
{
    snprintf(command, size, "cd /%s & cd shelf & %s", TIC_HOST, rest);
}

// The first frame of a session: the launch asks for the cart's name.
static void hostFreeEx(Host* host)
{
    tic_fs_deldir(host->fs, "");
    hostFree(host);
}

// A prompt printed before the browser moved the working directory is refreshed
// when the console comes back.
static void testPromptRefresh(void)
{
    Host* host = hostNewAt(consoleRoot(), "cd /" TIC_HOST);
    hostBoot(host);

    for(s32 i = 0; i < 8 && !said(host, TIC_HOST ">"); i++)
        hostTick(host);

    assert(said(host, TIC_HOST ">"));

    tic_fs_changedir(host->fs, TIC_SHELF_DIR);
    console_refresh(host->console);
    assert(said(host, TIC_HOST "/" TIC_SHELF_DIR ">"));

    hostFree(host);
    puts("prompt refresh ok");
}

static void onPairingNoop(account_pairing_state state, const char* text, void* data)
{
    (void)state;
    (void)text;
    (void)data;
}

// signIn pairs through the fake transport before any command runs.
static void signIn(Host* host)
{
    assert(tic_account_login(host->account, onPairingNoop, NULL));
    assert(requestHeld());
    answerRequest(201, SHELF_START_JSON);

    tic_account_update(host->account, 1000);
    assert(requestHeld());
    answerRequest(200, SHELF_APPROVED_JSON);

    assert(tic_account_signedin(host->account));
}

// The link the console recorded is the one drawn, and it is under the cursor.
static void assertLoginLink(Host* host, const char* url)
{
    s32 length = (s32)strlen(url);

    assert(host->console->login.urlSize == length);
    assert(host->console->login.urlBlock >= 0);
    assert(memcmp(host->console->text + host->console->login.urlBlock, url, length) == 0);
    assert(said(host, url));
    assert(!said(host, "enter the code"));
}

// The login command prints the link with the code in it, polls, and reports
// the member.
static void testShelfLogin(void)
{
    Host* host = hostNewAt(consoleRoot(), "login");
    hostBoot(host);

    hostTick(host);
    assert(requestHeld());
    assert(requestMethod == net_method_post);
    assert(strcmp(requestUrl, "/api/v1/client/device") == 0);

    answerRequest(201, SHELF_START_JSON);
    assertLoginLink(host, "https://dev.tic80.com/link?code=ABCD-EFGH");
    assert(said(host, "ESC to cancel"));

    for(s32 i = 0; i < 120 && !requestHeld(); i++)
        hostTick(host);

    assert(requestHeld());
    assert(strcmp(requestUrl, "/api/v1/client/device/dev-code") == 0);

    answerRequest(200, SHELF_APPROVED_JSON);
    assert(said(host, "signed in as"));
    assert(said(host, "member"));

    hostFreeEx(host);
    puts("console shelf login ok");
}

// A link that does not fit after "open" moves to its own line, and a link that
// already has a query takes the code with `&`; the recorded block starts where
// the link is drawn.
static void testShelfLoginLinks(void)
{
    static const struct
    {
        const char* start;
        const char* url;
    } Cases[] = {
        {SHELF_START_FIT_JSON, "https://tic80.com/link?code=ABCDEF"},          // 34: after the space
        {SHELF_START_EDGE_JSON, "https://tic80.com/link?code=ABCDEFG"},        // 35: its own line
        {SHELF_START_PROD_JSON, "https://tic80.com/link?code=ABCD-EFGH"},      // 37: its own line
        {SHELF_START_QUERY_JSON, "https://tic80.com/link?x=1&code=ABCD-EFGH"}, // an existing query
    };

    for(s32 i = 0; i < COUNT_OF(Cases); i++)
    {
        Host* host = hostNewAt(consoleRoot(), "login");
        hostBoot(host);

        hostTick(host);
        assert(requestHeld());
        answerRequest(201, Cases[i].start);
        assertLoginLink(host, Cases[i].url);

        tic_account_cancel_login(host->account);
        hostFreeEx(host);
    }

    puts("console shelf links ok");
}

static void testShelfLoginDenied(void)
{
    Host* host = hostNewAt(consoleRoot(), "login");
    hostBoot(host);

    hostTick(host);
    answerRequest(201, SHELF_START_JSON);

    for(s32 i = 0; i < 120 && !requestHeld(); i++)
        hostTick(host);

    answerRequest(200, "{\"status\":\"denied\"}");
    assert(said(host, "the pairing was denied"));
    assert(!tic_account_signedin(host->account));

    hostFreeEx(host);
    puts("console shelf denied ok");
}

static void testShelfLogout(void)
{
    Host* host = hostNewAt(consoleRoot(), "logout");
    signIn(host);

    hostBoot(host);
    hostTick(host);

    assert(requestHeld());
    assert(requestMethod == net_method_delete);
    assert(strcmp(requestUrl, "/api/v1/client/token") == 0);
    assert(strncmp(requestAuthorization, "Bearer ", 7) == 0);
    assert(said(host, "signed out"));
    assert(!tic_account_signedin(host->account));

    answerRequest(200, "{\"ok\":true}");
    hostFreeEx(host);
    puts("console shelf logout ok");
}

// The listing shows the keys with the cart extension and the server's usage.
// The demo hint belongs to a local folder; the shelf does not take the command.
static void testDemoHint(void)
{
    {
        Host* host = hostNewAt(consoleRoot(), "mkdir empty & cd empty & dir");
        hostBoot(host);

        for(s32 i = 0; i < 8 && !said(host, "use DEMO"); i++)
            hostTick(host);

        assert(said(host, "use DEMO"));
        hostFreeEx(host);
    }

    {
        char command[TICNAME_MAX];
        shelfCommand(command, sizeof command, "dir");

        Host* host = hostNewAt(consoleRoot(), command);
        signIn(host);
        hostBoot(host);
        answerSiteRoot(host);

        for(s32 i = 0; i < 8 && !requestHeld(); i++)
            hostTick(host);

        assert(requestHeld());
        answerRequest(200, "{\"carts\":[],\"count\":0,\"bytes\":0,\"max_count\":100,\"max_bytes\":33554432}");

        assert(said(host, "0/100 carts"));
        assert(!said(host, "use DEMO"));

        hostFreeEx(host);
    }

    puts("demo hint ok");
}

static void testShelfDir(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "dir");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    for(s32 i = 0; i < 8 && !requestHeld(); i++)
        hostTick(host);

    assert(requestHeld());
    assert(requestMethod == net_method_get);
    assert(strcmp(requestUrl, "/api/v1/client/shelf") == 0);
    assert(strcmp(requestAuthorization, "Bearer 0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef") == 0);

    answerRequest(200, SHELF_CARTS_JSON);

    assert(said(host, "my-game.tico"));
    assert(!said(host, "My Game"));
    assert(said(host, "1/100 carts"));
    assert(said(host, "123 bytes/32 MB"));

    hostFreeEx(host);
    puts("console shelf dir ok");
}

// The filesystem root lists the site only; the site's root names the mount
// [shelf] signed in and signed out alike.
static void testShelfRootListing(void)
{
    char site[TICNAME_MAX + 3];
    snprintf(site, sizeof site, "[%s]", TIC_HOST);

    for(s32 account = 0; account < 2; account++)
    {
        Host* host = hostNewAt(consoleRoot(), "dir");

        if(account)
            signIn(host);

        hostBoot(host);
        hostTick(host);

        assert(said(host, site));
        assert(!said(host, "[shelf]"));

        hostFreeEx(host);
    }

    for(s32 account = 0; account < 2; account++)
    {
        char command[TICNAME_MAX + 16];
        snprintf(command, sizeof command, "cd /%s & dir", TIC_HOST);

        Host* host = hostNewAt(consoleRoot(), command);

        if(account)
            signIn(host);

        hostBoot(host);
        answerSiteRoot(host);

        assert(said(host, "[shelf]"));

        hostFreeEx(host);
    }

    puts("console shelf root ok");
}

// Signed out, the site's root lists the shelf and the mount can be entered;
// its listing answers the sign-in hint.
static void testShelfRootSignedOut(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "dir");

    Host* host = hostNewAt(consoleRoot(), command);
    hostBoot(host);
    answerSiteRoot(host);

    for(s32 i = 0; i < 8 && !said(host, "the shelf is not signed in"); i++)
        hostTick(host);

    assert(said(host, "the shelf is not signed in"));
    assert(said(host, "login"));
    assert(!requestHeld());

    char dir[TICNAME_MAX];
    tic_fs_dir(host->fs, dir);
    assert(strcmp(dir, TIC_HOST "/" TIC_SHELF_DIR) == 0);

    hostFreeEx(host);
    puts("console shelf signed out ok");
}

static void testShelfDelete(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "del my-game");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    ConsoleAsk ask = {0};

    for(s32 i = 0; i < 8 && ask.kind == CONSOLE_ASK_NONE; i++)
        ask = hostTick(host); // del asks for confirmation

    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    for(s32 i = 0; i < 8 && !requestHeld(); i++)
        hostTick(host);

    assert(requestHeld());
    assert(requestMethod == net_method_delete);
    assert(strcmp(requestUrl, "/api/v1/client/shelf/my-game") == 0);

    answerRequest(200, "{\"count\":0,\"bytes\":0,\"max_count\":100,\"max_bytes\":33554432}");

    assert(said(host, "deleted"));
    assert(said(host, "0/100 carts"));

    hostFreeEx(host);
    puts("console shelf delete ok");
}

static void testShelfLoad(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "load my-game.tic");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    for(s32 i = 0; i < 8 && !requestHeld(); i++)
        hostTick(host);

    assert(requestHeld());
    assert(requestMethod == net_method_get);
    assert(strcmp(requestUrl, "/api/v1/client/shelf/my-game/cart.tic") == 0);

    u8 buffer[TIC_CART_SAVE_SIZE];
    s32 size = tic_cart_save(&host->tic->cart, buffer);
    assert(size > 0);
    answerRequestBytes(200, buffer, size);

    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_CART_LOADED);
    assert(strcmp(ask.name, "my-game.tico") == 0);

    hostFreeEx(host);
    puts("console shelf load ok");
}

static void testShelfLoadMissing(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "load gone");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    for(s32 i = 0; i < 8 && !requestHeld(); i++)
        hostTick(host);

    // The bare name is asked for as the .tico, then as the .tic.
    answerRequest(404, "{\"error\":\"No such cart.\"}");
    assert(requestHeld() && !said(host, "No such cart."));
    answerRequest(404, "{\"error\":\"No such cart.\"}");
    assert(said(host, "No such cart."));

    hostFreeEx(host);
    puts("console shelf load missing ok");
}

// The save ask is the host's, and it stays pending until the answer comes.
static void testShelfSave(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "save my-cart & dir");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    ConsoleAsk ask = {0};

    for(s32 i = 0; i < 8 && ask.kind == CONSOLE_ASK_NONE; i++)
        ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CART_SAVE);
    assert(ask.name && strcmp(ask.name, "my-cart") == 0);

    // The queued dir waits for the save's answer.
    hostTick(host);
    assert(!requestHeld());

    hostAnswer(host, (ConsoleAnswer){
                         .result = {FS_OK, "created on the shelf, 1/100 carts, 123 bytes/32 MB"},
                         .name = "my-cart",
                     });

    assert(said(host, "cart my-cart saved!"));
    assert(said(host, "created on the shelf"));
    assert(said(host, "1/100 carts"));

    hostFreeEx(host);
    puts("console shelf save ok");
}

// A 401 ends the session and the next listing points at login.
static void testShelfDirErrors(void)
{
    char command[TICNAME_MAX];
    shelfCommand(command, sizeof command, "dir");

    Host* host = hostNewAt(consoleRoot(), command);
    signIn(host);

    hostBoot(host);
    answerSiteRoot(host);

    for(s32 i = 0; i < 8 && !requestHeld(); i++)
        hostTick(host);

    answerRequest(401, "{\"error\":\"invalid or expired token\"}");

    assert(said(host, "the session ended, please sign in"));
    assert(!tic_account_signedin(host->account));

    hostFreeEx(host);
    puts("console shelf 401 ok");
}

// A missing file on the site keeps the stat's answer, as before: the delete
// never runs and its refusal does not replace the message.
static void testDelMissingSite(void)
{
    Host* host = hostNewAt(consoleRoot(), "del missing");
    tic_fs_changedir(host->fs, TIC_HOST);

    hostBoot(host);

    ConsoleAsk ask = {0};

    for(s32 i = 0; i < 4 && ask.kind == CONSOLE_ASK_NONE; i++)
        ask = hostTick(host);

    assert(ask.kind == CONSOLE_ASK_CONFIRM);
    hostAnswer(host, (ConsoleAnswer){.yes = true});

    for(s32 i = 0; i < 4 && !netCallback; i++)
        hostTick(host);

    assert(netCallback);
    answerNetDone("{\"folders\":[],\"files\":[]}", (s32)strlen("{\"folders\":[],\"files\":[]}"));

    assert(said(host, "not found"));
    assert(!said(host, "access denied"));

    hostFreeEx(host);
    puts("console del missing ok");
}

// The site enters by its absolute name too, from the root and with the
// account's state playing no part.
static void testSiteAbsoluteCd(void)
{
    char command[TICNAME_MAX + 8];
    snprintf(command, sizeof command, "cd /%s & dir", TIC_HOST);

    for(s32 account = 0; account < 2; account++)
    {
        Host* host = hostNewAt(consoleRoot(), command);

        if(account)
            signIn(host);

        hostBoot(host);

        for(s32 i = 0; i < 8 && !netCallback; i++)
            hostTick(host);

        char dir[TICNAME_MAX];
        tic_fs_dir(host->fs, dir);
        assert(strcmp(dir, TIC_HOST) == 0);
        assert(netCallback);
        assert(strcmp(netUrl, "/json?fn=dir&path=") == 0);

        answerNetDone("{\"folders\":[],\"files\":[]}", (s32)strlen("{\"folders\":[],\"files\":[]}"));

        hostFreeEx(host);
    }

    puts("console site absolute cd ok");
}

// A file listing longer than one screen is not cut off by the tab-complete
// buffer: every name reaches the hint.
static void testTabCompleteLongList(void)
{
    enum
    {
        Files = 80
    };

    Host* host = hostNewAt(consoleRoot(), NULL);
    hostBoot(host);

    char names[Files][TICNAME_MAX];
    static const u8 Data = 0;

    for(s32 i = 0; i < Files; i++)
    {
        snprintf(names[i], sizeof names[i], "tabtest%02d.tic", i);

        bool saved = false;
        tic_fs_save(host->fs, names[i], &Data, 1, onSaved, &saved);
        assert(saved);
    }

    tic_sys_clipboard_set("load ");
    pressKey(host, tic_key_v, tic_key_ctrl);
    ConsoleAsk ask = hostTick(host);
    assert(ask.kind == CONSOLE_ASK_NONE);

    pressKey(host, tic_key_tab, 0);
    hostTick(host);

    // The first Tab inserts the shared prefix; the second lists the options.
    pressKey(host, tic_key_tab, 0);
    hostTick(host);

    for(s32 i = 0; i < Files; i++)
        assert(said(host, names[i]));

    free(Clipboard);
    Clipboard = NULL;

    hostFreeEx(host);
}

// The git command goes to the host as it was typed, once its words are right:
// the screen is the host's. The space TAB leaves is not part of a name.
static void testGit(void)
{
    static const struct
    {
        const char* typed;
        const char* asked; // NULL when the console says no
    } Cases[] =
        {
            {"git", ""},
            {"git pull", "pull"},
            {"git pull ", "pull"},
            {"git push", "push"},
            {"git commit x = y, twice", "commit x = y, twice"},
            {"git clone https://a.b/c?d=e", "clone https://a.b/c?d=e"},
            {"git branch", "branch"},
            {"git branch a boss", "branch a boss"},
            {"git switch main ", "switch main"},
            {"git merge boss", "merge boss"},
            {"git pull now", NULL},
            {"git commit", NULL},
            {"git clone", NULL},
            {"git clone a b", NULL},
            {"git switch", NULL},
            {"git switch a b", NULL},
            {"git merge", NULL},
            {"git stash", NULL},
        };

    for(s32 i = 0; i < COUNT_OF(Cases); i++)
    {
        Host* host = hostNew(Cases[i].typed);
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        ask = hostTick(host);

        if(Cases[i].asked)
        {
            assert(ask.kind == CONSOLE_ASK_GIT && strcmp(ask.name, Cases[i].asked) == 0);
            hostAnswer(host, (ConsoleAnswer){0});
        }
        else
            assert(ask.kind == CONSOLE_ASK_NONE && said(host, "invalid parameters") && said(host, "switch <name>"));

        assert(!console_active(host->console) || promptAtInput(host));
        hostFree(host);
    }

    // a word TAB ended
    Host* host = hostNewAt(consoleRoot(), NULL);
    hostBoot(host);

    tic_sys_clipboard_set("git sw");
    pressKey(host, tic_key_v, tic_key_ctrl);
    hostTick(host);
    pressKey(host, tic_key_tab, 0);
    hostTick(host);
    assert(strcmp(host->console->input.text, "git switch ") == 0);

    free(Clipboard);
    Clipboard = NULL;
    hostFreeEx(host);
}

static void testWikiCommand(void)
{
    static const struct
    {
        const char* typed;
        const char* asked;
    } Cases[] = {{"wiki", ""}, {"wiki files in a cart", "files in a cart"}, {"wiki spr ", "spr"}};

    for(s32 i = 0; i < COUNT_OF(Cases); i++)
    {
        Host* host = hostNew(Cases[i].typed);
        ConsoleAsk ask = hostTick(host);

        assert(ask.kind == CONSOLE_ASK_CART_LOADED);
        hostAnswer(host, (ConsoleAnswer){.name = ""});

        ask = hostTick(host);
        assert(ask.kind == CONSOLE_ASK_WIKI && strcmp(ask.name, Cases[i].asked) == 0);
        hostAnswer(host, (ConsoleAnswer){0});
        hostFree(host);
    }

    // the page of the reference, whose cells keep their lists
    char* text = console_reference();
    assert(strstr(text, "\n| `spr(") && strstr(text, "<br>- 0 = No Flip"));
    free(text);
}

#if defined(TIC_MODULE_EXT)
// Shared builds register their languages at run time; the menu sorts by name
// and the default is the lowest id (Lua).
static void testScriptOrder(void)
{
    static const tic_script Early = {.id = 250, .name = "aaa"};
    tic_add_script(&Early);

    const tic_script** scripts = tic_scripts();
    const tic_script* fallback = scripts[0];

    assert(strcmp(fallback->name, "aaa") == 0);

    for(s32 i = 1; scripts[i]; i++)
    {
        assert(strcmp(scripts[i - 1]->name, scripts[i]->name) < 0);

        if(scripts[i]->id < fallback->id)
            fallback = scripts[i];
    }

#if defined(TIC_BUILD_WITH_LUA)
    assert(strcmp(fallback->name, "lua") == 0);
#endif
}
#endif

// What GitHub says of the newest version, in the order it says it: the first
// date is the version's, the later ones are its files'.
static const char* releaseJson(const char* tag, const char* time)
{
    static char json[1024];

    snprintf(json, sizeof json,
             "[\n  {\n    \"url\": \"https://api.github.com/1\",\n    \"author\": {\"login\": \"bot[x]\"},\n"
             "    \"tag_name\": \"%s\",\n    \"prerelease\": true,\n    \"created_at\": \"%s\",\n"
             "    \"assets\": [{\"name\": \"a.zip\", \"created_at\": \"2999-01-01T00:00:00Z\"}],\n"
             "    \"body\": \"- new {x} ]\"\n  }\n]\n",
             tag, time);

    return json;
}

// GitHub's order for versions of one day: by the commit in the name, so the
// newest can come after an older one.
static const char* unorderedJson(void)
{
    return "[{\"tag_name\": \"ticotico-2999.12.31-9084830\", \"created_at\": \"2999-12-31T12:24:57Z\", \"assets\": []},"
           "{\"tag_name\": \"ticotico-2999.12.31-8ff60bc\", \"created_at\": \"2999-12-31T12:57:32Z\", \"assets\": []},"
           "{\"tag_name\": \"ticotico-2999.12.31-8072886\", \"created_at\": \"2999-12-31T10:35:12Z\", \"assets\": []}]";
}

static void clickText(Host* host, s32 offset)
{
    tic_point point =
        {
            offset % ConsoleRow * TIC_FONT_WIDTH,
            offset / ConsoleRow * (TIC_FONT_HEIGHT + 1),
        };

    mouseAt(host, point, true);
    hostTick(host);
}

// A console that asked for the newest version and got this answer.
static Host* hostRelease(const char* json)
{
    Host* host = hostNew(NULL);
    host->config.checkNewVersion = true;

    hostBoot(host);
    assert(strcmp(netUrl, TIC_RELEASES_API) == 0);
    answerNetDone(json, (s32)strlen(json));

    return host;
}

// A newer version is told once, under the banner, and a click on it opens the
// page; this build's own version, an older one and a tag that is not
// Ticotico's say nothing.
static void testNewVersion(void)
{
    static const char Tag[] = "ticotico-2999.12.31-0a1b2c3";
    static const char Time[] = "2999-12-31T10:00:00Z";
    static const char Notice[] = " new version 2999.12.31 (0a1b2c3)";

    {
        Host* host = hostRelease(releaseJson(Tag, Time));

        const s32 offset = found(host, Notice);
        assert(offset == 4 * ConsoleRow);
        assert(said(host, TIC_COPYRIGHT) && said(host, "hello!"));

        openedUrl[0] = '\0';
        clickText(host, offset + 1);
        assert(openedUrl[0] == '\0');

        clickText(host, offset + 14);
        assert(strcmp(openedUrl, TIC_RELEASES) == 0);

        // cleared from the screen, its place opens nothing
        openedUrl[0] = '\0';
        memset(host->console->text, 0, ConsoleSpan);
        clickText(host, offset + 14);
        assert(openedUrl[0] == '\0');

        hostFree(host);
    }

    {
        Host* host = hostRelease(unorderedJson());
        assert(said(host, " new version 2999.12.31 (8ff60bc)"));
        hostFree(host);
    }

    static const struct
    {
        const char* tag;
        const char* time;
    } Quiet[] =
        {
            {"ticotico-2999.12.31-0a1b2c3", TIC_VERSION_TIME},
            {"ticotico-2020.01.01-0a1b2c3", "2020-01-01T10:00:00Z"},
            {"v9.9.9", "2999-12-31T10:00:00Z"},
            {"ticotico-latest", "2999-12-31T10:00:00Z"},
        };

    for(s32 i = 0; i < COUNT_OF(Quiet); i++)
    {
        Host* host = hostRelease(releaseJson(Quiet[i].tag, Quiet[i].time));
        assert(!said(host, "new version"));
        hostFree(host);
    }

    static const char* const Broken[] = {"", "[]", "[{", "{\"message\":\"rate limit\"}", "}{"};

    for(s32 i = 0; i < COUNT_OF(Broken); i++)
    {
        Host* host = hostRelease(Broken[i]);
        assert(!said(host, "new version"));
        hostFree(host);
    }
}

int main(void)
{
#if defined(TIC80_PRO)
    testExportHtmlPageRetry();
    testExportHtmlStubRetry();
#else
    testMoves();
    testNewVersion();
    testConfirmNo();
    testLoad();
    testLoadBareName();
    testConvert();
    testConvertAll();
    testProject();
    testBackup();
    testCommandFailure();
    testLoadSection();
    testImportScreenErrors();
    testImportScreenData();
    testSave();
    testConfigDefault();
    testExportNative();
    testExportNotPlayer();
    testExportHtml();
#if defined(TIC_BUILD_WITH_RHAI)
    testExportHtmlRhai();
#endif
    testExportOverCart();
    testExportOverLoadedCart();
    testExportBareNameOverLoadedCart();
    testExportProgress();
    testExportError();
    testExportRetry();
    testReplay();
    testRunCountsOnAnswer();
    testExport(true);
    testExport(false);
    testHelpAlias();
    testHelpFill();
    testHelpPages();
    testNews();
    testTypescriptPackage();
    testInstall();
    testHelpRam();
    testHelpRamCopy();
    testSelectionRowBreak();
    testUtf8Input();
    testPasteControls();
    testCellLine();
    testCellBoxJunction();
    testMiddlePaste();
    testWrapAtBufferEnd();
    testHistoryAtBufferEnd();
    testHistoryKept();
    testOpened();
    testPasteAtBufferEnd();
    testExportHelp();
    testErrorLink();
    testShelfLogin();
    testShelfLoginLinks();
    testShelfLoginDenied();
    testShelfLogout();
    testShelfDir();
    testShelfRootListing();
    testShelfRootSignedOut();
    testShelfDelete();
    testShelfLoad();
    testShelfLoadMissing();
    testShelfSave();
    testShelfDirErrors();
    testDelMissingSite();
    testSiteAbsoluteCd();
    testPromptRefresh();
    testDemoHint();
    testFakeDir();
    testFakeCd();
    testFakeDelRefused();
    testFakeMkdir();
    testFakeFolder();
    testFakePending();
    testFakeInline();
    testFakeLoad();
    testFakeSession();
    testTabCompleteLongList();
    testGit();
    testWikiCommand();
#if defined(TIC_MODULE_EXT)
    testScriptOrder();
#endif

    puts("moves ok / confirm ok / load ok / save ok / config ok / export ok / replay ok / run / help fill / help ram / error link / fs / git ok");
#endif

    return 0;
}
