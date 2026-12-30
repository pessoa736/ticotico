/* A language server that is only good for the tests: it speaks the little of
 * the protocol the client uses, in the manner of LuaLS, and publishes a problem
 * for each line with
 *
 *   BAD      an error
 *   WARN     a warning
 *   UNUSED   a hint, `unused-local`
 *   cls(     a warning, `undefined-global`, unless the settings name it
 *   VERSION  a warning whose message is the Lua version of the settings
 *   FILES    a warning whose message is how many files have a text
 *   TYPED    a warning, `param-type-mismatch`, once it has the API's types
 *   NIL      a warning, `need-check-nil`, with a second line
 *   FIELD    a warning, `undefined-field`
 *   DEAD     a hint, `unreachable-code`
 *
 * As LuaLS does, it asks for its settings only from a client that announces it
 * answers, says nothing before it has them, nothing for a file that never had
 * a problem, and nothing again when a change leaves the problems as they were.
 * A file that is opened before it has loaded, which is when the settings come,
 * is passed over and never looked at, unless it is in a workspace folder.
 * A file it was told is closed stays with it, with the text it had.
 *
 * With the argument "deaf" it answers `initialize` and then neither reads nor
 * ends when it is asked to; with "gone" it ends right away.
 *
 * Target lsp-fake-server in cmake/tests.cmake, started by lsp-test and by the
 * editor's test as the server.
 */
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

// --- The fake server ----------------------------------------------------------

typedef struct
{
    char uri[300];
    bool open;
    bool passed;
    char* text; // escaped as it came: a line is what ends in \n
    char* said;

} Doc;

static Doc Docs[128];
static int DocCount;

static bool AsksSettings;
static bool HasFolder;
static bool HasTypes;
static char* Settings;
static int Questions;

static char* copy(const char* text)
{
    char* out = malloc(strlen(text) + 1);

    if(!out)
        exit(1);

    return strcpy(out, text);
}

static char* readMessage(void)
{
    char line[256];
    long length = -1;

    while(fgets(line, sizeof line, stdin))
    {
        if(!strncmp(line, "Content-Length:", 15))
            length = atol(line + 15);

        if(line[0] == '\r' || line[0] == '\n')
            break;
    }

    if(length < 0)
        return NULL;

    char* body = malloc((size_t)length + 1);

    if(!body || fread(body, 1, (size_t)length, stdin) != (size_t)length)
        return NULL;

    body[length] = 0;
    return body;
}

static void writeMessage(const char* body)
{
    printf("Content-Length: %zu\r\n\r\n%s", strlen(body), body);
    fflush(stdout);
}

// What a line asks the server to say: its severity, 0 for nothing.
static int problemOf(const char* row, const char** hit, const char** code, char* message, size_t size)
{
    static const struct
    {
        const char* mark;
        const char* code;
        int severity;
    } Marks[] = {
        {"BAD", "bad", 1},
        {"WARN", "warn", 2},
        {"UNUSED", "unused-local", 4},
        {"cls(", "undefined-global", 2},
        {"VERSION", "version", 2},
        {"FILES", "files", 2},
        {"TYPED", "param-type-mismatch", 2},
        {"NIL", "need-check-nil", 2},
        {"FIELD", "undefined-field", 2},
        {"DEAD", "unreachable-code", 4},
    };

    for(size_t i = 0; i < sizeof Marks / sizeof *Marks; i++)
    {
        *hit = strstr(row, Marks[i].mark);
        *code = Marks[i].code;

        if(!*hit || (!strcmp(Marks[i].code, "undefined-global") && Settings && strstr(Settings, "\"cls\"")) ||
           (!strcmp(Marks[i].mark, "TYPED") && !HasTypes))
            continue;

        snprintf(message, size, "%s here", *code);

        if(!strcmp(*code, "need-check-nil"))
            snprintf(message, size, "nil here\\nand again");

        if(!strcmp(*code, "version"))
        {
            const char* at = Settings ? strstr(Settings, "\"version\":\"") : NULL;
            const char* version = at ? at + 11 : "none\"";
            snprintf(message, size, "%.*s", (int)strcspn(version, "\""), version);
        }

        if(!strcmp(*code, "files"))
        {
            int files = 0;

            for(int d = 0; d < DocCount; d++)
                files += *Docs[d].text != 0;

            snprintf(message, size, "%d files", files);
        }

        return Marks[i].severity;
    }

    return 0;
}

static void publish(Doc* doc)
{
    static char out[64 * 1024];
    size_t used = (size_t)snprintf(out, sizeof out, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":\"%s\",\"diagnostics\":[", doc->uri);
    bool first = true;
    int line = 0;

    for(const char* at = doc->text; *at && used + 1024 < sizeof out;)
    {
        const char* end = strstr(at, "\\n");
        size_t length = end ? (size_t)(end - at) : strlen(at);
        char row[512];
        snprintf(row, sizeof row, "%.*s", (int)length, at);

        const char *hit, *code;
        char message[100];
        const int severity = problemOf(row, &hit, &code, message, sizeof message);

        if(severity)
        {
            used += (size_t)snprintf(out + used, sizeof out - used,
                                     "%s{\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}},\"severity\":%d,\"code\":\"%s\",\"message\":\"%s\"}",
                                     first ? "" : ",", line, (int)(hit - row), line, (int)(hit - row) + 3, severity, code, message);
            first = false;
        }

        line++;
        at = end ? end + 2 : at + length;
    }

    snprintf(out + used, sizeof out - used, "]}}");

    if(doc->said ? !strcmp(doc->said, out) : first)
        return;

    free(doc->said);
    doc->said = copy(out);
    writeMessage(out);
}

// A change in one file can be a problem in another.
static void publishAll(void)
{
    if(AsksSettings && !Settings)
        return;

    for(int i = 0; i < DocCount; i++)
        if(Docs[i].open && !Docs[i].passed)
            publish(&Docs[i]);
}

// The settings, asked for as LuaLS asks: its own among others an editor has.
static void askSettings(void)
{
    if(!AsksSettings)
        return;

    // an id is a number or a string, and goes back as it came
    char out[300];
    snprintf(out, sizeof out,
             "{\"jsonrpc\":\"2.0\",\"id\":%s,\"method\":\"workspace/configuration\",\"params\":{\"items\":["
             "{\"section\":\"files.associations\"},{\"scopeUri\":\"file:///tic80\",\"section\":\"Lua\"},{\"section\":\"files.exclude\"}]}}",
             Questions++ % 2 ? "101" : "\"a \\\"b\\\"\"");
    writeMessage(out);
}

// The file a message is about, which is a new one if it has not come before.
static Doc* docOf(const char* message)
{
    const char* at = strstr(message, "\"uri\":\"");

    if(!at)
        exit(1);

    char uri[300];
    snprintf(uri, sizeof uri, "%.*s", (int)strcspn(at + 7, "\""), at + 7);

    for(int i = 0; i < DocCount; i++)
        if(!strcmp(Docs[i].uri, uri))
            return &Docs[i];

    if(DocCount == (int)(sizeof Docs / sizeof *Docs))
        exit(1);

    Doc* doc = &Docs[DocCount++];
    strcpy(doc->uri, uri);
    return doc;
}

static void takeText(const char* message)
{
    const char* at = strstr(message, "\"text\":\"");

    if(!at)
        exit(1);

    // the API's names and types are no file of the cart
    if(strstr(message, "\"uri\":\"file:///tic80/api/tic80.lua\""))
    {
        HasTypes = strstr(at, "function spr(id, x, y") != NULL;
        return;
    }

    Doc* doc = docOf(message);
    free(doc->text);
    doc->passed = AsksSettings && !Settings && !HasFolder;
    doc->text = copy(at + 8);
    doc->open = true;

    char* end = strstr(doc->text, "\"}");

    if(end)
        *end = 0;

    publishAll();
}

static void beDeaf(void)
{
#if defined(_WIN32)
    Sleep(60 * 1000);
#else
    signal(SIGTERM, SIG_IGN);
    sleep(60);
#endif
}

int main(int argc, char** argv)
{
#if defined(_WIN32)
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif

    const char* mode = argc > 1 ? argv[1] : "";

    if(!strcmp(mode, "gone"))
        return 0;

    char* message;

    while((message = readMessage()))
    {
        if(strstr(message, "\"method\":\"initialize\""))
        {
            AsksSettings = strstr(message, "\"configuration\":true") != NULL;
            HasFolder = strstr(message, "\"workspaceFolders\":[{\"uri\":\"file:///tic80\"") != NULL;
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{\"capabilities\":{\"textDocumentSync\":1}}}");

            // a request of the server's: the client answers it and goes on
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":77,\"method\":\"client/registerCapability\",\"params\":{\"registrations\":[]}}");

            if(!strcmp(mode, "deaf"))
                beDeaf();
        }
        else if(strstr(message, "\"method\":\"initialized\"") || strstr(message, "\"method\":\"workspace/didChangeConfiguration\""))
            askSettings();
        else if(strstr(message, "\"result\":[null,{") && strstr(message, "},null]}") && (strstr(message, "\"id\":101,") || strstr(message, "\"id\":\"a \\\"b\\\"\",")))
        {
            free(Settings);
            Settings = copy(strstr(message, "\"result\":[null,{"));
            publishAll();
        }
        else if(strstr(message, "\"method\":\"textDocument/didOpen\"") || strstr(message, "\"method\":\"textDocument/didChange\""))
            takeText(message);
        else if(strstr(message, "\"method\":\"textDocument/didClose\""))
            docOf(message)->open = false;
        else if(strstr(message, "\"method\":\"shutdown\""))
            writeMessage("{\"jsonrpc\":\"2.0\",\"id\":2,\"result\":null}");
        else if(strstr(message, "\"method\":\"exit\""))
        {
            free(message);
            return 0;
        }

        free(message);
    }

    return 0;
}
