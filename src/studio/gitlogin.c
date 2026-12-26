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

#include "gitlogin.h"

#include "defines.h"
#include "ext/json.h"
#include "gitlink.h"
#include "net.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    CODE = 16,
    PAGE = 96,
    DEVICE = 128,
    BODY = 384,
    INTERVAL = 5,  // between two questions, when the server does not say
    LIFE = 900,    // of a code, the same
    PATIENCE = 30, // for an answer
};

// Where the program is registered. Its id goes in every copy, and is no
// secret: what a token may do is the person's to say, on the server's page.
typedef struct
{
    const char* host;
    const char* id;
    const char* code;  // the address that gives a code
    const char* token; // and the one that gives the token for it
    const char* open;  // the right to write to what anyone can read
    const char* all;   // and to the private repositories
} Server;

static const Server Servers[] =
    {
        {
            .host = "github.com",
            .id = "Ov23li4hpGqUZbn7zk2c",
            .code = "https://github.com/login/device/code",
            .token = "https://github.com/login/oauth/access_token",
            .open = "public_repo",
            .all = "repo",
        },
};

struct tic_gitlogin
{
    struct tic_net* net;
    gitlogin_state state;
    u32 attempt; // the answers to the ones before are nobody's

    const Server* server;
    bool all;

    char device[DEVICE]; // what the server knows this attempt by
    char code[CODE];
    char page[PAGE];
    char token[GITLINK_TOKEN];
    char error[96];

    bool busy;    // with a question
    s32 interval; // between two of them
    s64 now;
    s64 asked;
    s64 next;
    s64 until; // the code counts
};

// A question, and what it needs until it is answered.
typedef struct
{
    tic_gitlogin* login;
    u32 attempt;
    net_header headers[2];
    char body[BODY];
} Question;

static const char Late[] = "the code ran out of time";

static const Server* serverOf(const char* url)
{
    static const char Https[] = "https://";

    if(strncmp(url, Https, sizeof Https - 1) != 0)
        return NULL;

    const char* host = url + sizeof Https - 1;
    const size_t size = strcspn(host, "/");

    for(s32 i = 0; i < COUNT_OF(Servers); i++)
        if(strlen(Servers[i].host) == size && strncmp(Servers[i].host, host, size) == 0)
            return &Servers[i];

    return NULL;
}

bool gitlogin_knows(const char* url)
{
    return serverOf(url) != NULL;
}

// The attempt is over, one way or another.
static void end(tic_gitlogin* login, gitlogin_state state, const char* error)
{
    login->state = state;
    login->attempt++;
    login->busy = false;
    memset(login->device, 0, sizeof login->device);
    snprintf(login->error, sizeof login->error, "%s", error);
}

static void ask(tic_gitlogin* login, net_method method, const char* url, const char* body, net_request_callback answered)
{
    Question* question = calloc(1, sizeof *question);

    if(!question)
    {
        end(login, GITLOGIN_FAILED, "no memory for it");
        return;
    }

    question->login = login;
    question->attempt = login->attempt;
    question->headers[0] = (net_header){"Accept", "application/json"};
    question->headers[1] = (net_header){"Content-Type", "application/x-www-form-urlencoded"};
    snprintf(question->body, sizeof question->body, "%s", body);

    login->busy = true;
    login->asked = login->now;

    if(*body)
        tic_net_request(login->net, method, url, question->headers, COUNT_OF(question->headers),
                        question->body, (s32)strlen(question->body), answered, question);
    else
        tic_net_request(login->net, method, url, NULL, 0, NULL, 0, answered, question);
}

// Whose answer it is: NULL for one that is still on its way, or that comes
// after its attempt was over.
static tic_gitlogin* ownerOf(const net_request_data* answer)
{
    if(answer->type == net_request_progress)
        return NULL;

    Question* question = answer->calldata;
    tic_gitlogin* login = question->login->attempt == question->attempt ? question->login : NULL;
    free(question);

    if(login)
        login->busy = false;

    return login;
}

static bool parsed(const net_request_data* answer)
{
    return answer->type == net_request_done && answer->done.data && answer->done.size > 0 &&
           json_parse((const char*)answer->done.data, answer->done.size);
}

// A text of the answer, when it is there, fits, and has nothing but letters,
// digits and these marks.
static bool take(const char* name, const char* marks, char* out, s32 size)
{
    bool good = json_has(name, 0) && json_string(name, 0, out, size) && (s32)strlen(out) < size - 1;
    char* to = out;

    for(const char* c = out; good && *c; c++)
    {
        // a slash may come as "\/"
        if(*c == '\\')
            continue;

        good = isalnum((u8)*c) || strchr(marks, *c) != NULL;
        *to++ = *c;
    }

    *(good ? to : out) = '\0';
    return out[0] != '\0';
}

// A number of seconds of the answer, no less than this many.
static s32 seconds(const char* name, s32 otherwise, s32 least)
{
    return json_has(name, 0) ? CLAMP(json_int(name, 0), least, LIFE * 4) : otherwise;
}

static bool takeError(char* out, s32 size)
{
    return take("error", "_-. ", out, size);
}

static void noAnswer(tic_gitlogin* login)
{
    char text[96];
    snprintf(text, sizeof text, "no answer from %s: is there a network?", login->server->host);
    end(login, GITLOGIN_FAILED, text);
}

// The answer is no: in words of here for what a person can do something about,
// in the server's own for the rest.
static void refused(tic_gitlogin* login, const net_request_data* answer)
{
    static const struct
    {
        const char* error;
        const char* text;
    } Known[] =
        {
            {"access_denied", "it was refused on the page"},
            {"expired_token", Late},
            {"token_expired", Late},
            {"incorrect_device_code", Late},
            {"device_flow_disabled", "Device Flow is off in the app's page there"},
        };

    char error[48], text[96];

    if(parsed(answer) && takeError(error, sizeof error))
    {
        snprintf(text, sizeof text, "%s said: %s", login->server->host, error);

        for(s32 i = 0; i < COUNT_OF(Known); i++)
            if(strcmp(error, Known[i].error) == 0)
                snprintf(text, sizeof text, "%s", Known[i].text);
    }
    else
        snprintf(text, sizeof text, "%s answered something else (%d)", login->server->host, answer->done.status);

    end(login, GITLOGIN_FAILED, text);
}

// No token yet: there will be another question, while the code counts.
static void later(tic_gitlogin* login)
{
    // a second more, for the clock has no fractions and the server does
    login->next = login->now + login->interval + 1;

    if(login->now >= login->until)
        end(login, GITLOGIN_FAILED, Late);
}

static void onToken(const net_request_data* answer)
{
    tic_gitlogin* login = ownerOf(answer);

    if(!login)
        return;

    // no answer, or one that is not the server's: the network of a phone comes
    // and goes while the page is open, and the code is still good
    if(!parsed(answer))
    {
        later(login);
        return;
    }

    if(take("access_token", "-_.~+/=", login->token, sizeof login->token))
    {
        end(login, GITLOGIN_DONE, "");
        return;
    }

    char error[48];

    if(!takeError(error, sizeof error) || strcmp(error, "authorization_pending") == 0)
        later(login);
    else if(strcmp(error, "slow_down") == 0)
    {
        login->interval = seconds("interval", login->interval + INTERVAL, login->interval);
        later(login);
    }
    else
        refused(login, answer);
}

static void onCode(const net_request_data* answer)
{
    tic_gitlogin* login = ownerOf(answer);

    if(!login)
        return;

    if(answer->type == net_request_error)
    {
        noAnswer(login);
        return;
    }

    // the page is opened as it is, so it can only be one of the server's
    if(parsed(answer) && take("device_code", "-_.~", login->device, sizeof login->device) &&
       take("user_code", "-", login->code, sizeof login->code) &&
       take("verification_uri", "-_.~:/?=", login->page, sizeof login->page) &&
       serverOf(login->page) == login->server)
    {
        login->state = GITLOGIN_WAITING;
        login->interval = seconds("interval", INTERVAL, INTERVAL);
        login->until = login->now + seconds("expires_in", LIFE, 0);
        later(login);
    }
    else
        refused(login, answer);
}

static void onRepository(const net_request_data* answer)
{
    tic_gitlogin* login = ownerOf(answer);

    if(!login)
        return;

    if(answer->type == net_request_error)
    {
        noAnswer(login);
        return;
    }

    char body[BODY];
    login->all = answer->done.status != 200;
    snprintf(body, sizeof body, "client_id=%s&scope=%s", login->server->id, login->all ? login->server->all : login->server->open);
    ask(login, net_method_post, login->server->code, body, onCode);
}

void gitlogin_start(tic_gitlogin* login, const char* url, s64 now)
{
    gitlogin_cancel(login);

    login->server = serverOf(url);
    login->now = now;

    if(!login->server)
    {
        end(login, GITLOGIN_FAILED, "this server has no login by a code");
        return;
    }

    login->state = GITLOGIN_ASKING;

    // a repository that anyone reads needs less from the person: the question
    // is git's own first one, with no login
    char address[GITLINK_URL + 48];
    s32 size = (s32)strlen(url);

    while(size && url[size - 1] == '/')
        size--;

    snprintf(address, sizeof address, "%.*s/info/refs?service=git-upload-pack", size, url);
    ask(login, net_method_get, address, "", onRepository);
}

void gitlogin_cancel(tic_gitlogin* login)
{
    end(login, GITLOGIN_NOTHING, "");
    memset(login->token, 0, sizeof login->token);
    login->code[0] = login->page[0] = '\0';
    login->until = 0;
}

void gitlogin_update(tic_gitlogin* login, s64 now)
{
    // a clock that was put back takes the times with it
    const s64 back = MIN(now - login->now, 0);
    login->asked += back;
    login->next += back;
    login->until += back;
    login->now = now;

    // an answer that takes too long is not waited for; one with the token
    // still counts when it comes
    if(login->busy && now - login->asked >= PATIENCE)
    {
        login->busy = false;

        if(login->state == GITLOGIN_ASKING)
            noAnswer(login);
        else
            later(login);
    }

    if(login->state == GITLOGIN_WAITING && !login->busy && now >= login->next)
    {
        // the last of it is "urn:ietf:params:oauth:grant-type:device_code"
        char body[BODY];
        snprintf(body, sizeof body, "client_id=%s&device_code=%s&grant_type=urn%%3Aietf%%3Aparams%%3Aoauth%%3Agrant-type%%3Adevice_code",
                 login->server->id, login->device);
        ask(login, net_method_post, login->server->token, body, onToken);
    }
}

gitlogin_view gitlogin_look(const tic_gitlogin* login)
{
    return (gitlogin_view){
        .state = login->state,
        .host = login->server ? login->server->host : "",
        .code = login->code,
        .page = login->page,
        .left = (s32)MAX(login->until - login->now, 0),
        .all = login->all,
        .token = login->token,
        .error = login->error,
    };
}

tic_gitlogin* gitlogin_create(struct tic_net* net)
{
    tic_gitlogin* login = calloc(1, sizeof *login);

    if(login)
        login->net = net;

    return login;
}

void gitlogin_close(tic_gitlogin* login)
{
    if(login)
        gitlogin_cancel(login);

    free(login);
}
