/* The login by a code without a screen or a server: the questions it makes, in
 * order and in time, and what each answer does with it. The network holds the
 * questions until the test answers them, and the clock is the test's own; no
 * socket is opened.
 *
 * Target git-login-test in cmake/tests.cmake; `ctest -R git-login` runs it.
 */
#include "studio/gitlogin.h"
#include "studio/net.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#define COUNT(x) (s32)(sizeof(x) / sizeof((x)[0]))

#define REPO  "https://github.com/me/game.git"
#define CODE  "https://github.com/login/device/code"
#define TOKEN "https://github.com/login/oauth/access_token"
#define ID    "client_id=Ov23li4hpGqUZbn7zk2c&"

typedef struct
{
    bool held;
    net_method method;
    char url[256];
    const char* body; // the asker's, which has to stay good
    s32 size;
    char accept[64];
    char type[64];
    net_request_callback callback;
    void* calldata;
} Question;

static Question Asked[4];
static bool Offline; // the answer comes inside the call, as it does with no network at all

static tic_gitlogin* Login;
static s64 Now = 1000000;

void tic_net_request(tic_net* net, net_method method, const char* url, const net_header* headers, s32 headersCount, const void* body, s32 bodySize, net_request_callback callback, void* calldata)
{
    (void)net;

    if(Offline)
    {
        callback(&(net_request_data){.type = net_request_error, .error = {.code = -1}, .calldata = calldata, .url = url});
        return;
    }

    for(s32 i = 0; i < COUNT(Asked); i++)
        if(!Asked[i].held)
        {
            Question* question = &Asked[i];
            *question = (Question){.held = true, .method = method, .body = body, .size = bodySize, .callback = callback, .calldata = calldata};
            snprintf(question->url, sizeof question->url, "%s", url);

            for(s32 h = 0; h < headersCount; h++)
                snprintf(strcmp(headers[h].name, "Accept") == 0 ? question->accept : question->type, sizeof question->type, "%s", headers[h].value);

            return;
        }

    assert(!"too many questions at once");
}

static s32 held(void)
{
    s32 count = 0;

    for(s32 i = 0; i < COUNT(Asked); i++)
        count += Asked[i].held;

    return count;
}

// The only question there is, for this address.
static Question* asked(const char* url)
{
    assert(held() == 1 && Asked[0].held && strcmp(Asked[0].url, url) == 0);
    return &Asked[0];
}

static void answer(Question* question, s32 status, const char* text)
{
    assert(question->held);
    question->callback(&(net_request_data){.type = net_request_progress, .calldata = question->calldata});

    question->held = false;

    // the answer is gone with the callback, and has no end but its size
    char data[1024];
    const s32 size = (s32)strlen(text);
    assert(size < (s32)sizeof data - 1);
    memcpy(data, text, size);
    data[size] = '9';

    question->callback(&(net_request_data){
        .type = status ? net_request_done : net_request_error,
        .done = {.status = status, .size = size, .data = (u8*)data},
        .calldata = question->calldata,
    });

    memset(data, 0, sizeof data);
}

static gitlogin_view look(void)
{
    return gitlogin_look(Login);
}

static void wait(s32 seconds)
{
    Now += seconds;
    gitlogin_update(Login, Now);
}

#define GIVEN(code, page, more) \
    "{\"device_code\":\"3584d83530557fdd1f46af8289938c8ef79f9dc5\",\"user_code\":\"" code "\",\"verification_uri\":\"" page "\"" more "}"

// As far as the code, for a repository that anyone reads or not.
static void begin(bool open)
{
    gitlogin_start(Login, REPO, Now);
    assert(look().state == GITLOGIN_ASKING);
    answer(asked("https://github.com/me/game.git/info/refs?service=git-upload-pack"), open ? 200 : 401, "");
    answer(asked(CODE), 200, GIVEN("WDJB-MJHT", "https://github.com/login/device", ",\"expires_in\":900,\"interval\":5"));
    assert(look().state == GITLOGIN_WAITING && !held());
}

static void failed(const char* why)
{
    assert(look().state == GITLOGIN_FAILED && strstr(look().error, why));
    wait(3600);
    assert(!held() && look().state == GITLOGIN_FAILED);
}

static void testServers(void)
{
    assert(gitlogin_knows(REPO) && gitlogin_knows("https://github.com/me/game"));
    assert(!gitlogin_knows("https://gitlab.com/me/game") && !gitlogin_knows("http://github.com/me/game"));
    assert(!gitlogin_knows("https://github.com.example/me/game") && !gitlogin_knows("https://github.co/me/game"));
    assert(!gitlogin_knows("https://github.com:8443/me/game") && !gitlogin_knows("") && !gitlogin_knows("/tmp/github.com/"));

    gitlogin_start(Login, "https://gitlab.com/me/game", Now);
    failed("no login by a code");
    puts("git login servers ok");
}

static void testApproved(void)
{
    assert(look().state == GITLOGIN_NOTHING || look().state == GITLOGIN_FAILED);

    gitlogin_start(Login, "https://github.com/me/game//", Now);
    Question* question = asked("https://github.com/me/game/info/refs?service=git-upload-pack");
    assert(question->method == net_method_get && !question->size);
    assert(strcmp(look().host, "github.com") == 0 && look().state == GITLOGIN_ASKING);
    answer(question, 200, "001e# service=git-upload-pack\n");

    // anyone reads it: no right over the private ones
    question = asked(CODE);
    assert(question->method == net_method_post && question->size == (s32)strlen(question->body));
    assert(strcmp(question->body, ID "scope=public_repo") == 0);
    assert(strcmp(question->accept, "application/json") == 0);
    assert(strcmp(question->type, "application/x-www-form-urlencoded") == 0);
    answer(question, 200, GIVEN("WDJB-MJHT", "https:\\/\\/github.com\\/login\\/device", ",\"expires_in\":899,\"interval\":5"));

    assert(look().state == GITLOGIN_WAITING && !look().all && look().left == 899);
    assert(strcmp(look().code, "WDJB-MJHT") == 0);
    assert(strcmp(look().page, "https://github.com/login/device") == 0);

    // the server's interval, and never less
    for(s32 i = 0; i < 5; i++)
    {
        wait(1);
        assert(!held() && look().left == 898 - i);
    }

    wait(1);
    question = asked(TOKEN);
    assert(question->method == net_method_post && strcmp(question->accept, "application/json") == 0);
    assert(strcmp(question->body, ID "device_code=3584d83530557fdd1f46af8289938c8ef79f9dc5"
                                     "&grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code") == 0);

    // one question at a time
    wait(10);
    assert(held() == 1);
    answer(question, 200, "{\"error\":\"authorization_pending\",\"error_description\":\"...\",\"error_uri\":\"https://x\"}");
    assert(look().state == GITLOGIN_WAITING && !held());

    // slower when it is asked to: by what it says, or by 5 more
    wait(6);
    answer(asked(TOKEN), 200, "{\"error\":\"slow_down\",\"interval\":10}");
    wait(10);
    assert(!held());
    wait(1);
    answer(asked(TOKEN), 200, "{\"error\":\"slow_down\"}");
    wait(15);
    assert(!held());
    wait(1);

    answer(asked(TOKEN), 200, "{\"access_token\":\"gho_16C7e42F292c6912E7710c838347Ae178B4a\",\"token_type\":\"bearer\",\"scope\":\"public_repo\"}");
    assert(look().state == GITLOGIN_DONE && strcmp(look().token, "gho_16C7e42F292c6912E7710c838347Ae178B4a") == 0);
    wait(100);
    assert(!held() && look().state == GITLOGIN_DONE);

    gitlogin_cancel(Login);
    assert(look().state == GITLOGIN_NOTHING && !*look().token && !*look().code && !*look().page && !look().left);
    puts("git login approved ok");
}

static void testPrivate(void)
{
    // private, not there, or a server that is not well: the code that is asked
    // for can do both
    static const s32 Status[] = {401, 404, 500};

    for(s32 i = 0; i < COUNT(Status); i++)
    {
        gitlogin_start(Login, REPO, Now);
        answer(&Asked[0], Status[i], "Repository not found.");
        assert(strcmp(asked(CODE)->body, ID "scope=repo") == 0);
        assert(look().all);
        answer(&Asked[0], 200, GIVEN("AB12-CD34", "https://github.com/login/device", ""));
        assert(look().state == GITLOGIN_WAITING && look().left == 900);
    }

    // a token of another shape, longer than the ones of today
    char text[1024] = "{\"access_token\":\"";
    char* token = text + strlen(text);
    memset(token, 'a', 600);
    memcpy(token + 100, "._-", 3);
    strcpy(token + 600, "\"}");

    wait(6);
    answer(asked(TOKEN), 200, text);
    assert(look().state == GITLOGIN_DONE && strlen(look().token) == 600 && strncmp(look().token, token, 600) == 0);
    puts("git login private ok");
}

static void testRefused(void)
{
    static const struct
    {
        const char* error;
        const char* text;
    } Ends[] =
        {
            {"access_denied", "refused on the page"},
            {"expired_token", "ran out of time"},
            {"token_expired", "ran out of time"},
            {"incorrect_device_code", "ran out of time"},
            {"unsupported_grant_type", "github.com said: unsupported_grant_type"},
        };

    for(s32 i = 0; i < COUNT(Ends); i++)
    {
        char text[128];
        snprintf(text, sizeof text, "{\"error\":\"%s\",\"error_description\":\"no \\\"way\\\"\"}", Ends[i].error);
        begin(true);
        wait(6);
        answer(asked(TOKEN), i % 2 ? 400 : 200, text);
        failed(Ends[i].text);
    }

    // before there is a code
    static const struct
    {
        s32 status;
        const char* answer;
        const char* text;
    } Codes[] =
        {
            {400, "{\"error\":\"device_flow_disabled\"}", "Device Flow is off"},
            {404, "{\"error\":\"Not Found\"}", "github.com said: Not Found"},
            {500, "<html>", "something else (500)"},
            {200, "", "something else (200)"},
            {200, "device_code=3584&user_code=WDJB-MJHT", "something else (200)"},
            {200, "{\"error\":null}", "something else (200)"},
            // what would be shown or opened as it is
            {200, GIVEN("WDJB MJHT", "https://github.com/login/device", ""), "something else (200)"},
            {200, GIVEN("WDJB-MJHT-WDJB-MJHT", "https://github.com/login/device", ""), "something else (200)"},
            {200, GIVEN("", "https://github.com/login/device", ""), "something else (200)"},
            {200, GIVEN("WDJB-MJHT", "https://github.com.example/login", ""), "something else (200)"},
            {200, GIVEN("WDJB-MJHT", "file:///etc/passwd", ""), "something else (200)"},
            {200, GIVEN("WDJB-MJHT", "https://github.com/login'`$(x)", ""), "something else (200)"},
            {200, "{\"user_code\":\"WDJB-MJHT\",\"verification_uri\":\"https://github.com/login/device\"}", "something else (200)"},
        };

    for(s32 i = 0; i < COUNT(Codes); i++)
    {
        gitlogin_start(Login, REPO, Now);
        answer(&Asked[0], 200, "");
        answer(asked(CODE), Codes[i].status, Codes[i].answer);
        failed(Codes[i].text);
    }

    puts("git login refused ok");
}

static void testNoNetwork(void)
{
    gitlogin_start(Login, REPO, Now);
    answer(&Asked[0], 0, "");
    failed("no answer from github.com");

    gitlogin_start(Login, REPO, Now);
    answer(&Asked[0], 200, "");
    answer(asked(CODE), 0, "");
    failed("no answer from github.com");

    // none at all: the answer comes before the question ends
    Offline = true;
    gitlogin_start(Login, REPO, Now);
    failed("no answer from github.com");
    Offline = false;

    // while the page is open it comes and goes, and answers for others
    begin(false);
    wait(6);
    answer(asked(TOKEN), 0, "");
    wait(6);
    answer(asked(TOKEN), 502, "<html>");
    wait(6);
    answer(asked(TOKEN), 200, "{\"message\":\"later\"}");
    Offline = true;
    wait(6);
    Offline = false;
    assert(look().state == GITLOGIN_WAITING && !held());
    wait(6);
    answer(asked(TOKEN), 200, "{\"access_token\":\"gho_a\"}");
    assert(look().state == GITLOGIN_DONE && strcmp(look().token, "gho_a") == 0);

    // but not for ever
    begin(true);
    Offline = true;
    s32 seconds = 0;

    for(; look().state == GITLOGIN_WAITING && seconds < 2000; seconds++)
        wait(1);

    Offline = false;
    assert(seconds >= 900 && seconds < 910);
    failed("ran out of time");
    puts("git login no network ok");
}

static void testSlowAnswers(void)
{
    // to the first questions: it is over
    gitlogin_start(Login, REPO, Now);
    wait(29);
    assert(look().state == GITLOGIN_ASKING);
    wait(1);
    assert(look().state == GITLOGIN_FAILED && strstr(look().error, "no answer"));
    answer(&Asked[0], 200, "");
    failed("no answer");

    // while it waits: it asks again, and the first one still counts
    begin(true);
    wait(6);
    wait(30);
    assert(held() == 1);
    wait(6);
    assert(held() == 2);
    answer(&Asked[0], 200, "{\"access_token\":\"gho_late\"}");
    assert(look().state == GITLOGIN_DONE && strcmp(look().token, "gho_late") == 0);

    // the second finds no one
    answer(&Asked[1], 200, "{\"error\":\"incorrect_device_code\"}");
    assert(look().state == GITLOGIN_DONE && strcmp(look().token, "gho_late") == 0);
    puts("git login slow answers ok");
}

static void testCancel(void)
{
    begin(false);
    wait(6);
    gitlogin_cancel(Login);
    assert(look().state == GITLOGIN_NOTHING && held() == 1);

    // another attempt: the answers to the one before are not for it
    gitlogin_start(Login, REPO, Now);
    assert(held() == 2 && look().state == GITLOGIN_ASKING);
    answer(&Asked[0], 200, "{\"access_token\":\"gho_old\"}");
    assert(look().state == GITLOGIN_ASKING && !*look().token);
    answer(&Asked[1], 200, "");
    gitlogin_cancel(Login);
    answer(asked(CODE), 200, GIVEN("WDJB-MJHT", "https://github.com/login/device", ""));
    assert(look().state == GITLOGIN_NOTHING && !*look().code);
    wait(600);
    assert(!held());
    puts("git login cancel ok");
}

static void testClock(void)
{
    // put back an hour: the wait is the same
    begin(true);
    wait(3);
    wait(-3600);
    assert(look().left == 897 && !held());
    wait(2);
    assert(!held());
    wait(1);
    answer(asked(TOKEN), 200, "{\"error\":\"authorization_pending\"}");

    // a phone that slept with the page open asks as soon as it is back
    wait(600);
    answer(asked(TOKEN), 200, "{\"error\":\"authorization_pending\"}");
    assert(look().state == GITLOGIN_WAITING && look().left > 250);

    // and once more when the time is over: the server is who knows
    wait(600);
    assert(look().state == GITLOGIN_WAITING && look().left == 0);
    answer(asked(TOKEN), 200, "{\"error\":\"authorization_pending\"}");
    failed("ran out of time");

    begin(true);
    wait(6);
    wait(-1000);
    assert(held() == 1 && look().left == 894);
    wait(29);
    assert(held() == 1);
    wait(1);
    wait(6);
    assert(held() == 2);
    answer(&Asked[0], 0, "");
    answer(&Asked[1], 0, "");
    puts("git login clock ok");
}

int main(void)
{
    Login = gitlogin_create(NULL);
    assert(Login && look().state == GITLOGIN_NOTHING && !*look().host);
    wait(1);
    assert(!held());

    testServers();
    testApproved();
    testPrivate();
    testRefused();
    testNoNetwork();
    testSlowAnswers();
    testCancel();
    testClock();

    gitlogin_close(Login);
    gitlogin_close(NULL);
    puts("git login tests passed");
    return 0;
}
