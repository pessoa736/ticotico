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

#include "mcp.h"

#include "mcptools.h"
#include "studio/system.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

// Two ages of the protocol. The one of 2026-07-28 has no handshake: each
// request says the version it speaks, in its `_meta`. The ones before it start
// with `initialize`, and what comes after carries nothing.
#define MODERN "2026-07-28"

static const char* const Legacy[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

#define META_VERSION      "io.modelcontextprotocol/protocolVersion"
#define META_CAPABILITIES "io.modelcontextprotocol/clientCapabilities"
#define META_SERVER       "io.modelcontextprotocol/serverInfo"

enum
{
    PARSE_ERROR = -32700,
    INVALID_REQUEST = -32600,
    NO_METHOD = -32601,
    INVALID_PARAMS = -32602,
    INTERNAL_ERROR = -32603,
    NO_VERSION = -32022,

    // How long a client can keep the list of tools, which only a new program
    // changes.
    LIST_TTL_MS = 3600000,
};

static const char Instructions[] =
    "Ticotico makes and runs small games, carts, on a fantasy console based on TIC-80: a screen of 240 by 136 pixels, 16 colours, 60 frames a second, tiles of 8 by 8, a map of 240 by 136 cells, 4 channels of sound. "
    "A cart is one file with its code, drawings, map and sounds. "
    "cart_new makes one, file_write and file_edit change its code, sprite_write, map_write, palette_write and sound_write the rest, and run plays it and shows the screen: look at the pictures, give it input, and use trace() to see values. "
    "The code calls the API as global functions (cls, spr, map, btn, print, sfx...), with a function TIC called on each frame; help has them all. "
    "Each change is saved in the file at once, and an editor the person has open on it shows it. cart_undo takes the last one back.";

struct Mcp
{
    Tools* tools;
};

Mcp* mcp_new(const char* folder, const char* app)
{
    Mcp* mcp = calloc(1, sizeof *mcp);

    if(mcp)
        mcp->tools = tools_new(folder, app);

    if(mcp && !mcp->tools)
    {
        free(mcp);
        return NULL;
    }

    return mcp;
}

void mcp_free(Mcp* mcp)
{
    if(!mcp)
        return;

    tools_free(mcp->tools);
    free(mcp);
}

// A request being answered.
typedef struct
{
    const JDoc* json;
    s32 id;
    s32 params;
    bool modern;
    MText* out;
} Request;

static void start(const Request* request)
{
    mtext_add(request->out, "{\"jsonrpc\":\"2.0\",\"id\":");

    // as it came, with its quotes if it has them
    s32 size = 0;
    const char* raw = jdoc_raw(request->json, request->id, &size);
    const s32 quotes = jdoc_kind(request->json, request->id) == JDocString;

    if(raw)
        mtext_put(request->out, raw - quotes, (size_t)(size + 2 * quotes));
    else
        mtext_add(request->out, "null");
}

static void refuse(const Request* request, s32 code, const char* message, const char* data)
{
    start(request);
    mtext_format(request->out, ",\"error\":{\"code\":%d,\"message\":", code);
    mtext_json(request->out, message);

    if(data)
        mtext_format(request->out, ",\"data\":%s", data);

    mtext_add(request->out, "}}");
}

static void server(MText* out)
{
    mtext_format(out, "{\"name\":\"%s\",\"title\":\"%s\",\"version\":", "ticotico", TIC_NAME);
    mtext_json(out, TIC_RELEASE);
    mtext_add(out, "}");
}

// The result up to its own fields, which come next, each before a comma or the
// end. Every answer of the new age says it is whole, and by whom.
static void startResult(const Request* request)
{
    start(request);
    mtext_add(request->out, ",\"result\":{");

    if(request->modern)
    {
        mtext_add(request->out, "\"resultType\":\"complete\",\"_meta\":{\"" META_SERVER "\":");
        server(request->out);
        mtext_add(request->out, "}");
    }
}

static void endResult(const Request* request)
{
    mtext_add(request->out, "}}");
}

static void next(const Request* request)
{
    if(request->modern)
        mtext_add(request->out, ",");
}

static void initialize(const Request* request)
{
    char* asked = jdoc_string(request->json, jdoc_member(request->json, request->params, "protocolVersion"));
    const char* version = Legacy[0];

    for(s32 i = 0; i < COUNT_OF(Legacy); i++)
        if(asked && strcmp(asked, Legacy[i]) == 0)
            version = Legacy[i];

    free(asked);

    startResult(request);
    mtext_format(request->out, "\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{}},\"serverInfo\":", version);
    server(request->out);
    mtext_add(request->out, ",\"instructions\":");
    mtext_json(request->out, Instructions);
    endResult(request);
}

static void discover(const Request* request)
{
    startResult(request);
    mtext_add(request->out, ",\"supportedVersions\":[\"" MODERN "\"");

    for(s32 i = 0; i < COUNT_OF(Legacy); i++)
        mtext_format(request->out, ",\"%s\"", Legacy[i]);

    mtext_format(request->out, "],\"capabilities\":{\"tools\":{}},\"ttlMs\":%d,\"cacheScope\":\"public\",\"instructions\":", LIST_TTL_MS);
    mtext_json(request->out, Instructions);
    endResult(request);
}

static void listTools(const Request* request)
{
    startResult(request);
    next(request);
    mtext_add(request->out, "\"tools\":[");

    for(s32 i = 0; i < tools_count(); i++)
    {
        mtext_add(request->out, i ? "," : "");
        tools_describe(i, request->out);
    }

    mtext_add(request->out, "]");

    if(request->modern)
        mtext_format(request->out, ",\"ttlMs\":%d,\"cacheScope\":\"public\"", LIST_TTL_MS);

    endResult(request);
}

static void callTool(Mcp* mcp, const Request* request)
{
    char* name = jdoc_string(request->json, jdoc_member(request->json, request->params, "name"));
    const s32 tool = name ? tools_find(name) : -1;

    if(tool < 0)
    {
        char message[128];
        snprintf(message, sizeof message, "Unknown tool: %.80s", name ? name : "");
        refuse(request, INVALID_PARAMS, message, NULL);
        free(name);
        return;
    }

    free(name);

    Answer answer = {0};
    const bool done = tools_call(mcp->tools, tool, request->json, jdoc_member(request->json, request->params, "arguments"), &answer);

    startResult(request);
    next(request);
    mtext_add(request->out, "\"content\":[{\"type\":\"text\",\"text\":");
    mtext_json(request->out, mtext_string(&answer.text));
    mtext_add(request->out, "}");
    mtext_add(request->out, mtext_string(&answer.pictures));
    mtext_format(request->out, "],\"isError\":%s", done ? "false" : "true");
    endResult(request);

    if(answer.text.failed || answer.pictures.failed)
        request->out->failed = true;

    mtext_free(&answer.text);
    mtext_free(&answer.pictures);
}

// The version a request speaks, when it says one. False when it cannot be
// answered, and then it was told why.
static bool readMeta(Request* request)
{
    const JDoc* json = request->json;
    const s32 meta = jdoc_member(json, request->params, "_meta");
    char* version = jdoc_string(json, jdoc_member(json, meta, META_VERSION));

    if(!version)
        return true;

    request->modern = true;

    const bool known = strcmp(version, MODERN) == 0;

    if(!known)
    {
        MText data = {0};
        mtext_add(&data, "{\"supported\":[\"" MODERN "\"");

        for(s32 i = 0; i < COUNT_OF(Legacy); i++)
            mtext_format(&data, ",\"%s\"", Legacy[i]);

        mtext_add(&data, "],\"requested\":");
        mtext_json(&data, version);
        mtext_add(&data, "}");
        refuse(request, NO_VERSION, "Unsupported protocol version", mtext_string(&data));
        mtext_free(&data);
    }

    free(version);

    if(!known)
        return false;

    if(jdoc_kind(json, jdoc_member(json, meta, META_CAPABILITIES)) != JDocObject)
    {
        refuse(request, INVALID_PARAMS, "Missing " META_CAPABILITIES " in _meta", NULL);
        return false;
    }

    return true;
}

static void answer(Mcp* mcp, Request* request, const char* method)
{
    if(strcmp(method, "initialize") == 0)
    {
        initialize(request);
        return;
    }

    if(!readMeta(request))
        return;

    if(strcmp(method, "server/discover") == 0)
    {
        if(request->modern)
            discover(request);
        else
            refuse(request, INVALID_PARAMS, "Missing " META_VERSION " in _meta", NULL);
    }
    else if(strcmp(method, "tools/list") == 0)
        listTools(request);
    else if(strcmp(method, "tools/call") == 0)
        callTool(mcp, request);
    else if(strcmp(method, "ping") == 0 && !request->modern)
    {
        startResult(request);
        endResult(request);
    }
    else
        refuse(request, NO_METHOD, "Method not found", NULL);
}

char* mcp_answer(Mcp* mcp, const char* line)
{
    if(strspn(line, " \t\r\n") == strlen(line))
        return NULL;

    JDoc json;
    MText out = {0};
    Request request = {.json = &json, .id = -1, .params = -1, .out = &out};

    if(!jdoc_parse(&json, line, strlen(line)))
    {
        json = (JDoc){0};
        refuse(&request, PARSE_ERROR, "Parse error", NULL);
        return out.data;
    }

    char* method = jdoc_string(&json, jdoc_member(&json, 0, "method"));
    request.id = jdoc_member(&json, 0, "id");
    request.params = jdoc_member(&json, 0, "params");

    const JDocKind id = jdoc_kind(&json, request.id);

    // what has no id asks for no answer, and the answers of a client are to
    // requests this server does not make
    if(jdoc_kind(&json, 0) != JDocObject || (!method && jdoc_member(&json, 0, "result") < 0 && jdoc_member(&json, 0, "error") < 0) || (method && id != JDocNone && id != JDocString && id != JDocNumber))
    {
        request.id = -1;
        refuse(&request, INVALID_REQUEST, "Invalid request", NULL);
    }
    else if(method && id != JDocNone)
        answer(mcp, &request, method);

    if(out.failed)
    {
        mtext_free(&out);
        refuse(&request, INTERNAL_ERROR, "Out of memory", NULL);
    }

    free(method);
    jdoc_free(&json);
    return out.data;
}

// --- The program --------------------------------------------------------------

bool mcp_requested(s32 argc, char** argv)
{
    for(s32 i = 1; i < argc; i++)
        if(strcmp(argv[i], "--mcp") == 0)
            return true;

    return false;
}

// A line of any size, without its end; NULL when there are no more.
static bool readLine(FILE* file, MText* line)
{
    char part[4096];

    line->size = 0;

    while(fgets(part, sizeof part, file))
    {
        mtext_add(line, part);

        if(line->size && line->data[line->size - 1] == '\n')
            return true;
    }

    return line->size > 0;
}

// The standard output is for the answers, and nothing else may write there:
// the languages and the libraries that print go to the error output.
static FILE* takeOutput(void)
{
    fflush(stdout);

#if defined(_WIN32)
    _setmode(_fileno(stdin), _O_BINARY);

    const int copy = _dup(_fileno(stdout));

    if(copy < 0 || _dup2(_fileno(stderr), _fileno(stdout)) != 0)
        return NULL;

    _setmode(copy, _O_BINARY);
    return _fdopen(copy, "wb");
#else
    const int copy = dup(STDOUT_FILENO);

    if(copy < 0 || dup2(STDERR_FILENO, STDOUT_FILENO) < 0)
        return NULL;

    return fdopen(copy, "wb");
#endif
}

int mcp_main(s32 argc, char** argv, const char* app)
{
    const char* chosen = app;

    for(s32 i = 1; i < argc; i++)
        if(strncmp(argv[i], "--fs=", 5) == 0)
            chosen = argv[i] + 5;
        else if(strcmp(argv[i], "--fs") == 0 && i + 1 < argc)
            chosen = argv[++i];

    char folder[TICNAME_MAX];
    snprintf(folder, sizeof folder - 1, "%s", *chosen ? chosen : ".");

    for(char* c = folder; *c; c++)
        if(*c == '\\')
            *c = '/';

    if(folder[strlen(folder) - 1] != '/')
        strcat(folder, "/");

    FILE* out = takeOutput();
    Mcp* mcp = out ? mcp_new(folder, app) : NULL;

    if(!mcp)
    {
        fprintf(stderr, "The server could not start.\n");

        if(out)
            fclose(out);

        return 1;
    }

    fprintf(stderr, TIC_NAME " " TIC_RELEASE ": serving the carts of %s\n", folder);

    MText line = {0};

    while(readLine(stdin, &line))
    {
        char* text = mcp_answer(mcp, mtext_string(&line));

        if(text)
        {
            fprintf(out, "%s\n", text);
            fflush(out);
            free(text);
        }
    }

    mtext_free(&line);
    mcp_free(mcp);
    fclose(out);
    return 0;
}
