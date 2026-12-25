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

#include "gitlink.h"

#include "fs.h"
#include "paths.h"
#include "threads.h"
#include "tools.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(_WIN32)
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define GIT_FOLDER   TIC_LOCAL "git/"
#define GIT_SETTINGS TIC_LOCAL "git.txt"

enum
{
    SERVERS = 8,
    HOST = 64,
};

struct tic_gitlink
{
    struct tic_fs* fs;
    bool local;

    char name[GITLINK_NAME];
    char email[GITLINK_NAME];

    struct
    {
        char host[HOST];
        char token[GITLINK_TOKEN];
    } servers[SERVERS];
    s32 count;

    char url[GITLINK_URL];
    char host[HOST];
    tic_git* git;

    // the job: its thread has git while it runs, and says so when it ends
    gitlink_job job;
    Thread thread;
    Lock lock;
    Signal signal;
    bool ended;
    bool done;
    char token[GITLINK_TOKEN];
    char branch[TIC_GIT_BRANCH];
    tic_git_result result;
};

// --- The settings -------------------------------------------------------------

// A line per setting, "name Davi", "token github.com abc": nothing in them
// needs quoting, for none may have a line break.
static void saveSettings(tic_gitlink* link)
{
    char text[SERVERS * (HOST + GITLINK_TOKEN + 16) + 2 * GITLINK_NAME + 32];
    s32 size = snprintf(text, sizeof text, "name %s\nemail %s\n", link->name, link->email);

    for(s32 i = 0; i < link->count; i++)
        size += snprintf(text + size, sizeof text - size, "token %s %s\n", link->servers[i].host, link->servers[i].token);

    tic_fs_makedir(link->fs, "/" TIC_LOCAL);

#if !defined(_WIN32)
    // for its owner's eyes, from before there is a token in it
    const s32 file = open(tic_fs_pathroot(link->fs, GIT_SETTINGS), O_WRONLY | O_CREAT, S_IRUSR | S_IWUSR);

    if(file >= 0)
    {
        fchmod(file, S_IRUSR | S_IWUSR);
        close(file);
    }
#endif

    tic_fs_saveroot(link->fs, GIT_SETTINGS, text, size, true);
}

static void loadSettings(tic_gitlink* link)
{
    s32 size = 0;
    char* text = tic_fs_loadroot(link->fs, GIT_SETTINGS, &size);

    if(!text)
        return;

    for(s32 at = 0; at < size;)
    {
        char line[HOST + GITLINK_TOKEN + 16];
        s32 end = at;

        while(end < size && text[end] != '\n')
            end++;

        const s32 length = end - at;

        if(length < (s32)sizeof line)
        {
            memcpy(line, text + at, length);
            line[length] = '\0';

            if(strncmp(line, "name ", 5) == 0)
                snprintf(link->name, sizeof link->name, "%.*s", GITLINK_NAME - 1, line + 5);
            else if(strncmp(line, "email ", 6) == 0)
                snprintf(link->email, sizeof link->email, "%.*s", GITLINK_NAME - 1, line + 6);
            else if(strncmp(line, "token ", 6) == 0 && link->count < SERVERS)
            {
                char* token = strchr(line + 6, ' ');

                if(token && token[1] && token - (line + 6) < HOST && strlen(token + 1) < GITLINK_TOKEN)
                {
                    *token++ = '\0';
                    snprintf(link->servers[link->count].host, HOST, "%.*s", HOST - 1, line + 6);
                    snprintf(link->servers[link->count].token, GITLINK_TOKEN, "%.*s", GITLINK_TOKEN - 1, token);
                    link->count++;
                }
            }
        }

        at = end + 1;
    }

    free(text);
}

static s32 serverOf(const tic_gitlink* link)
{
    for(s32 i = 0; i < link->count; i++)
        if(strcmp(link->servers[i].host, link->host) == 0)
            return i;

    return -1;
}

const char* gitlink_name(const tic_gitlink* link)
{
    return link->name;
}

const char* gitlink_email(const tic_gitlink* link)
{
    return link->email;
}

// One line, with something in it, and none of what git keeps for itself.
static bool plain(const char* text, s32 max)
{
    s32 size = 0;
    bool any = false;

    for(; text[size]; size++)
    {
        const u8 c = (u8)text[size];

        if(c < ' ' || c == 127 || c == '<' || c == '>')
            return false;

        any |= c != ' ';
    }

    return any && size < max;
}

bool gitlink_set_author(tic_gitlink* link, const char* name, const char* email)
{
    if(!plain(name, GITLINK_NAME) || !plain(email, GITLINK_NAME) || strchr(email, ' '))
        return false;

    snprintf(link->name, sizeof link->name, "%s", name);
    snprintf(link->email, sizeof link->email, "%s", email);
    saveSettings(link);
    return true;
}

bool gitlink_has_token(const tic_gitlink* link)
{
    return serverOf(link) >= 0;
}

bool gitlink_set_token(tic_gitlink* link, const char* token)
{
    if(!link->host[0])
        return false;

    s32 index = serverOf(link);

    if(!*token)
    {
        if(index >= 0)
        {
            link->servers[index] = link->servers[--link->count];
            memset(&link->servers[link->count], 0, sizeof link->servers[0]);
            saveSettings(link);
        }

        return true;
    }

    if(!plain(token, GITLINK_TOKEN) || strchr(token, ' '))
        return false;

    if(index < 0)
    {
        // full: the oldest goes
        if(link->count == SERVERS)
        {
            memmove(&link->servers[0], &link->servers[1], sizeof link->servers[0] * (SERVERS - 1));
            link->count--;
        }

        index = link->count++;
    }

    snprintf(link->servers[index].host, HOST, "%s", link->host);
    snprintf(link->servers[index].token, GITLINK_TOKEN, "%s", token);
    saveSettings(link);
    return true;
}

// --- The repository -----------------------------------------------------------

bool gitlink_url_ok(const tic_gitlink* link, const char* url)
{
    const size_t size = strlen(url);

    if(size == 0 || size >= GITLINK_URL)
        return false;

    for(const char* c = url; *c; c++)
        if((u8)*c <= ' ' || (u8)*c >= 127)
            return false;

    if(strncmp(url, "https://", 8) != 0)
        return link->local;

    const char* host = url + 8;
    const size_t length = strcspn(host, "/");

    // a password in the address would go into the cart
    return length > 0 && length < HOST && !memchr(host, '@', length) && host[length] == '/' && host[length + 1];
}

const char* gitlink_url(const tic_gitlink* link)
{
    return link->url;
}

const char* gitlink_host(const tic_gitlink* link)
{
    return link->host;
}

tic_git* gitlink_git(tic_gitlink* link)
{
    return link->job == GITLINK_NOTHING ? link->git : NULL;
}

// How much of the address says which repository it is: https://x/y,
// https://x/y/ and https://x/y.git are one.
static size_t addressSize(const char* url)
{
    size_t length = strlen(url);

    while(length && url[length - 1] == '/')
        length--;

    return length > 4 && strncmp(url + length - 4, ".git", 4) == 0 ? length - 4 : length;
}

bool gitlink_same(const char* a, const char* b)
{
    const size_t length = addressSize(a);
    return length && length == addressSize(b) && strncmp(a, b, length) == 0;
}

// The address as a folder's name: its last letters, to be read by a person,
// and a hash of all of it, to be only its own.
static void folderName(const char* url, char* out, size_t size)
{
    const size_t length = addressSize(url);
    u32 hash = 2166136261u;

    for(size_t i = 0; i < length; i++)
        hash = (hash ^ (u8)url[i]) * 16777619u;

    char name[40];
    size_t from = length > sizeof name - 1 ? length - (sizeof name - 1) : 0;

    if(strncmp(url, "https://", 8) == 0 && from < 8)
        from = 8;

    s32 count = 0;

    for(size_t i = from; i < length; i++)
        name[count++] = isalnum((u8)url[i]) || url[i] == '-' ? url[i] : '_';

    name[count] = '\0';
    snprintf(out, size, "%s-%08x", name, hash);
}

bool gitlink_open(tic_gitlink* link, const char* url, tic_git_result* result)
{
    memset(result, 0, sizeof *result);

    if(link->job != GITLINK_NOTHING)
        return false;

    if(link->git && url && strcmp(url, link->url) == 0)
        return true;

    tic_git_close(link->git);
    link->git = NULL;
    link->url[0] = link->host[0] = '\0';

    if(!url || !*url)
        return true;

    if(!gitlink_url_ok(link, url))
    {
        snprintf(result->error, sizeof result->error, "not an https:// address: %.100s", url);
        return false;
    }

    char name[64], path[128];
    folderName(url, name, sizeof name);
    snprintf(path, sizeof path, GIT_FOLDER "%s", name);

    tic_git* git = tic_git_open(tic_fs_pathroot(link->fs, path), result);

    if(!git)
        return false;

    if(!tic_git_remote(git, url, link->local, result))
    {
        tic_git_close(git);
        return false;
    }

    link->git = git;
    snprintf(link->url, sizeof link->url, "%s", url);

    if(strncmp(url, "https://", 8) == 0)
        snprintf(link->host, sizeof link->host, "%.*s", (s32)strcspn(url + 8, "/"), url + 8);
    else
        snprintf(link->host, sizeof link->host, "local");

    return true;
}

// --- The jobs -----------------------------------------------------------------

static THREAD_RESULT work(void* data)
{
    tic_gitlink* link = data;

    const bool done = link->job == GITLINK_PULL   ? tic_git_fetch(link->git, link->token, &link->result)
                      : link->job == GITLINK_PUSH ? tic_git_push(link->git, link->token, &link->result)
                                                  : tic_git_delete_there(link->git, link->branch, link->token, &link->result);

    lockTake(&link->lock);
    link->done = done;
    link->ended = true;
    lockGive(&link->lock);

    return THREAD_RETURN;
}

bool gitlink_start(tic_gitlink* link, gitlink_job job, const char* branch)
{
    if(link->job != GITLINK_NOTHING || !link->git || job == GITLINK_NOTHING)
        return false;

    const s32 server = serverOf(link);
    snprintf(link->token, sizeof link->token, "%s", server >= 0 ? link->servers[server].token : "");
    snprintf(link->branch, sizeof link->branch, "%s", branch ? branch : "");

    link->ended = link->done = false;
    link->job = job;

    if(!threadStart(&link->thread, work, link))
    {
        link->job = GITLINK_NOTHING;
        return false;
    }

    return true;
}

gitlink_job gitlink_running(const tic_gitlink* link)
{
    return link->job;
}

gitlink_job gitlink_take(tic_gitlink* link, tic_git_result* result, bool* done)
{
    if(link->job == GITLINK_NOTHING)
        return GITLINK_NOTHING;

    lockTake(&link->lock);
    const bool ended = link->ended;
    lockGive(&link->lock);

    if(!ended)
        return GITLINK_NOTHING;

    threadJoin(link->thread);
    memset(link->token, 0, sizeof link->token);

    const gitlink_job job = link->job;
    link->job = GITLINK_NOTHING;
    *result = link->result;
    *done = link->done;

    return job;
}

tic_gitlink* gitlink_create(struct tic_fs* fs, bool local)
{
    tic_gitlink* link = calloc(1, sizeof *link);

    if(link)
    {
        link->fs = fs;
        link->local = local;
        lockInit(&link->lock, &link->signal);
        loadSettings(link);
    }

    return link;
}

void gitlink_close(tic_gitlink* link)
{
    if(!link)
        return;

    if(link->job != GITLINK_NOTHING)
    {
        tic_git_result result;
        bool done;

        // the thread still has all of it
        if(gitlink_take(link, &result, &done) == GITLINK_NOTHING)
            return;
    }

    tic_git_close(link->git);
    lockFree(&link->lock, &link->signal);
    free(link);
}
