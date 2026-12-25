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

#include "lsp.h"

#include <string.h>

#if defined(TIC_LSP)

#include "api.h"
#include "threads.h"

#define JSMN_STATIC
#include <jsmn.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char** environ;
#endif

// --- Where the server is ------------------------------------------------------

static bool fileExists(const char* path)
{
    FILE* file = fopen(path, "rb");

    if(!file)
        return false;

    fclose(file);
    return true;
}

static void copyText(char* to, size_t size, const char* from)
{
    size_t length = strlen(from);

    if(length >= size)
        length = size - 1;

    memcpy(to, from, length);
    to[length] = 0;
}

bool lsp_find(const char* folder, char* out, s32 size)
{
    out[0] = 0;

#if defined(_WIN32)
    static const char Program[] = "lua-language-server.exe";
    static const char PathSeparator = ';';
#else
    static const char Program[] = "lua-language-server";
    static const char PathSeparator = ':';
#endif

    const char* named = getenv("TIC80_LUALS");

    if(named && *named)
    {
        copyText(out, (size_t)size, named);
        return fileExists(named);
    }

    char path[TYPECK_PATH];

    if(folder && *folder)
    {
        const size_t length = strlen(folder);
        snprintf(path, sizeof path, "%s%sluals/bin/%s", folder, folder[length - 1] == '/' || folder[length - 1] == '\\' ? "" : "/", Program);

        if(fileExists(path))
        {
            copyText(out, (size_t)size, path);
            return true;
        }
    }

    // the program of that name on the PATH
    const char* dirs = getenv("PATH");

    while(dirs && *dirs)
    {
        const char* end = strchr(dirs, PathSeparator);
        const size_t length = end ? (size_t)(end - dirs) : strlen(dirs);

        if(length && length < sizeof path - sizeof Program - 2)
        {
            memcpy(path, dirs, length);
            snprintf(path + length, sizeof path - length, "/%s", Program);

            if(fileExists(path))
            {
                copyText(out, (size_t)size, path);
                return true;
            }
        }

        dirs = end ? end + 1 : NULL;
    }

    copyText(out, (size_t)size, Program);
    return false;
}

// --- The client ---------------------------------------------------------------

enum
{
    LspProblemsPerFile = TYPECK_PROBLEMS,

    // file:///tic80/, a number and a name with every byte escaped
    LspUri = 32 + 3 * TYPECK_FILE,
};

typedef struct
{
    bool used;
    u32 cart; // the one it is a file of
    char name[TYPECK_FILE];
    char uri[LspUri];
    s32 version;
    char* text; // what the server has; the writer's alone
    s32 count;
    TypeckProblem problems[LspProblemsPerFile];

    // the ones that say a name is not used: shown when the cart asks for them.
    // The server does not say again what it has said, so they are kept.
    bool unused[LspProblemsPerFile];

} Doc;

typedef struct
{
    char* name;
    char* text;

} Held;

struct Lsp
{
    char program[TYPECK_PATH];
    char arg[TYPECK_PATH];
    char language[16];

    // the process and its pipes: made by the writer, which is the only one to
    // write to it, and read by the reader
#if defined(_WIN32)
    HANDLE process;
    HANDLE toServer;
    HANDLE fromServer;
#else
    pid_t pid;
    int toServer;
    int fromServer;
#endif
    bool spawned;

    Lock lock;
    Signal signal;
    Thread writer;
    Thread reader;
    bool started;
    bool readerStarted;

    // the rest is by `lock`
    bool running; // there is a process to end
    bool quit;
    bool writerEnded;

    // the server has answered `initialize`
    bool ready;

    // answers to the server's own requests, on their way to the writer: the
    // reader does not wait for a server that waits to be read
    char* outbox;
    size_t outboxSize;

    // the request waiting for the writer
    bool pending;
    Held request[TYPECK_FILES];
    s32 requestCount;

    // grows when another cart comes
    u32 cart;

    // the language's version, and whether the server has the last one
    char version[16];
    bool versionChanged;

    // what an unused name is shown as: 0 not at all, 1 a warning, 2 an error
    s32 unused;

    Doc docs[TYPECK_FILES];

    TypeckState state;
    u32 generation;
    char failure[TYPECK_MESSAGE];
};

// --- The process --------------------------------------------------------------

static void nap(s32 ms)
{
#if defined(_WIN32)
    Sleep((DWORD)ms);
#else
    nanosleep(&(struct timespec){.tv_nsec = ms * 1000000L}, NULL);
#endif
}

static bool spawnServer(Lsp* lsp)
{
#if defined(_WIN32)
    char line[2 * TYPECK_PATH + 16];
    snprintf(line, sizeof line, "\"%s\"%s%s%s", lsp->program, lsp->arg[0] ? " \"" : "", lsp->arg, lsp->arg[0] ? "\"" : "");

    SECURITY_ATTRIBUTES security = {sizeof security, NULL, TRUE};
    HANDLE inRead, inWrite, outRead, outWrite;

    if(!CreatePipe(&inRead, &inWrite, &security, 0))
        return false;

    if(!CreatePipe(&outRead, &outWrite, &security, 0))
    {
        CloseHandle(inRead);
        CloseHandle(inWrite);
        return false;
    }

    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);

    HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &security, OPEN_EXISTING, 0, NULL);

    STARTUPINFOA startup = {0};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = inRead;
    startup.hStdOutput = outWrite;
    startup.hStdError = nul != INVALID_HANDLE_VALUE ? nul : outWrite;

    PROCESS_INFORMATION info = {0};
    const BOOL started = CreateProcessA(NULL, line, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &startup, &info);

    CloseHandle(inRead);
    CloseHandle(outWrite);

    if(nul != INVALID_HANDLE_VALUE)
        CloseHandle(nul);

    if(!started)
    {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        return false;
    }

    CloseHandle(info.hThread);
    lsp->process = info.hProcess;
    lsp->toServer = inWrite;
    lsp->fromServer = outRead;
#else
    int in[2], out[2];

    if(pipe(in) != 0)
        return false;

    if(pipe(out) != 0)
    {
        close(in[0]);
        close(in[1]);
        return false;
    }

    // no other program the studio starts gets an end of these: it would hold
    // the pipe open after both sides are done with it
    for(s32 i = 0; i < 2; i++)
    {
        fcntl(in[i], F_SETFD, FD_CLOEXEC);
        fcntl(out[i], F_SETFD, FD_CLOEXEC);
    }

    // a server that is gone must not end the studio with a broken pipe
    signal(SIGPIPE, SIG_IGN);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);

    // a group of its own: the program is often a script that starts the real
    // server, and both have to end. A broken pipe does end the server.
    sigset_t defaults;
    sigemptyset(&defaults);
    sigaddset(&defaults, SIGPIPE);

    posix_spawnattr_t attributes;
    posix_spawnattr_init(&attributes);
    posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGDEF);
    posix_spawnattr_setpgroup(&attributes, 0);
    posix_spawnattr_setsigdefault(&attributes, &defaults);

    const char* argv[3] = {lsp->program, lsp->arg[0] ? lsp->arg : NULL, NULL};
    const int spawned = posix_spawnp(&lsp->pid, lsp->program, &actions, &attributes, (char* const*)argv, environ);

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&actions);
    close(in[0]);
    close(out[1]);

    if(spawned != 0)
    {
        close(in[1]);
        close(out[0]);
        return false;
    }

    lsp->toServer = in[1];
    lsp->fromServer = out[0];
#endif

    lsp->spawned = true;

    lockTake(&lsp->lock);
    lsp->running = true;
    lockGive(&lsp->lock);

    return true;
}

#if !defined(_WIN32)
static ssize_t read_(int fd, void* buffer, size_t size)
{
    return read(fd, buffer, size);
}
#endif

static s32 ioRead(Lsp* lsp, char* buffer, s32 size)
{
#if defined(_WIN32)
    DWORD read = 0;
    return ReadFile(lsp->fromServer, buffer, (DWORD)size, &read, NULL) && read ? (s32)read : -1;
#else
    for(;;)
    {
        const ssize_t read = read_(lsp->fromServer, buffer, (size_t)size);

        if(read < 0 && errno == EINTR)
            continue;

        return read > 0 ? (s32)read : -1;
    }
#endif
}

static bool ioWrite(Lsp* lsp, const char* data, size_t size)
{
    while(size)
    {
#if defined(_WIN32)
        DWORD written = 0;

        if(!WriteFile(lsp->toServer, data, (DWORD)size, &written, NULL) || !written)
            return false;
#else
        const ssize_t written = write(lsp->toServer, data, size);

        if(written < 0 && errno == EINTR)
            continue;

        if(written <= 0)
            return false;
#endif

        data += written;
        size -= (size_t)written;
    }

    return true;
}

// Ends the process, if there is one: whoever waits on its pipes goes on.
static void endServer(Lsp* lsp)
{
    lockTake(&lsp->lock);
    const bool running = lsp->running;
    lsp->running = false;
    lockGive(&lsp->lock);

    if(!running)
        return;

#if defined(_WIN32)
    TerminateProcess(lsp->process, 0);
    WaitForSingleObject(lsp->process, 2000);
    CloseHandle(lsp->process);
#else
    kill(-lsp->pid, SIGTERM);

    int status = 0;
    pid_t gone = 0;

    // a second to end by itself; -1 is a host that takes no notice of its
    // children, whose server is gone already
    for(s32 i = 0; i < 100 && (gone = waitpid(lsp->pid, &status, WNOHANG)) == 0; i++)
        nap(10);

    // and whatever is left of the group
    kill(-lsp->pid, SIGKILL);

    if(gone == 0)
        waitpid(lsp->pid, &status, 0);
#endif
}

// --- The messages -------------------------------------------------------------

static size_t headerText(char* out, size_t size, size_t length)
{
    return (size_t)snprintf(out, size, "Content-Length: %zu\r\n\r\n", length);
}

// The writer's: a message into the server, which can take its time.
static bool sendText(Lsp* lsp, const char* body)
{
    char header[48];
    const size_t size = strlen(body);
    const size_t headerSize = headerText(header, sizeof header, size);

    return ioWrite(lsp, header, headerSize) && ioWrite(lsp, body, size);
}

// The reader's: a message for the writer to send.
static void postText(Lsp* lsp, const char* body)
{
    char header[48];
    const size_t size = strlen(body);
    const size_t headerSize = headerText(header, sizeof header, size);

    lockTake(&lsp->lock);
    char* outbox = realloc(lsp->outbox, lsp->outboxSize + headerSize + size);

    if(outbox)
    {
        memcpy(outbox + lsp->outboxSize, header, headerSize);
        memcpy(outbox + lsp->outboxSize + headerSize, body, size);
        lsp->outbox = outbox;
        lsp->outboxSize += headerSize + size;
        signalSend(&lsp->signal);
    }

    lockGive(&lsp->lock);
}

// A string of JSON, quoted: the text of a cart goes through here.
static char* quote(const char* text)
{
    size_t size = 3;

    for(const char* c = text; *c; c++)
        size += *c == '"' || *c == '\\' || (u8)*c < 0x20 ? 6 : 1;

    char* out = malloc(size);

    if(!out)
        return NULL;

    char* at = out;
    *at++ = '"';

    for(const char* c = text; *c; c++)
    {
        switch(*c)
        {
            case '"':
                *at++ = '\\';
                *at++ = '"';
                break;
            case '\\':
                *at++ = '\\';
                *at++ = '\\';
                break;
            case '\n':
                *at++ = '\\';
                *at++ = 'n';
                break;
            case '\r':
                *at++ = '\\';
                *at++ = 'r';
                break;
            case '\t':
                *at++ = '\\';
                *at++ = 't';
                break;
            default:
                if((u8)*c < 0x20)
                    at += sprintf(at, "\\u%04x", (u8)*c);
                else
                    *at++ = *c;
        }
    }

    *at++ = '"';
    *at = 0;
    return out;
}

// A notification with a text in it: `before` and `after` around the quoted text.
static void sendWithText(Lsp* lsp, const char* before, const char* text, const char* after)
{
    char* quoted = quote(text);

    if(!quoted)
        return;

    const size_t size = strlen(before) + strlen(quoted) + strlen(after) + 1;
    char* body = malloc(size);

    if(body)
    {
        snprintf(body, size, "%s%s%s", before, quoted, after);
        sendText(lsp, body);
        free(body);
    }

    free(quoted);
}

// A document's address: each cart is a folder of its own, so a file that has
// the name of another cart's is not taken for it.
static void uriOf(u32 cart, const char* name, char* out, size_t size)
{
    size_t at = (size_t)snprintf(out, size, "file:///tic80/%u/", cart);

    for(const char* c = name; *c && at + 4 < size; c++)
    {
        const bool plain = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '.' || *c == '-' || *c == '_';

        if(plain)
            out[at++] = *c;
        else
            at += (size_t)snprintf(out + at, size - at, "%%%02X", (u8)*c);
    }

    out[at] = 0;
}

// --- What the server says -----------------------------------------------------

typedef struct
{
    const char* json;
    jsmntok_t* tokens;
    s32 count;

} Parsed;

// The index after the value at `i`, children and all.
static s32 skip(const Parsed* p, s32 i)
{
    s32 pending = 1;

    while(pending > 0 && i < p->count)
    {
        pending += p->tokens[i].size - 1;
        i++;
    }

    return i;
}

// The value of `key` in the object at `object`, or -1.
static s32 member(const Parsed* p, s32 object, const char* key)
{
    if(object < 0 || object >= p->count || p->tokens[object].type != JSMN_OBJECT)
        return -1;

    s32 i = object + 1;

    for(s32 pair = 0; pair < p->tokens[object].size; pair++)
    {
        const jsmntok_t* name = &p->tokens[i];

        if(name->type == JSMN_STRING && (size_t)(name->end - name->start) == strlen(key) && !strncmp(p->json + name->start, key, (size_t)(name->end - name->start)))
            return i + 1;

        i = skip(p, i + 1);
    }

    return -1;
}

static void tokenText(const Parsed* p, s32 i, char* out, size_t size)
{
    out[0] = 0;

    if(i < 0)
        return;

    size_t at = 0;

    for(s32 c = p->tokens[i].start; c < p->tokens[i].end && at + 1 < size; c++)
    {
        char ch = p->json[c];

        if(ch == '\\' && c + 1 < p->tokens[i].end)
        {
            ch = p->json[++c];

            switch(ch)
            {
                case 'n':
                case 'r':
                case 't': ch = ' '; break;
                case 'u':
                    c += 4;
                    ch = '?';
                    break;
                default: break;
            }
        }

        out[at++] = ch;
    }

    out[at] = 0;
}

static s32 tokenInt(const Parsed* p, s32 i)
{
    return i < 0 ? 0 : atoi(p->json + p->tokens[i].start);
}

// The document of an address, which a server can write in a way of its own,
// with other folders before the cart's and other characters escaped: the
// cart's number and the file's name tell which it is.
static Doc* docOfUri(Lsp* lsp, const char* uri)
{
    const char* slash = strrchr(uri, '/');

    if(!slash)
        return NULL;

    char name[LspUri];
    size_t at = 0;

    for(const char* c = slash + 1; *c && at + 1 < sizeof name; c++)
    {
        const bool escaped = *c == '%' && isxdigit((u8)c[1]) && isxdigit((u8)c[2]);
        name[at++] = escaped ? (char)strtoul((char[]){c[1], c[2], 0}, NULL, 16) : *c;
        c += escaped ? 2 : 0;
    }

    name[at] = 0;

    const char* number = slash;

    while(number > uri && isdigit((u8)number[-1]))
        number--;

    const u32 cart = (u32)strtoul(number, NULL, 10);

    for(s32 i = 0; i < TYPECK_FILES; i++)
        if(lsp->docs[i].used && lsp->docs[i].cart == cart && !strcmp(lsp->docs[i].name, name))
            return &lsp->docs[i];

    return NULL;
}

static void publish(Lsp* lsp, const Parsed* p, s32 params)
{
    char uri[LspUri + 32];
    tokenText(p, member(p, params, "uri"), uri, sizeof uri);

    const s32 list = member(p, params, "diagnostics");

    lockTake(&lsp->lock);
    Doc* doc = docOfUri(lsp, uri);

    if(doc && list >= 0 && p->tokens[list].type == JSMN_ARRAY)
    {
        doc->count = 0;

        // the errors and the warnings, and then, of the hints, the unused
        // names: most carts do not ask for them, and they take no one's place
        for(s32 pass = 0; pass < 2; pass++)
            for(s32 n = 0, item = list + 1; n < p->tokens[list].size; n++, item = skip(p, item))
            {
                char code[48];
                tokenText(p, member(p, item, "code"), code, sizeof code);

                const s32 severity = tokenInt(p, member(p, item, "severity"));
                const bool unused = !strncmp(code, "unused", 6);

                if(unused != (pass == 1) || (!unused && severity != 1 && severity != 2) || doc->count >= LspProblemsPerFile)
                    continue;

                const s32 start = member(p, member(p, item, "range"), "start");

                doc->unused[doc->count] = unused;
                TypeckProblem* problem = &doc->problems[doc->count++];
                copyText(problem->file, sizeof problem->file, doc->name);
                problem->line = tokenInt(p, member(p, start, "line")) + 1;
                problem->column = tokenInt(p, member(p, start, "character")) + 1;
                problem->error = severity == 1;
                tokenText(p, member(p, item, "message"), problem->message, sizeof problem->message);
            }

        lsp->state = TypeckIdle;
        lsp->generation++;
    }

    lockGive(&lsp->lock);
}

// What the server is told about the cart: the Lua it runs on, the library a
// cart does not have (luaapi_open), and the names the API puts in the global
// scope, which it would call undefined. These are the settings of LuaLS, under
// "Lua".
static char* settingsText(Lsp* lsp)
{
    static const char Globals[] = "\"vec\""
#define TIC_API_DEF(name, ...) ",\"" #name "\""
        TIC_API_LIST(TIC_API_DEF)
#undef TIC_API_DEF
#define TIC_CALLBACK_DEF(name, ...) ",\"" #name "\""
            TIC_CALLBACK_LIST(TIC_CALLBACK_DEF)
#undef TIC_CALLBACK_DEF
        ;

    const size_t size = sizeof Globals + 256;
    char* text = malloc(size);

    if(text)
    {
        lockTake(&lsp->lock);
        snprintf(text, size,
                 "{\"runtime\":{\"version\":\"%s\",\"builtin\":{\"utf8\":\"disable\"}},\"telemetry\":{\"enable\":false},"
                 "\"workspace\":{\"checkThirdParty\":false},\"diagnostics\":{\"globals\":[%s]}}",
                 lsp->version, Globals);
        lockGive(&lsp->lock);
    }

    return text;
}

// The server asks for its settings by section and takes an answer for each, in
// their order: the ones above for "Lua", nothing for what it asks of an editor.
static void answerSettings(Lsp* lsp, const Parsed* p, const char* id)
{
    enum
    {
        // LuaLS asks for five
        MaxItems = 32,
    };

    const s32 items = member(p, member(p, 0, "params"), "items");
    const s32 count = items >= 0 && p->tokens[items].type == JSMN_ARRAY ? MIN(p->tokens[items].size, MaxItems) : 0;

    char* settings = settingsText(lsp);
    const size_t size = 64 + strlen(id) + (size_t)count * ((settings ? strlen(settings) : 0) + sizeof ",null");
    char* body = malloc(size);

    if(settings && body)
    {
        size_t used = (size_t)snprintf(body, size, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":[", id);

        for(s32 n = 0, i = items + 1; n < count; n++, i = skip(p, i))
        {
            char section[64];
            tokenText(p, member(p, i, "section"), section, sizeof section);
            used += (size_t)snprintf(body + used, size - used, "%s%s", n ? "," : "", strcmp(section, "Lua") ? "null" : settings);
        }

        snprintf(body + used, size - used, "]}");
        postText(lsp, body);
    }

    free(settings);
    free(body);
}

static void handle(Lsp* lsp, const char* json, s32 size)
{
    jsmn_parser parser;
    s32 capacity = 256;
    jsmntok_t* tokens = malloc((size_t)capacity * sizeof *tokens);
    s32 count;

    if(!tokens)
        return;

    for(;;)
    {
        jsmn_init(&parser);
        count = jsmn_parse(&parser, json, (size_t)size, tokens, (unsigned)capacity);

        if(count != JSMN_ERROR_NOMEM)
            break;

        capacity *= 2;
        jsmntok_t* bigger = realloc(tokens, (size_t)capacity * sizeof *tokens);

        if(!bigger)
        {
            free(tokens);
            return;
        }

        tokens = bigger;
    }

    if(count > 0 && tokens[0].type == JSMN_OBJECT)
    {
        const Parsed p = {json, tokens, count};
        const s32 id = member(&p, 0, "id");
        const s32 method = member(&p, 0, "method");

        char name[64];
        tokenText(&p, method, name, sizeof name);

        if(method >= 0 && !strcmp(name, "textDocument/publishDiagnostics"))
            publish(lsp, &p, member(&p, 0, "params"));
        else if(method >= 0 && id >= 0)
        {
            // a request of the server's, whose id goes back as it came: a
            // number, or a string with its quotes
            const s32 quotes = tokens[id].type == JSMN_STRING ? 1 : 0;
            char number[64];
            snprintf(number, sizeof number, "%.*s", tokens[id].end - tokens[id].start + 2 * quotes, json + tokens[id].start - quotes);

            if(!strcmp(name, "workspace/configuration"))
                answerSettings(lsp, &p, number);
            else
            {
                // answered with nothing, so it goes on
                char reply[128];
                snprintf(reply, sizeof reply, "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":null}", number);
                postText(lsp, reply);
            }
        }
        else if(method < 0 && id >= 0 && tokenInt(&p, id) == 1)
        {
            // the answer to `initialize`
            lockTake(&lsp->lock);
            lsp->ready = true;
            signalSend(&lsp->signal);
            lockGive(&lsp->lock);
        }
    }

    free(tokens);
}

// The end of it, unless it was asked for: the program's name and what it did.
static void fail(Lsp* lsp, const char* what)
{
    const char* program = lsp->program;

    for(const char* c = program; *c; c++)
        if(*c == '/' || *c == '\\')
            program = c + 1;

    lockTake(&lsp->lock);

    if(!lsp->quit && lsp->state != TypeckFailed)
    {
        lsp->state = TypeckFailed;
        lsp->generation++;
        snprintf(lsp->failure, sizeof lsp->failure, "%.*s %s", (int)sizeof lsp->failure - 32, program, what);
    }

    signalSend(&lsp->signal);
    lockGive(&lsp->lock);
}

// The Content-Length in a header, 0 when it has none.
static s32 contentLength(const char* header, s32 size)
{
    static const char Name[] = "content-length:";

    for(s32 i = 0; i + (s32)sizeof Name - 1 <= size; i++)
    {
        s32 n = 0;

        while(Name[n] && tolower((u8)header[i + n]) == Name[n])
            n++;

        if(!Name[n])
            return atoi(header + i + n);
    }

    return 0;
}

// Reads the server's messages, `Content-Length: n` and a body, until it ends.
static THREAD_RESULT readLoop(void* data)
{
    Lsp* lsp = data;
    char* buffer = NULL;
    s32 capacity = 0;
    s32 have = 0;
    char chunk[4096];

    for(;;)
    {
        // the header ends at a blank line
        s32 headerEnd = -1;

        for(s32 i = 0; i + 3 < have; i++)
            if(!memcmp(buffer + i, "\r\n\r\n", 4))
            {
                headerEnd = i + 4;
                break;
            }

        const s32 length = headerEnd >= 0 ? contentLength(buffer, headerEnd) : -1;

        if(headerEnd >= 0 && length >= 0 && have >= headerEnd + length)
        {
            handle(lsp, buffer + headerEnd, length);
            memmove(buffer, buffer + headerEnd + length, (size_t)(have - headerEnd - length));
            have -= headerEnd + length;
            continue;
        }

        const s32 got = ioRead(lsp, chunk, sizeof chunk);

        if(got <= 0)
            break;

        if(!buffer || have + got > capacity)
        {
            capacity = (have + got) * 2;
            char* bigger = realloc(buffer, (size_t)capacity);

            if(!bigger)
                break;

            buffer = bigger;
        }

        memcpy(buffer + have, chunk, (size_t)got);
        have += got;
    }

    free(buffer);

    // the server went: whatever was waiting for it will not come
    fail(lsp, "stopped");
    return THREAD_RETURN;
}

// --- The writer ---------------------------------------------------------------

// The whole text of a document, new to the server or changed.
static void sendDoc(Lsp* lsp, Doc* doc, const char* text)
{
    char before[LspUri + 220];

    if(!doc->version)
    {
        doc->version = 1;
        snprintf(before, sizeof before,
                 "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"%s\",\"languageId\":\"%s\",\"version\":1,\"text\":",
                 doc->uri, lsp->language);
        sendWithText(lsp, before, text, "}}}");
    }
    else
    {
        snprintf(before, sizeof before,
                 "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didChange\",\"params\":{\"textDocument\":{\"uri\":\"%s\",\"version\":%d},\"contentChanges\":[{\"text\":",
                 doc->uri, ++doc->version);
        sendWithText(lsp, before, text, "}]}}");
    }

    free(doc->text);
    doc->text = dupText(text);
}

static void closeDoc(Lsp* lsp, Doc* doc)
{
    // a server can keep a file after it is closed, and with it the names it
    // gives the others: it is left with nothing in it
    sendDoc(lsp, doc, "");

    char body[LspUri + 160];
    snprintf(body, sizeof body, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didClose\",\"params\":{\"textDocument\":{\"uri\":\"%s\"}}}", doc->uri);
    sendText(lsp, body);

    free(doc->text);

    lockTake(&lsp->lock);
    *doc = (Doc){0};
    lockGive(&lsp->lock);
}

// The documents of a request into the server: the ones that are not in it any
// more closed, new ones opened, changed ones sent whole.
static void syncDocs(Lsp* lsp, u32 cart, const Held* files, s32 count)
{
    for(s32 d = 0; d < TYPECK_FILES; d++)
    {
        Doc* doc = &lsp->docs[d];
        bool wanted = false;

        for(s32 i = 0; i < count; i++)
            wanted |= doc->cart == cart && !strcmp(files[i].name, doc->name);

        if(doc->used && !wanted)
            closeDoc(lsp, doc);
    }

    for(s32 i = 0; i < count; i++)
    {
        Doc* doc = NULL;
        Doc* spare = NULL;

        for(s32 d = 0; d < TYPECK_FILES; d++)
            if(!lsp->docs[d].used)
                spare = &lsp->docs[d];
            else if(!strcmp(lsp->docs[d].name, files[i].name))
                doc = &lsp->docs[d];

        if(!doc && !(doc = spare))
            continue;

        if(!doc->used)
        {
            lockTake(&lsp->lock);
            doc->used = true;
            doc->cart = cart;
            copyText(doc->name, sizeof doc->name, files[i].name);
            uriOf(cart, doc->name, doc->uri, sizeof doc->uri);
            lockGive(&lsp->lock);
        }

        if(!doc->text || strcmp(doc->text, files[i].text))
            sendDoc(lsp, doc, files[i].text);
    }
}

static void talk(Lsp* lsp)
{
    if(!spawnServer(lsp))
    {
        fail(lsp, "would not start");
        return;
    }

    lsp->readerStarted = threadStart(&lsp->reader, readLoop, lsp);

    // The server asks for its settings only from a client that says it answers
    // (`configuration`). The columns are asked for in bytes, as the editor
    // counts them, the standard way and the one of before it.
    sendText(lsp, "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"processId\":null,\"clientInfo\":{\"name\":\"TIC-80\"},\"rootUri\":null,"
                  "\"capabilities\":{\"general\":{\"positionEncodings\":[\"utf-8\",\"utf-16\"]},\"offsetEncoding\":[\"utf-8\",\"utf-16\"],"
                  "\"workspace\":{\"configuration\":true},\"textDocument\":{\"publishDiagnostics\":{}}}}}");

    lockTake(&lsp->lock);

    while(!lsp->ready && !lsp->quit && lsp->state != TypeckFailed)
        signalWait(&lsp->signal, &lsp->lock);

    const bool ready = lsp->ready;
    lockGive(&lsp->lock);

    if(ready)
        sendText(lsp, "{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}");

    for(;;)
    {
        lockTake(&lsp->lock);

        while(!lsp->pending && !lsp->outbox && !lsp->quit && lsp->state != TypeckFailed)
            signalWait(&lsp->signal, &lsp->lock);

        if(lsp->quit || lsp->state == TypeckFailed)
        {
            lockGive(&lsp->lock);
            break;
        }

        char* outbox = lsp->outbox;
        const size_t outboxSize = lsp->outboxSize;
        lsp->outbox = NULL;
        lsp->outboxSize = 0;

        Held files[TYPECK_FILES];
        const s32 count = lsp->requestCount;
        const bool pending = lsp->pending;
        const bool versionChanged = pending && lsp->versionChanged;
        const u32 cart = lsp->cart;

        if(pending)
        {
            memcpy(files, lsp->request, sizeof files);
            memset(lsp->request, 0, sizeof lsp->request);
            lsp->requestCount = 0;
            lsp->versionChanged = false;
            lsp->pending = false;
        }

        lockGive(&lsp->lock);

        if(outbox)
            ioWrite(lsp, outbox, outboxSize);

        free(outbox);

        if(!pending)
            continue;

        // it asks for the settings again
        if(versionChanged)
            sendText(lsp, "{\"jsonrpc\":\"2.0\",\"method\":\"workspace/didChangeConfiguration\",\"params\":{\"settings\":null}}");

        syncDocs(lsp, cart, files, count);

        for(s32 i = 0; i < count; i++)
        {
            free(files[i].name);
            free(files[i].text);
        }
    }

    sendText(lsp, "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"shutdown\"}");
    sendText(lsp, "{\"jsonrpc\":\"2.0\",\"method\":\"exit\"}");
}

static THREAD_RESULT writeLoop(void* data)
{
    Lsp* lsp = data;
    talk(lsp);

    lockTake(&lsp->lock);
    lsp->writerEnded = true;
    lockGive(&lsp->lock);

    return THREAD_RETURN;
}

static bool writerEnded(Lsp* lsp)
{
    lockTake(&lsp->lock);
    const bool ended = lsp->writerEnded;
    lockGive(&lsp->lock);
    return ended;
}

// --- The API ------------------------------------------------------------------

bool lsp_supported(void)
{
    return true;
}

Lsp* lsp_new(const char* program, const char* arg, const char* language)
{
    Lsp* lsp = calloc(1, sizeof *lsp);

    if(!lsp)
        return NULL;

    copyText(lsp->program, sizeof lsp->program, program ? program : "");
    copyText(lsp->arg, sizeof lsp->arg, arg ? arg : "");
    copyText(lsp->language, sizeof lsp->language, language ? language : "lua");

    lockInit(&lsp->lock, &lsp->signal);

    return lsp;
}

void lsp_free(Lsp* lsp)
{
    if(!lsp)
        return;

    lockTake(&lsp->lock);
    lsp->quit = true;
    signalSend(&lsp->signal);
    lockGive(&lsp->lock);

    if(lsp->started)
    {
        // the writer says goodbye on its way out; a server that does not read
        // any more would hold it there, and ending the server lets it go
        for(s32 i = 0; i < 50 && !writerEnded(lsp); i++)
            nap(10);

        endServer(lsp);
        threadJoin(lsp->writer);

        // one that was still starting above
        endServer(lsp);
    }

    if(lsp->spawned)
    {
#if defined(_WIN32)
        CloseHandle(lsp->toServer);
#else
        close(lsp->toServer);
#endif
    }

    // the pipe is let go of once nothing reads it
    if(lsp->readerStarted)
        threadJoin(lsp->reader);

    if(lsp->spawned)
    {
#if defined(_WIN32)
        CloseHandle(lsp->fromServer);
#else
        close(lsp->fromServer);
#endif
    }

    free(lsp->outbox);

    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(lsp->request[i].name);
        free(lsp->request[i].text);
        free(lsp->docs[i].text);
    }

    lockFree(&lsp->lock, &lsp->signal);
    free(lsp);
}

// The request the writer has not taken, if there is one.
static void dropRequest(Lsp* lsp)
{
    for(s32 i = 0; i < TYPECK_FILES; i++)
    {
        free(lsp->request[i].name);
        free(lsp->request[i].text);
        lsp->request[i] = (Held){0};
    }

    lsp->requestCount = 0;
    lsp->pending = false;
}

void lsp_forget(Lsp* lsp)
{
    if(!lsp)
        return;

    lockTake(&lsp->lock);
    dropRequest(lsp);
    lsp->cart++;
    lockGive(&lsp->lock);
}

// The level of an unused name in the cart's `check:` line.
static s32 unusedLevel(const char* levels)
{
    const char* at = levels ? strstr(levels, "unused") : NULL;
    const char* value = at ? strchr(at, '=') : NULL;

    if(!value)
        return 0;

    while(*++value == ' ')
        ;

    return !strncmp(value, "warn", 4) ? 1 : !strncmp(value, "error", 5) ? 2
                                                                        : 0;
}

void lsp_request(Lsp* lsp, const TypeckFile* files, s32 count, const char* levels, const char* version)
{
    if(!lsp || count <= 0)
        return;

    if(count > TYPECK_FILES)
        count = TYPECK_FILES;

    lockTake(&lsp->lock);
    dropRequest(lsp);

    for(s32 i = 0; i < count; i++)
    {
        lsp->request[i].name = dupText(files[i].name);
        lsp->request[i].text = dupText(files[i].text);
    }

    if(strcmp(lsp->version, version))
    {
        copyText(lsp->version, sizeof lsp->version, version);
        lsp->versionChanged = lsp->started;
    }

    lsp->unused = unusedLevel(levels);
    lsp->requestCount = count;
    lsp->pending = true;

    if(lsp->state == TypeckOff)
        lsp->state = TypeckWorking;

    if(!lsp->started)
        lsp->started = threadStart(&lsp->writer, writeLoop, lsp);

    signalSend(&lsp->signal);
    lockGive(&lsp->lock);
}

void lsp_take(Lsp* lsp, const char* file, TypeckResult* out)
{
    memset(out, 0, sizeof *out);

    if(!lsp)
        return;

    lockTake(&lsp->lock);
    out->state = lsp->state;
    out->generation = lsp->generation;
    copyText(out->failure, sizeof out->failure, lsp->failure);

    for(s32 d = 0; d < TYPECK_FILES; d++)
    {
        const Doc* doc = &lsp->docs[d];

        if(!doc->used || doc->cart != lsp->cart || (file && strcmp(doc->name, file)))
            continue;

        for(s32 i = 0; i < doc->count && out->count < TYPECK_PROBLEMS; i++)
        {
            if(doc->unused[i] && !lsp->unused)
                continue;

            out->problems[out->count] = doc->problems[i];

            if(doc->unused[i])
                out->problems[out->count].error = lsp->unused == 2;

            out->count++;
        }
    }

    lockGive(&lsp->lock);
}

#else

// A build with no processes to start: the editor asks and is told there is no
// server.

bool lsp_supported(void)
{
    return false;
}

bool lsp_find(const char* folder, char* out, s32 size)
{
    (void)folder;
    (void)size;
    out[0] = 0;
    return false;
}

Lsp* lsp_new(const char* program, const char* arg, const char* language)
{
    (void)program;
    (void)arg;
    (void)language;
    return NULL;
}

void lsp_free(Lsp* lsp)
{
    (void)lsp;
}

void lsp_forget(Lsp* lsp)
{
    (void)lsp;
}

void lsp_request(Lsp* lsp, const TypeckFile* files, s32 count, const char* levels, const char* version)
{
    (void)lsp;
    (void)files;
    (void)count;
    (void)levels;
    (void)version;
}

void lsp_take(Lsp* lsp, const char* file, TypeckResult* out)
{
    (void)lsp;
    (void)file;
    memset(out, 0, sizeof *out);
}

#endif
