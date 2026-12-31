/* The server an assistant talks to: src/studio/mcp, asked by lines of JSON as
 * a client asks, over a folder the test makes. A cart is made, drawn, changed,
 * run and undone, with nothing of the studio.
 *
 * Target mcp-test in cmake/tests.cmake; `ctest -R mcp` runs it.
 */
#include "studio/mcp/mcp.h"
#include "studio/mcp/mcpplay.h"

#include "cart.h"
#include "core/core.h"
#include "studio/backup.h"
#include "studio/fs.h"
#include "studio/jdoc.h"
#include "studio/net.h"
#include "studio/system.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOLDER "mcp-test-files/"

static Mcp* Server;

// --- What the server never calls ----------------------------------------------

// The files of fs.c ask for the network and the file manager, and a linker
// that keeps every function wants the three of them.

void tic_net_get(tic_net* net, const char* url, net_get_callback callback, void* calldata)
{
    (void)net;
    (void)url;
    (void)callback;
    (void)calldata;

    assert(!"the server went to the network");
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

    assert(!"the server went to the network");
}

void tic_sys_open_path(const char* path)
{
    (void)path;

    assert(!"the server opened a folder");
}

// --- The folder ---------------------------------------------------------------

// The files an earlier run left.
static bool wipeFile(const char* name, const char* title, const char* hash, s32 id, void* data, bool dir)
{
    (void)title;
    (void)hash;
    (void)id;

    char path[TICNAME_MAX];
    snprintf(path, sizeof path, "%s%s%s", (const char*)data, name, dir ? "/" : "");

    if(dir)
        fs_enum(path, wipeFile, path);
    else
        assert(fs_remove(path));

    return true;
}

static void wipe(void)
{
    char carts[] = FOLDER, copies[] = FOLDER ".local/backup/";

    fs_enum(carts, wipeFile, carts);
    fs_enum(copies, wipeFile, copies);
}

static s32 copiesOf(const char* cart)
{
    BackupCopy copies[BACKUP_COPIES];

    return backup_list(FOLDER, cart, copies);
}

// --- Asking -------------------------------------------------------------------

typedef struct
{
    char* text;
    JDoc json;
    s32 result;
    s32 error;
} Reply;

static Reply ask(const char* line)
{
    Reply reply = {.text = mcp_answer(Server, line)};

    // one line, and JSON
    assert(reply.text && !strchr(reply.text, '\n'));
    assert(jdoc_parse(&reply.json, reply.text, strlen(reply.text)));

    reply.result = jdoc_member(&reply.json, 0, "result");
    reply.error = jdoc_int(&reply.json, jdoc_member(&reply.json, jdoc_member(&reply.json, 0, "error"), "code"), 0);
    assert((reply.result < 0) == (reply.error != 0));
    return reply;
}

static void done(Reply* reply)
{
    jdoc_free(&reply->json);
    free(reply->text);
}

static s32 errorOf(const char* line)
{
    Reply reply = ask(line);
    const s32 error = reply.error;
    done(&reply);
    return error;
}

// What a tool said, and how many pictures came with it.
static char Said[32 * 1024];
static s32 Pictures;

// `args` is JSON with ' for ". True when the tool did it.
static bool tool(const char* name, const char* args)
{
    static char line[16 * 1024];
    const s32 size = snprintf(line, sizeof line, "{'jsonrpc':'2.0','id':7,'method':'tools/call','params':{'name':'%s','arguments':{%s}}}", name, args);
    assert(size > 0 && size < (s32)sizeof line);

    for(char* c = line; *c; c++)
        if(*c == '\'')
            *c = '"';

    Reply reply = ask(line);
    assert(reply.result >= 0);

    const s32 content = jdoc_member(&reply.json, reply.result, "content");
    char* text = jdoc_string(&reply.json, jdoc_member(&reply.json, jdoc_item(&reply.json, content, 0), "text"));
    assert(text);
    snprintf(Said, sizeof Said, "%s", text);
    free(text);

    Pictures = jdoc_size(&reply.json, content) - 1;

    for(s32 i = 1; i <= Pictures; i++)
    {
        s32 length = 0;
        const char* data = jdoc_raw(&reply.json, jdoc_member(&reply.json, jdoc_item(&reply.json, content, i), "data"), &length);

        // the first bytes of a PNG, in base 64
        assert(length > 60 && length % 4 == 0 && !strncmp(data, "iVBORw0KGgo", 11));
    }

    const bool ok = !jdoc_true(&reply.json, jdoc_member(&reply.json, reply.result, "isError"));
    done(&reply);
    return ok;
}

static bool said(const char* text)
{
    if(strstr(Said, text))
        return true;

    printf("not in the answer: %s\n--\n%s\n", text, Said);
    return false;
}

// --- The tests ----------------------------------------------------------------

#define META "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}"

static void testJson(void)
{
    static const char Text[] = "{\"a\":[1,{\"b\":2},\"x\\ty\"],\"c\":{\"d\":true},\"e\":\"\\u00e9\\ud83d\\ude00\\ud800\\u0000\",\"n\":null,\"f\":-2.7}";
    JDoc json;

    assert(jdoc_parse(&json, Text, sizeof Text - 1));

    const s32 list = jdoc_member(&json, 0, "a");
    assert(jdoc_kind(&json, list) == JDocArray && jdoc_size(&json, list) == 3);
    assert(jdoc_int(&json, jdoc_item(&json, list, 0), 9) == 1);
    assert(jdoc_int(&json, jdoc_member(&json, jdoc_item(&json, list, 1), "b"), 9) == 2);
    assert(jdoc_item(&json, list, 3) == -1 && jdoc_item(&json, list, -1) == -1);

    // a key of an object inside is not one of the outer
    assert(jdoc_member(&json, 0, "b") == -1 && jdoc_member(&json, 0, "d") == -1);
    assert(jdoc_true(&json, jdoc_member(&json, jdoc_member(&json, 0, "c"), "d")));
    assert(jdoc_kind(&json, jdoc_member(&json, 0, "n")) == JDocNull);
    assert(jdoc_int(&json, jdoc_member(&json, 0, "f"), 9) == -2);

    char* text = jdoc_string(&json, jdoc_item(&json, list, 2));
    assert(!strcmp(text, "x\ty"));
    free(text);

    // an accent, a face in two halves, a half alone and a zero
    text = jdoc_string(&json, jdoc_member(&json, 0, "e"));
    assert(!strcmp(text, "\xc3\xa9\xf0\x9f\x98\x80??"));
    free(text);

    assert(!jdoc_string(&json, list) && !jdoc_string(&json, -1));
    jdoc_free(&json);

    assert(!jdoc_parse(&json, "{\"a\":", 5));
}

static void testProtocol(void)
{
    // the new age: no handshake, and each answer says it is whole
    Reply reply = ask("{\"jsonrpc\":\"2.0\",\"id\":\"q-1\",\"method\":\"server/discover\",\"params\":{" META "}}");
    assert(strstr(reply.text, "\"id\":\"q-1\"") && strstr(reply.text, "\"resultType\":\"complete\""));
    assert(jdoc_size(&reply.json, jdoc_member(&reply.json, reply.result, "supportedVersions")) == 5);
    assert(jdoc_kind(&reply.json, jdoc_member(&reply.json, jdoc_member(&reply.json, reply.result, "capabilities"), "tools")) == JDocObject);
    done(&reply);

    reply = ask("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\",\"params\":{" META "}}");
    const s32 tools = jdoc_member(&reply.json, reply.result, "tools");
    assert(jdoc_size(&reply.json, tools) > 10 && jdoc_int(&reply.json, jdoc_member(&reply.json, reply.result, "ttlMs"), 0) > 0);

    for(s32 i = 0; i < jdoc_size(&reply.json, tools); i++)
    {
        // what each requires is one of its properties
        const s32 schema = jdoc_member(&reply.json, jdoc_item(&reply.json, tools, i), "inputSchema");
        const s32 properties = jdoc_member(&reply.json, schema, "properties"), required = jdoc_member(&reply.json, schema, "required");
        assert(jdoc_kind(&reply.json, properties) == JDocObject);

        for(s32 r = 0; r < jdoc_size(&reply.json, required); r++)
        {
            char* name = jdoc_string(&reply.json, jdoc_item(&reply.json, required, r));
            assert(jdoc_kind(&reply.json, jdoc_member(&reply.json, properties, name)) == JDocObject);
            free(name);
        }
    }

    done(&reply);

    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2030-01-01\"}}}") == -32022);
    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\"}}}") == -32602);
    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"server/discover\"}") == -32602);

    // the ages before it, and a version nobody knows
    reply = ask("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\",\"capabilities\":{}}}");
    assert(strstr(reply.text, "\"protocolVersion\":\"2025-06-18\"") && !strstr(reply.text, "resultType"));
    done(&reply);

    reply = ask("{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"1999-01-01\"}}");
    assert(strstr(reply.text, "\"protocolVersion\":\"2025-11-25\""));
    done(&reply);

    assert(!mcp_answer(Server, "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"));
    assert(!mcp_answer(Server, "\r\n"));
    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}") == 0);

    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"nope\"}") == -32601);
    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"nope\"}}") == -32602);
    assert(errorOf("{\"jsonrpc\":") == -32700);
    assert(errorOf("[]") == -32600);
    assert(errorOf("{\"jsonrpc\":\"2.0\",\"id\":1}") == -32600);
}

static void testPaths(void)
{
    static const char* const Out[] = {"../a.tico", "/a.tico", ".local/a.tico", "x/../a.tico", "x//a.tico", "a.txt", "C:/a.tico", "x\\\\a.tico", ""};

    for(s32 i = 0; i < COUNT_OF(Out); i++)
    {
        char args[64];
        snprintf(args, sizeof args, "'cart':'%s'", Out[i]);
        assert(!tool("cart_new", args) && said("has to be the path"));
    }

    assert(!tool("cart_info", "'cart':'none.tico'") && said("There is no cart none.tico"));
    assert(!tool("cart_info", "") && said("has to be the path"));
    assert(!fs_exists("a.tico"));
}

static void testFiles(void)
{
    assert(tool("cart_new", "'cart':'games/a.tico','title':'Seeds','empty':true") && said("-- title:   Seeds\n") && said("-- clock: 3.58\n"));
    assert(!tool("cart_new", "'cart':'games/a.tico'") && said("is there already"));
    assert(!tool("cart_new", "'cart':'b.tico','language':'klingon'") && said("lua55"));
    assert(tool("cart_list", "") && !strcmp(Said, "games/a.tico\n"));

    assert(tool("file_write", "'cart':'games/a.tico','file':'e.lua','text':'local M = {}\\r\\nfunction M.go()\\n  boom()\\nend\\nreturn M\\n'"));
    assert(tool("file_read", "'cart':'games/a.tico','file':'e.lua','from':2,'lines':2") && said("e.lua, lines 2 to 3 of 5:\nfunction M.go()\n  boom()\n") && !strstr(Said, "end"));
    assert(!tool("file_read", "'cart':'games/a.tico','file':'x.lua'") && said("It has: main.lua e.lua"));

    // an edit wants the text there, and once
    assert(!tool("file_edit", "'cart':'games/a.tico','file':'e.lua','old':'nope','new':''") && said("does not have"));
    assert(!tool("file_edit", "'cart':'games/a.tico','file':'e.lua','old':'M','new':'N'") && said("3 times"));
    assert(tool("file_edit", "'cart':'games/a.tico','file':'e.lua','old':'M','new':'Mod','all':true"));
    assert(tool("file_read", "'cart':'games/a.tico','file':'e.lua'") && said("local Mod = {}\nfunction Mod.go()\n"));

    assert(!tool("file_write", "'cart':'games/a.tico','file':'../x.lua','text':''") && said("does not fit a file"));
    assert(!tool("file_write", "'cart':'games/a.tico','text':'-- @@@ file: z.lua\\n'") && said("starts another file"));
    assert(!tool("file_delete", "'cart':'games/a.tico','file':'main.lua'"));

    // the line of an error is the one of its file
    assert(tool("file_edit", "'cart':'games/a.tico','old':'-- lua:     5.5\\n','new':'-- lua:     5.5\\nlocal e = require \\\"e\\\"\\nlocal t = 0\\nfunction TIC()\\n  cls(2) t = t + 1 trace(\\\"tick\\\")\\n  if t == 3 then e.go() end\\nend\\n'"));
    assert(!tool("run", "'cart':'games/a.tico','frames':9") && said("frame 3 of 9") && said("in e.lua, line 3") && said("boom") && said("tick  (3 times)"));
    assert(Pictures == 1);

    assert(tool("file_delete", "'cart':'games/a.tico','file':'e.lua'"));
    assert(tool("cart_undo", "'cart':'games/a.tico'") && tool("cart_info", "'cart':'games/a.tico'") && said("e.lua: 5 lines"));

    // the language goes with its line, and that is said
    assert(tool("file_write", "'cart':'games/a.tico','text':'// script: js\\nfunction TIC(){ cls(1) }\\n'") && said("Careful: the cart was in lua55 and is in js now"));
    assert(tool("run", "'cart':'games/a.tico','frames':5,'shots':[]") && said("It ran 5 frames") && !Pictures);
}

static void testDrawings(void)
{
    assert(tool("cart_new", "'cart':'d.tico','empty':true"));

    assert(tool("sprite_write", "'cart':'d.tico','id':256,'flags':5,'rows':['0123456789abcdef','................','................','................','................','................','................','f..............1']"));
    assert(tool("sprite_read", "'cart':'d.tico','id':256,'w':2") && said("0123456789abcdef\n0000000000000000\n") && said("f000000000000001\n") && said("flags: 5 5") && Pictures == 1);

    assert(!tool("sprite_write", "'cart':'d.tico','id':0,'rows':['0123']") && said("multiples of 8"));
    assert(!tool("sprite_write", "'cart':'d.tico','id':0,'rows':['01234567','0']") && said("same length"));
    assert(!tool("sprite_write", "'cart':'d.tico','id':0,'rows':['0123456z','00000000','00000000','00000000','00000000','00000000','00000000','00000000']") && said("\"z\""));
    assert(!tool("sprite_read", "'cart':'d.tico','id':15,'w':2") && !tool("sprite_read", "'cart':'d.tico','id':250,'h':2") && !tool("sprite_read", "'cart':'d.tico','id':512"));

    assert(tool("map_write", "'cart':'d.tico','x':1,'y':2,'rows':['1 2','3 .'],'w':3,'h':3"));
    assert(tool("map_read", "'cart':'d.tico','x':0,'y':2,'w':5,'h':3") && said("0 1 2 1 0\n0 3 0 3 0\n0 1 2 1 0\n"));
    assert(!tool("map_write", "'cart':'d.tico','x':239,'y':0,'rows':['1 2']") && !tool("map_write", "'cart':'d.tico','x':0,'y':0,'rows':['256']"));
    assert(!tool("map_read", "'cart':'d.tico','x':230"));

    assert(tool("palette_write", "'cart':'d.tico','first':2,'colors':['#ff8800','00FF01']") && !tool("palette_write", "'cart':'d.tico','colors':['red']"));
    assert(tool("cart_info", "'cart':'d.tico'") && said("2=#ff8800 3=#00ff01") && said("sprites with a drawing: 256-257\n") && said("map: used from 1,2 to 3,4"));
}

static void testSounds(void)
{
    assert(tool("cart_new", "'cart':'s.tico','empty':true"));

    // what is read is what is written, and it can be written back
    static const char Sounds[] = "'waves':[{'id':5,'values':'0123456789abcdef0123456789abcdef'}],"
                                 "'sfx':[{'id':63,'note':'F#3','speed':-4,'volume':[15,7,0],'wave':[5],'arpeggio':[0,4,7],'pitch':[-8,7],'down':true,'loops':{'volume':[1,2]}}],"
                                 "'patterns':[{'id':60,'rows':['C-4 05','','stop','A#8 63 V42','M88']}],"
                                 "'tracks':[{'id':7,'tempo':200,'speed':4,'rows':32,'frames':[[60,0,0,1],[0,2,0,0]]}]";
    static const char* const Read[] = {
        "{\"id\":5,\"values\":\"0123456789abcdef0123456789abcdef\"}",
        "{\"id\":63,\"note\":\"F#3\",\"speed\":-4,\"volume\":[15,7,0],\"wave\":[5],\"arpeggio\":[0,4,7],\"pitch\":[-8,7],\"down\":true,\"loops\":{\"volume\":[1,2]}}",
        "{\"id\":60,\"rows\":[\"C-4 05\",\"\",\"stop\",\"A#8 63 V42\",\"M88\"]}",
        "{\"id\":7,\"tempo\":200,\"speed\":4,\"rows\":32,\"frames\":[[60,0,0,1],[0,2,0,0]]}",
    };
    char args[2048];
    snprintf(args, sizeof args, "'cart':'s.tico',%s", Sounds);

    assert(tool("sound_write", args) && tool("sound_read", "'cart':'s.tico'"));

    for(s32 i = 0; i < COUNT_OF(Read); i++)
        assert(said(Read[i]));

    assert(!tool("sound_write", "'cart':'s.tico'"));
    assert(!tool("sound_write", "'cart':'s.tico','sfx':[{'id':64}]") && !tool("sound_write", "'cart':'s.tico','sfx':[{'id':1,'volume':[16]}]"));
    assert(!tool("sound_write", "'cart':'s.tico','sfx':[{'id':1,'note':'H-4'}]"));
    assert(!tool("sound_write", "'cart':'s.tico','patterns':[{'id':1,'rows':['C-4']}]") && !tool("sound_write", "'cart':'s.tico','patterns':[{'id':0,'rows':[]}]"));

    // and a cart that was refused is as it was
    assert(tool("cart_info", "'cart':'s.tico'") && said("sfx: 63\n") && said("music patterns: 60\n") && said("music tracks: 7\n"));
}

static void testRun(void)
{
    assert(tool("cart_new", "'cart':'r.tico','language':'lua'"));
    assert(tool("file_write", "'cart':'r.tico','text':'-- script: lua\\n-- clock: 3.58\\nn = 0\\nfunction TIC()\\n n = n + 1\\n cls(n)\\n for i = 1, n * 1000 do end\\n if btn(3) then trace(n..\\\" right\\\") end\\n if btnp(12) then trace(n..\\\" second\\\") end\\n if keyp(48) then trace(n..\\\" space \\\"..time()) end\\n local x, y, l = mouse()\\n if l then trace(n..\\\" click \\\"..x..\\\" \\\"..y) end\\nend\\n'"));

    assert(tool("run", "'cart':'r.tico','frames':8,'shots':[2,4,8],'scale':1,'input':[{'from':3,'to':4,'buttons':['right']},{'from':5,'buttons':['a'],'player':2},{'from':6,'keys':['space'],'mouse':{'x':100,'y':50,'left':true}}]"));
    assert(said("3 right\n4 right\n5 second\n") && said("6 click 100 50\n") && Pictures == 3);
    // time is the frames', so it is the same on every machine
    assert(said("6 space 83.3") || said("6 space 100"));
    assert(said("Clock: at most "));

    assert(!tool("run", "'cart':'r.tico','frames':0") && !tool("run", "'cart':'r.tico','frames':99999"));
    assert(!tool("run", "'cart':'r.tico','input':[{'from':1,'buttons':['jump']}]") && !tool("run", "'cart':'r.tico','input':[{'from':1,'keys':['nokey']}]"));
}

static void testUndo(void)
{
    assert(tool("cart_new", "'cart':'u.tico','empty':true"));
    assert(!tool("cart_undo", "'cart':'u.tico'"));

    for(s32 i = 0; i < BACKUP_COPIES + 5; i++)
    {
        char args[96];
        snprintf(args, sizeof args, "'cart':'u.tico','file':'n.txt','text':'%d'", i);
        assert(tool("file_write", args));
    }

    assert(copiesOf("u.tico") == BACKUP_COPIES);

    // the newest first, and the oldest are the ones that went
    for(s32 i = 0; i < BACKUP_COPIES; i++)
        assert(tool("cart_undo", "'cart':'u.tico'"));

    assert(tool("file_read", "'cart':'u.tico','file':'n.txt'") && said(":\n4"));
    assert(!tool("cart_undo", "'cart':'u.tico'") && copiesOf("u.tico") == 0);
}

// A TIC that does not return ends with an error on its line, in the languages
// that can be stopped.
static void testLoop(const char* code, s32 line)
{
    tic_cartridge* cart = calloc(1, sizeof *cart);
    assert(cart);
    snprintf(cart->code.data, sizeof cart->code.data, "%s", code);

    static const PlayRequest Request = {.frames = 60, .scale = 1};
    Play* play = play_run(cart, &Request, 1);
    assert(play && play_over(play));

    const PlayResult* result = play_result(play);
    assert(result->late && result->frame == 2);
    assert(strstr(mtext_string(&result->error), line ? "did not end in time" : "interrupted"));
    assert(!line || result->line == line);

    play_free(play);
    free(cart);
}

static void testHelp(void)
{
    assert(tool("help", "") && said("\nspr(id x y") && said("\"vpu\""));
    assert(tool("help", "'topic':'spr'") && said("spr(id x y"));
    assert(tool("help", "'topic':'files'") && said("@@@ file: enemy.lua"));
    assert(tool("help", "'topic':'c'") && said("wasm-ld"));
    assert(tool("help", "'topic':'keys'") && said("48 SPACE"));
    assert(!tool("help", "'topic':'nope'"));
}

int main(void)
{
    fs_mkdir("mcp-test-files");
    wipe();

    Server = mcp_new(FOLDER, FOLDER);
    assert(Server);

    testJson();
    testProtocol();
    testPaths();
    testFiles();
    testDrawings();
    testSounds();
    testRun();
    testUndo();
    testHelp();

    testLoop("-- script: lua\nn = 0\nfunction TIC()\n n = n + 1\n while n > 1 do pcall(cls) end\nend\n", 5);
    testLoop("// script: js\nlet n = 0\nfunction TIC() {\n n++\n while(n > 1);\n}\n", 0);

    mcp_free(Server);
    wipe();

    printf("mcp-test: OK\n");
    return 0;
}
