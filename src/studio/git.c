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

#include "git.h"

#include "tools.h"

#include <git2.h>
#include <git2/sys/errors.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__linux__)
#include <sys/stat.h>
#endif

// A piece of a file being merged: text that is settled, or a clash.
typedef struct
{
    char* text;
    s32 size;
    s32 clash; // -1 for settled text
} Segment;

typedef struct
{
    char path[TIC_TREE_PATH];
    u32 mode;
    Segment* segments;
    s32 count;
} Merged;

// A pull that stopped at a conflict, until every clash has a side.
typedef struct
{
    git_index* index;
    git_oid ours;
    git_oid theirs;

    Merged files[TIC_GIT_CONFLICTS];
    s32 count;

    tic_git_clash* clashes;
    s32 clashCount;
    bool failed;
} Merge;

struct tic_git
{
    git_repository* repo;
    Merge* merge;
};

static const char Branch[] = "refs/heads/main";
static const char Tracking[] = "refs/remotes/origin/main";

static void clear(tic_git_result* result)
{
    memset(result, 0, sizeof *result);
}

// libgit2's last error, after what failed.
static bool fail(tic_git_result* result, const char* what)
{
    const git_error* error = git_error_last();
    snprintf(result->error, sizeof result->error, "%s: %s", what, error && error->message ? error->message : "unknown error");
    return false;
}

static bool allowed(const char* url, bool local, tic_git_result* result)
{
    if(strncmp(url, "https://", 8) == 0 || local)
        return true;

    snprintf(result->error, sizeof result->error, "only https:// addresses: %s", url);
    return false;
}

#if defined(__linux__)
// mbedTLS knows no certificates of its own: the system's, wherever this one
// keeps them.
static void findCertificates(void)
{
    const char* file = getenv("SSL_CERT_FILE");

    if(file && *file && git_libgit2_opts(GIT_OPT_SET_SSL_CERT_LOCATIONS, file, NULL) == 0)
        return;

    static const struct
    {
        const char* path;
        bool folder;
    } Places[] =
        {
#if defined(__ANDROID__)
            {"/apex/com.android.conscrypt/cacerts", true},
            {"/system/etc/security/cacerts", true},
#else
            {"/etc/ssl/certs/ca-certificates.crt", false},
            {"/etc/pki/tls/certs/ca-bundle.crt", false},
            {"/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem", false},
            {"/etc/ssl/ca-bundle.pem", false},
            {"/etc/ssl/cert.pem", false},
            {"/etc/ssl/certs", true},
#endif
        };

    for(s32 i = 0; i < COUNT_OF(Places); i++)
    {
        struct stat info;

        if(stat(Places[i].path, &info) == 0 &&
           git_libgit2_opts(GIT_OPT_SET_SSL_CERT_LOCATIONS, Places[i].folder ? NULL : Places[i].path, Places[i].folder ? Places[i].path : NULL) == 0)
            break;
    }
}
#endif

static void start(void)
{
    static bool started;

    if(started)
        return;

    started = true;
    git_libgit2_init();

    // The repositories are TIC-80's own: the person's git settings (an ssh://
    // in place of https://, hooks, signing) are not for them, and a folder on
    // a shared or an sd card may belong to another user.
    for(s32 level = GIT_CONFIG_LEVEL_PROGRAMDATA; level <= GIT_CONFIG_LEVEL_GLOBAL; level++)
        git_libgit2_opts(GIT_OPT_SET_SEARCH_PATH, level, "");

    git_libgit2_opts(GIT_OPT_SET_OWNER_VALIDATION, 0);
    git_libgit2_opts(GIT_OPT_SET_SERVER_CONNECT_TIMEOUT, 15 * 1000);
    git_libgit2_opts(GIT_OPT_SET_SERVER_TIMEOUT, 30 * 1000);

#if defined(__linux__)
    findCertificates();
#endif
}

static void dropMerge(tic_git* git)
{
    Merge* merge = git->merge;

    if(!merge)
        return;

    for(s32 i = 0; i < merge->count; i++)
    {
        for(s32 s = 0; s < merge->files[i].count; s++)
            free(merge->files[i].segments[s].text);

        free(merge->files[i].segments);
    }

    for(s32 i = 0; i < merge->clashCount; i++)
    {
        free((char*)merge->clashes[i].mine);
        free((char*)merge->clashes[i].theirs);
    }

    free(merge->clashes);
    git_index_free(merge->index);
    free(merge);
    git->merge = NULL;
}

static tic_git* wrap(git_repository* repo)
{
    tic_git* git = calloc(1, sizeof *git);

    if(git)
        git->repo = repo;
    else
        git_repository_free(repo);

    return git;
}

tic_git* tic_git_open(const char* path, tic_git_result* result)
{
    clear(result);
    start();

    git_repository* repo = NULL;

    if(git_repository_open_bare(&repo, path) != 0)
    {
        git_repository_init_options options;
        git_repository_init_options_init(&options, GIT_REPOSITORY_INIT_OPTIONS_VERSION);
        options.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_MKPATH;
        options.initial_head = "main";

        if(git_repository_init_ext(&repo, path, &options) != 0)
        {
            fail(result, "can't make the repository");
            return NULL;
        }
    }

    return wrap(repo);
}

void tic_git_close(tic_git* git)
{
    if(git)
    {
        dropMerge(git);
        git_repository_free(git->repo);
        free(git);
    }
}

// A connection's login: the token, sent once and only to the server of the
// address it was given for.
typedef struct
{
    const char* token;
    const char* url;
    bool asked;
    char refused[TIC_GIT_ERROR];
} Login;

static bool sameServer(const char* a, const char* b)
{
    const char* const start = "https://";
    const size_t size = strlen(start);

    if(strncmp(a, start, size) != 0 || strncmp(b, start, size) != 0)
        return false;

    const size_t host = strcspn(a + size, "/");
    return host == strcspn(b + size, "/") && strncmp(a + size, b + size, host) == 0;
}

// The token as the password of https; any user name will do for GitHub,
// GitLab and Codeberg, which read the token. Without one the answer is no,
// and not GIT_PASSTHROUGH: WinHTTP would try the login of the Windows user
// then, and tell the server's 401 as any other failure.
static int credentials(git_credential** out, const char* url, const char* user, unsigned int types, void* payload)
{
    (void)user;

    Login* login = payload;
    const bool again = login->asked;
    login->asked = true;

    if(again || !login->token || !*login->token || !(types & GIT_CREDENTIAL_USERPASS_PLAINTEXT) || !sameServer(url, login->url))
    {
        git_error_set_str(GIT_ERROR_HTTP, "the server wants a login");
        return GIT_EAUTH;
    }

    return git_credential_userpass_plaintext_new(out, "oauth2", login->token);
}

// The server's word on the pushed branch: a push it refuses is no error of
// the connection's.
static int pushed(const char* ref, const char* status, void* payload)
{
    (void)ref;

    Login* login = payload;

    if(status)
        snprintf(login->refused, sizeof login->refused, "refused: %s", status);

    return 0;
}

static void connectBy(git_remote_callbacks* callbacks, git_proxy_options* proxy, git_remote_redirect_t* redirects, Login* login)
{
    callbacks->credentials = credentials;
    callbacks->push_update_reference = pushed;
    callbacks->payload = login;
    proxy->type = GIT_PROXY_AUTO;

    // to the same server only
    *redirects = GIT_REMOTE_REDIRECT_NONE;
}

// A connection that failed, and whether it was over the login. A server that
// took the token can still say no to what was asked with it, and tells it in
// the status alone: 403, or 404 for what the token does not see.
static bool failRemote(tic_git_result* result, const char* what, int code, const Login* login)
{
    static const char Status[] = "status code: ";

    const git_error* error = git_error_last();
    const char* status = error && error->message ? strstr(error->message, Status) : NULL;
    const s32 http = status ? atoi(status + sizeof Status - 1) : 0;

    result->denied = http == 403 && login->asked;
    result->auth = code == GIT_EAUTH || http == 401 || result->denied;
    result->behind = code == GIT_ENONFASTFORWARD;
    fail(result, what);

    if(http == 404)
        snprintf(result->error, sizeof result->error, "%s: %s", what,
                 login->asked ? "no repository there that the token can see" : "no repository there");

    return false;
}

tic_git* tic_git_clone(const char* url, const char* path, const char* token, bool local, tic_git_result* result)
{
    clear(result);
    start();

    if(!allowed(url, local, result))
        return NULL;

    git_clone_options options;
    git_clone_options_init(&options, GIT_CLONE_OPTIONS_VERSION);
    options.bare = 1;

    Login login = {.token = token, .url = url};
    connectBy(&options.fetch_opts.callbacks, &options.fetch_opts.proxy_opts, &options.fetch_opts.follow_redirects, &login);

    git_repository* repo = NULL;
    const int code = git_clone(&repo, url, path, &options);

    if(code != 0)
    {
        failRemote(result, "can't clone", code, &login);
        return NULL;
    }

    return wrap(repo);
}

bool tic_git_remote(tic_git* git, const char* url, bool local, tic_git_result* result)
{
    clear(result);

    if(!allowed(url, local, result))
        return false;

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") == 0)
    {
        git_remote_free(remote);

        if(git_remote_set_url(git->repo, "origin", url) != 0)
            return fail(result, "can't change origin");

        return true;
    }

    if(git_remote_create(&remote, git->repo, "origin", url) != 0)
        return fail(result, "can't add origin");

    git_remote_free(remote);
    return true;
}

// The cart's files as a tree: blobs in the root and in assets/.
typedef struct
{
    git_repository* repo;
    git_treebuilder* root;
    git_treebuilder* assets;
    bool failed;
    char refused[TIC_TREE_PATH];
} Builder;

static void putFile(void* data, const char* path, const char* text, s32 size)
{
    Builder* builder = data;
    git_oid blob;

    // what would not come back into the cart does not go in
    if(!builder->failed && !tic_cart_tree_owns(path))
    {
        snprintf(builder->refused, sizeof builder->refused, "%s", path);
        builder->failed = true;
    }

    if(builder->failed || git_blob_create_from_buffer(&blob, builder->repo, text, size) != 0)
    {
        builder->failed = true;
        return;
    }

    static const char Assets[] = "assets/";
    const bool asset = strncmp(path, Assets, sizeof Assets - 1) == 0;
    git_treebuilder* tree = asset ? builder->assets : builder->root;

    if(git_treebuilder_insert(NULL, tree, asset ? path + sizeof Assets - 1 : path, &blob, GIT_FILEMODE_BLOB) != 0)
        builder->failed = true;
}

static git_commit* headCommit(git_repository* repo)
{
    git_oid oid;
    git_commit* commit = NULL;

    if(git_reference_name_to_id(&oid, repo, Branch) == 0)
        git_commit_lookup(&commit, repo, &oid);

    return commit;
}

static int ownedInRoot(const git_tree_entry* entry, void* payload)
{
    (void)payload;
    return git_tree_entry_type(entry) == GIT_OBJECT_BLOB && tic_cart_tree_owns(git_tree_entry_name(entry));
}

static int ownedInAssets(const git_tree_entry* entry, void* payload)
{
    (void)payload;

    char path[TIC_TREE_PATH * 2];
    snprintf(path, sizeof path, "assets/%s", git_tree_entry_name(entry));
    return git_tree_entry_type(entry) == GIT_OBJECT_BLOB && tic_cart_tree_owns(path);
}

// The cart as a tree, with the files of the last commit that are not a
// cart's (a README, a LICENSE) left as they are.
static bool writeTree(git_repository* repo, const tic_cartridge* cart, const tic_script* main, git_oid* tree, tic_git_result* result)
{
    git_commit* head = headCommit(repo);
    git_tree* root = NULL;
    git_tree* assets = NULL;

    if(head && git_commit_tree(&root, head) == 0)
    {
        const git_tree_entry* entry = git_tree_entry_byname(root, "assets");

        if(entry && git_tree_entry_type(entry) == GIT_OBJECT_TREE)
            git_tree_lookup(&assets, repo, git_tree_entry_id(entry));
    }

    Builder builder = {.repo = repo};
    bool done = false;

    if(git_treebuilder_new(&builder.root, repo, root) == 0 && git_treebuilder_new(&builder.assets, repo, assets) == 0)
    {
        git_treebuilder_filter(builder.root, ownedInRoot, NULL);
        git_treebuilder_filter(builder.assets, ownedInAssets, NULL);

        if(assets)
            git_treebuilder_remove(builder.root, "assets");

        done = tic_cart_tree_save(cart, main, putFile, &builder) && !builder.failed;
    }

    if(done && git_treebuilder_entrycount(builder.assets) > 0)
    {
        git_oid oid;
        done = git_treebuilder_write(&oid, builder.assets) == 0 && git_treebuilder_insert(NULL, builder.root, "assets", &oid, GIT_FILEMODE_TREE) == 0;
    }

    done = done && git_treebuilder_write(tree, builder.root) == 0;

    if(!done && builder.refused[0])
        snprintf(result->error, sizeof result->error, "a file needs a name and an extension: %s", builder.refused);
    else if(!done)
        fail(result, "can't store the cart");

    git_treebuilder_free(builder.assets);
    git_treebuilder_free(builder.root);
    git_tree_free(assets);
    git_tree_free(root);
    git_commit_free(head);

    return done;
}

static bool makeCommit(git_repository* repo, const git_oid* tree, const git_commit** parents, s32 count,
                       const char* message, const char* name, const char* email, tic_git_result* result)
{
    git_signature* author = NULL;
    git_tree* object = NULL;
    git_oid commit;

    bool done = git_signature_now(&author, name, email) == 0 && git_tree_lookup(&object, repo, tree) == 0 && git_commit_create(&commit, repo, Branch, author, author, NULL, message, object, count, parents) == 0;

    git_tree_free(object);
    git_signature_free(author);

    return done || fail(result, "can't commit");
}

bool tic_git_commit(tic_git* git, const tic_cartridge* cart, const tic_script* main, const char* message,
                    const char* name, const char* email, tic_git_result* result)
{
    clear(result);

    if(!name || !*name || !email || !*email)
    {
        snprintf(result->error, sizeof result->error, "a commit needs a name and an email");
        return false;
    }

    git_oid tree;

    if(!writeTree(git->repo, cart, main, &tree, result))
        return false;

    git_commit* head = headCommit(git->repo);

    if(head && git_oid_equal(git_commit_tree_id(head), &tree))
    {
        result->unchanged = true;
        git_commit_free(head);
        return true;
    }

    const git_commit* parents[] = {head};
    const bool done = makeCommit(git->repo, &tree, parents, head ? 1 : 0, message, name, email, result);

    // a merge that waits was for the commit before
    if(done)
        dropMerge(git);

    git_commit_free(head);
    return done;
}

enum
{
    TREE_FILES = 256,
};

// The files of a tree, in memory, for cartree.h.
typedef struct
{
    char path[TIC_TREE_PATH];
    git_blob* blob;
} File;

typedef struct
{
    git_repository* repo;
    File files[TREE_FILES];
    s32 count;
} Files;

static int collect(const char* root, const git_tree_entry* entry, void* payload)
{
    Files* files = payload;
    char path[TIC_TREE_PATH * 2];
    const s32 size = snprintf(path, sizeof path, "%s%s", root, git_tree_entry_name(entry));

    // a folder that is not the cart's is not walked into
    if(git_tree_entry_type(entry) == GIT_OBJECT_TREE)
        return strcmp(path, "assets") != 0;

    if(git_tree_entry_type(entry) != GIT_OBJECT_BLOB || files->count == COUNT_OF(files->files) || size >= TIC_TREE_PATH || !tic_cart_tree_owns(path))
        return 0;

    File* file = &files->files[files->count];
    memcpy(file->path, path, size + 1);

    if(git_blob_lookup(&file->blob, files->repo, git_tree_entry_id(entry)) == 0)
        files->count++;

    return 0;
}

static const char* getFile(void* data, const char* path, s32* size)
{
    Files* files = data;

    for(s32 i = 0; i < files->count; i++)
        if(strcmp(files->files[i].path, path) == 0)
        {
            *size = (s32)git_blob_rawsize(files->files[i].blob);
            return git_blob_rawcontent(files->files[i].blob);
        }

    return NULL;
}

static void closeFiles(Files* files)
{
    for(s32 i = 0; files && i < files->count; i++)
        git_blob_free(files->files[i].blob);

    free(files);
}

// The cart's files of a tree, or NULL without memory.
static Files* openFiles(git_repository* repo, const git_tree* tree)
{
    Files* files = calloc(1, sizeof *files);

    if(files)
    {
        files->repo = repo;

        if(tree && git_tree_walk(tree, GIT_TREEWALK_PRE, collect, files) < 0)
        {
            closeFiles(files);
            files = NULL;
        }
    }

    return files;
}

// The language of the repository's main file; main without one.
static const tic_script* mainOf(Files* files, const tic_script* main)
{
    const tic_script* found = main;

    for(s32 i = 0; i < files->count; i++)
    {
        const char* path = files->files[i].path;
        const s32 size = (s32)strlen(path);

        if(strncmp(path, "main.", 5) != 0 || tic_script_data_file(path, size))
            continue;

        if(main && main->fileExtension && strcmp(path + 4, main->fileExtension) == 0)
            return main;

        // the blob has no terminator, and the language's version is read from
        // the header as a string
        const git_blob* blob = files->files[i].blob;
        const size_t length = (size_t)git_blob_rawsize(blob);
        char* text = malloc(length + 1);

        if(text)
        {
            memcpy(text, git_blob_rawcontent(blob), length);
            text[length] = '\0';
            found = tic_script_for_file(path, size, main, text);
            free(text);
        }
    }

    return found;
}

static bool loadCommit(tic_git* git, git_commit* commit, tic_cartridge* cart, const tic_script* main, tic_git_result* result)
{
    git_tree* tree = NULL;
    Files* files = git_commit_tree(&tree, commit) == 0 ? openFiles(git->repo, tree) : NULL;
    bool done = false;

    if(files)
    {
        const char* paths[TREE_FILES];

        for(s32 i = 0; i < files->count; i++)
            paths[i] = files->files[i].path;

        char error[TIC_TREE_PATH];
        done = tic_cart_tree_load(cart, mainOf(files, main), paths, files->count, getFile, files, error);

        if(!done)
            snprintf(result->error, sizeof result->error, "can't read %s", error);
    }
    else
        fail(result, "can't read the commit");

    closeFiles(files);
    git_tree_free(tree);

    return done;
}

bool tic_git_load(tic_git* git, tic_cartridge* cart, const tic_script* main, tic_git_result* result)
{
    clear(result);

    git_commit* head = headCommit(git->repo);

    if(!head)
    {
        snprintf(result->error, sizeof result->error, "nothing committed yet");
        return false;
    }

    const bool done = loadCommit(git, head, cart, main, result);
    git_commit_free(head);

    return done;
}

bool tic_git_load_at(tic_git* git, const char* id, tic_cartridge* cart, const tic_script* main, tic_git_result* result)
{
    clear(result);

    git_oid oid;
    git_commit* commit = NULL;

    if(git_oid_fromstr(&oid, id) != 0 || git_commit_lookup(&commit, git->repo, &oid) != 0)
        return fail(result, "no such commit");

    const bool done = loadCommit(git, commit, cart, main, result);
    git_commit_free(commit);

    return done;
}

// The status, file by file, as the cart gives them.
typedef struct
{
    Files* before;
    bool seen[TREE_FILES];
    tic_git_change* changes;
    s32 count;
    s32 max;
} Status;

static void countRows(tic_git_change* change, const char* before, s32 beforeSize, const char* after, s32 afterSize)
{
    const bool map = strncmp(change->path, "assets/map", 10) == 0;

    // no part has more rows than a bank has tiles
    for(s32 row = 0; row < TIC_BANK_SPRITES; row++)
    {
        s32 a = 0, b = 0;
        const char* old = before ? tic_cart_tree_row(before, beforeSize, row, &a) : NULL;
        const char* now = after ? tic_cart_tree_row(after, afterSize, row, &b) : NULL;

        if(a == b && (a == 0 || memcmp(old, now, a) == 0))
            continue;

        if(change->rows < TIC_GIT_ROWS)
            change->row[change->rows] = row;

        change->rows++;

        // a cell is two digits; an empty row is a row of zeros
        for(s32 i = 0; map && i + 1 < MAX(a, b); i += 2)
            if(memcmp(i + 1 < a ? old + i : "00", i + 1 < b ? now + i : "00", 2) != 0)
                change->cells++;
    }
}

static void countLines(tic_git_change* change, const char* before, s32 beforeSize, const char* after, s32 afterSize)
{
    git_diff_options options;
    git_diff_options_init(&options, GIT_DIFF_OPTIONS_VERSION);
    options.context_lines = 0;
    options.flags = GIT_DIFF_FORCE_TEXT;

    git_patch* patch = NULL;

    if(git_patch_from_buffers(&patch, before, beforeSize, NULL, after, afterSize, NULL, &options) == 0 && patch)
    {
        size_t added = 0, removed = 0;
        git_patch_line_stats(NULL, &added, &removed, patch);
        change->added = (s32)added;
        change->removed = (s32)removed;
    }

    git_patch_free(patch);
}

static void addChange(Status* status, const char* path, char state, const char* before, s32 beforeSize, const char* after, s32 afterSize)
{
    if(status->count >= status->max)
        return;

    tic_git_change* change = &status->changes[status->count++];
    *change = (tic_git_change){.state = state};
    snprintf(change->path, sizeof change->path, "%s", path);

    if(tic_cart_tree_rows(path))
        countRows(change, before, beforeSize, after, afterSize);
    else
        countLines(change, before, beforeSize, after, afterSize);
}

static void compareFile(void* data, const char* path, const char* text, s32 size)
{
    Status* status = data;

    for(s32 i = 0; i < status->before->count; i++)
    {
        const File* file = &status->before->files[i];

        if(strcmp(file->path, path) != 0)
            continue;

        const char* before = git_blob_rawcontent(file->blob);
        const s32 beforeSize = (s32)git_blob_rawsize(file->blob);
        status->seen[i] = true;

        if(beforeSize != size || (size && memcmp(before, text, size) != 0))
            addChange(status, path, 'M', before, beforeSize, text, size);

        return;
    }

    addChange(status, path, 'A', NULL, 0, text, size);
}

s32 tic_git_status(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_change* changes, s32 max)
{
    git_commit* head = headCommit(git->repo);
    git_tree* tree = NULL;

    if(head)
        git_commit_tree(&tree, head);

    Status status = {.changes = changes, .max = max, .before = openFiles(git->repo, tree)};

    if(status.before)
    {
        tic_cart_tree_save(cart, main, compareFile, &status);

        for(s32 i = 0; i < status.before->count; i++)
            if(!status.seen[i])
            {
                const File* file = &status.before->files[i];
                addChange(&status, file->path, 'D', git_blob_rawcontent(file->blob), (s32)git_blob_rawsize(file->blob), NULL, 0);
            }
    }

    closeFiles(status.before);
    git_tree_free(tree);
    git_commit_free(head);

    return status.count;
}

static void describe(tic_git_entry* entry, const git_commit* commit)
{
    const git_signature* author = git_commit_author(commit);
    const char* summary = git_commit_summary((git_commit*)commit);

    git_oid_tostr(entry->id, sizeof entry->id, git_commit_id(commit));
    snprintf(entry->summary, sizeof entry->summary, "%s", summary ? summary : "");
    snprintf(entry->author, sizeof entry->author, "%s", author && author->name ? author->name : "");
    entry->time = git_commit_time(commit);
}

// Walks main from its last commit; visit returns false to stop.
static void walk(tic_git* git, bool (*visit)(git_commit* commit, void* data), void* data)
{
    git_revwalk* walker = NULL;
    git_oid oid;

    if(git_revwalk_new(&walker, git->repo) == 0 && git_revwalk_push_ref(walker, Branch) == 0)
    {
        git_revwalk_sorting(walker, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME);

        for(bool more = true; more && git_revwalk_next(&oid, walker) == 0;)
        {
            git_commit* commit = NULL;
            more = git_commit_lookup(&commit, git->repo, &oid) == 0 && visit(commit, data);
            git_commit_free(commit);
        }
    }

    git_revwalk_free(walker);
}

typedef struct
{
    tic_git_entry* entries;
    s32 count;
    s32 max;
} Log;

static bool addEntry(git_commit* commit, void* data)
{
    Log* log = data;

    if(log->count < log->max)
        describe(&log->entries[log->count++], commit);

    return log->count < log->max;
}

s32 tic_git_log(tic_git* git, tic_git_entry* entries, s32 max)
{
    Log log = {.entries = entries, .max = max};
    walk(git, addEntry, &log);
    return log.count;
}

typedef struct
{
    git_oid tree;
    tic_git_entry* entry;
    s32 left;
    bool found;
} Find;

static bool sameTree(git_commit* commit, void* data)
{
    Find* find = data;

    if(git_oid_equal(git_commit_tree_id(commit), &find->tree))
    {
        describe(find->entry, commit);
        find->found = true;
    }

    return !find->found && --find->left > 0;
}

bool tic_git_find(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_entry* entry)
{
    tic_git_result result;
    clear(&result);

    Find find = {.entry = entry, .left = 200};

    if(writeTree(git->repo, cart, main, &find.tree, &result))
        walk(git, sameTree, &find);

    return find.found;
}

void tic_git_distance(tic_git* git, s32* ahead, s32* behind)
{
    git_oid ours, theirs;
    size_t mine = 0, yours = 0;
    const bool here = git_reference_name_to_id(&ours, git->repo, Branch) == 0;
    const bool there = git_reference_name_to_id(&theirs, git->repo, Tracking) == 0;

    if(here && there)
        git_graph_ahead_behind(&mine, &yours, git->repo, &ours, &theirs);
    else if(here || there)
    {
        // one side only: all its commits
        git_revwalk* walker = NULL;
        git_oid oid;

        if(git_revwalk_new(&walker, git->repo) == 0 && git_revwalk_push(walker, here ? &ours : &theirs) == 0)
            while(git_revwalk_next(&oid, walker) == 0)
                *(here ? &mine : &yours) += 1;

        git_revwalk_free(walker);
    }

    *ahead = (s32)mine;
    *behind = (s32)yours;
}

bool tic_git_push(tic_git* git, const char* token, tic_git_result* result)
{
    clear(result);

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") != 0)
        return fail(result, "no origin");

    char spec[] = "refs/heads/main:refs/heads/main";
    char* specs[] = {spec};
    const git_strarray refspecs = {specs, 1};

    git_push_options options;
    git_push_options_init(&options, GIT_PUSH_OPTIONS_VERSION);

    Login login = {.token = token, .url = git_remote_url(remote)};
    connectBy(&options.callbacks, &options.proxy_opts, &options.follow_redirects, &login);

    const int code = git_remote_push(remote, &refspecs, &options);
    bool done = code == 0;

    if(!done)
        failRemote(result, "can't push", code, &login);
    else if(login.refused[0])
    {
        done = false;
        snprintf(result->error, sizeof result->error, "%s", login.refused);
    }

    git_remote_free(remote);
    return done;
}

static char* copyBytes(const char* text, s32 size)
{
    char* copy = malloc((size_t)size + 1);

    if(copy)
    {
        if(size)
            memcpy(copy, text, size);

        copy[size] = '\0';
    }

    return copy;
}

// The file's next piece; the text becomes the segment's.
static void addSegment(Merge* merge, Merged* file, char* text, s32 size, s32 clash)
{
    Segment* segments = realloc(file->segments, sizeof(Segment) * (file->count + 1));

    if(!segments || (!text && clash < 0))
    {
        free(text);
        merge->failed = true;
    }

    if(segments)
        file->segments = segments;

    if(!merge->failed)
        file->segments[file->count++] = (Segment){.text = text, .size = size, .clash = clash};
}

// A clash, its sides copied; NULL sides stay NULL.
static void addClash(Merge* merge, Merged* file, s32 row, s32 line, s32 lines, const char* mine, s32 mineSize, const char* theirs, s32 theirsSize)
{
    tic_git_clash* clashes = realloc(merge->clashes, sizeof(tic_git_clash) * (merge->clashCount + 1));

    if(!clashes)
    {
        merge->failed = true;
        return;
    }

    merge->clashes = clashes;

    tic_git_clash* clash = &clashes[merge->clashCount];
    *clash = (tic_git_clash){
        .row = row,
        .line = line,
        .lines = lines,
        .mine = mine ? copyBytes(mine, mineSize) : NULL,
        .mineSize = mineSize,
        .theirs = theirs ? copyBytes(theirs, theirsSize) : NULL,
        .theirsSize = theirsSize,
    };
    memcpy(clash->path, file->path, sizeof clash->path);

    addSegment(merge, file, NULL, 0, merge->clashCount++);
}

// The rows of a part: each has one side that changed it, or clashes. In the
// map the cells one side changed go to both, so only the ones two sides
// changed are left to choose.
static void mergeRows(Merge* merge, Merged* file, const char* base, s32 baseSize, const char* mine, s32 mineSize, const char* theirs, s32 theirsSize)
{
    const bool map = strncmp(file->path, "assets/map", 10) == 0;

    for(s32 row = 0; row < TIC_BANK_SPRITES; row++)
    {
        s32 b = 0, m = 0, t = 0;
        const char* was = base ? tic_cart_tree_row(base, baseSize, row, &b) : NULL;
        const char* my = tic_cart_tree_row(mine, mineSize, row, &m);
        const char* their = tic_cart_tree_row(theirs, theirsSize, row, &t);

        if(!my && !their)
            continue;

        // a side without the row has it empty
        was = was ? was : "";
        my = my ? my : "";
        their = their ? their : "";

        // the row's index, then its data, then a blank line, as cartree.h
        // writes them
        char head[16];
        snprintf(head, sizeof head, "%03d:", row);
        addSegment(merge, file, copyBytes(head, 4), 4, -1);

        const bool same = m == t && memcmp(my, their, m) == 0;
        const bool mineKept = m == b && memcmp(my, was, m) == 0;
        const bool theirsKept = t == b && memcmp(their, was, t) == 0;

        if(same || theirsKept)
            addSegment(merge, file, copyBytes(my, m), m, -1);
        else if(mineKept)
            addSegment(merge, file, copyBytes(their, t), t, -1);
        else if(map)
        {
            const s32 size = MAX(m, t);
            char* left = malloc(size + 1);
            char* right = malloc(size + 1);
            bool clashed = false;

            for(s32 i = 0; left && right && i + 1 < size; i += 2)
            {
                const char* o = i + 1 < b ? was + i : "00";
                const char* l = i + 1 < m ? my + i : "00";
                const char* r = i + 1 < t ? their + i : "00";

                if(memcmp(l, o, 2) == 0)
                    l = r;
                else if(memcmp(r, o, 2) == 0)
                    r = l;
                else if(memcmp(l, r, 2) != 0)
                    clashed = true;

                memcpy(left + i, l, 2);
                memcpy(right + i, r, 2);
            }

            if(!left || !right)
                merge->failed = true;
            else if(clashed)
                addClash(merge, file, row, 0, 0, left, size, right, size);
            else
                addSegment(merge, file, copyBytes(left, size), size, -1);

            free(left);
            free(right);
        }
        else
            addClash(merge, file, row, 0, 0, my, m, their, t);

        addSegment(merge, file, copyBytes("\n\n", 2), 2, -1);
    }
}

enum
{
    // longer than any script's own line of the kind
    MERGE_MARK = 24,
};

static bool isMark(const char* line, const char* end, char mark)
{
    if(end - line < MERGE_MARK)
        return false;

    for(s32 i = 0; i < MERGE_MARK; i++)
        if(line[i] != mark)
            return false;

    return true;
}

// A script: git's own merge of the lines, cut at the marks it leaves.
static void mergeLines(Merge* merge, Merged* file, const char* base, s32 baseSize, const char* mine, s32 mineSize, const char* theirs, s32 theirsSize)
{
    git_merge_file_input inputs[3];

    for(s32 i = 0; i < 3; i++)
        git_merge_file_input_init(&inputs[i], GIT_MERGE_FILE_INPUT_VERSION);

    inputs[0].ptr = base ? base : "";
    inputs[0].size = baseSize;
    inputs[1].ptr = mine;
    inputs[1].size = mineSize;
    inputs[2].ptr = theirs;
    inputs[2].size = theirsSize;

    git_merge_file_options options;
    git_merge_file_options_init(&options, GIT_MERGE_FILE_OPTIONS_VERSION);
    options.marker_size = MERGE_MARK;

    git_merge_file_result out = {0};

    if(git_merge_file(&out, &inputs[0], &inputs[1], &inputs[2], &options) != 0)
    {
        merge->failed = true;
        return;
    }

    const char* const end = out.ptr + out.len;
    const char* settled = out.ptr;
    const char* left = NULL;
    const char* right = NULL;
    const char* leftEnd = NULL;
    s32 line = 1, first = 0;

    for(const char* at = out.ptr; at < end;)
    {
        const char* next = memchr(at, '\n', end - at);
        next = next ? next + 1 : end;

        if(!left && isMark(at, next, '<'))
        {
            if(at > settled)
                addSegment(merge, file, copyBytes(settled, (s32)(at - settled)), (s32)(at - settled), -1);

            left = next;
            first = line;
        }
        else if(left && !right && isMark(at, next, '='))
        {
            leftEnd = at;
            right = next;
        }
        else if(right && isMark(at, next, '>'))
        {
            addClash(merge, file, -1, first, line - first, left, (s32)(leftEnd - left), right, (s32)(at - right));
            left = right = NULL;
            settled = next;
        }
        else if(!right)
            line++; // of my side

        at = next;
    }

    if(end > settled)
        addSegment(merge, file, copyBytes(settled, (s32)(end - settled)), (s32)(end - settled), -1);

    git_merge_file_result_free(&out);
}

static git_blob* blobOf(git_repository* repo, const git_index_entry* entry)
{
    git_blob* blob = NULL;

    if(entry)
        git_blob_lookup(&blob, repo, &entry->id);

    return blob;
}

static void mergeFile(tic_git* git, Merge* merge, const git_index_entry* ancestor, const git_index_entry* ours, const git_index_entry* theirs)
{
    const git_index_entry* entry = ours ? ours : theirs ? theirs
                                                        : ancestor;
    Merged* file = &merge->files[merge->count++];

    if(strlen(entry->path) >= sizeof file->path)
    {
        merge->failed = true;
        return;
    }

    snprintf(file->path, sizeof file->path, "%s", entry->path);
    file->mode = entry->mode;

    git_blob* base = blobOf(git->repo, ancestor);
    git_blob* mine = blobOf(git->repo, ours);
    git_blob* their = blobOf(git->repo, theirs);

    const char* b = base ? git_blob_rawcontent(base) : NULL;
    const char* m = mine ? git_blob_rawcontent(mine) : NULL;
    const char* t = their ? git_blob_rawcontent(their) : NULL;
    const s32 bs = base ? (s32)git_blob_rawsize(base) : 0;
    const s32 ms = mine ? (s32)git_blob_rawsize(mine) : 0;
    const s32 ts = their ? (s32)git_blob_rawsize(their) : 0;

    if(!m && !t)
        merge->failed = true;
    else if(!m || !t)
        addClash(merge, file, -1, 1, 0, m, ms, t, ts);
    else if(tic_cart_tree_rows(file->path))
        mergeRows(merge, file, b, bs, m, ms, t, ts);
    else
        mergeLines(merge, file, b, bs, m, ms, t, ts);

    git_blob_free(base);
    git_blob_free(mine);
    git_blob_free(their);
}

// Takes the index of a merge with conflicts, and settles what git could not
// and the cart's parts can. True when nothing is left to choose: the merge is
// made.
static bool startMerge(tic_git* git, git_index* index, const git_oid* ours, const git_oid* theirs, const char* name, const char* email, tic_git_result* result)
{
    Merge* merge = calloc(1, sizeof *merge);

    if(!merge)
    {
        git_index_free(index);
        snprintf(result->error, sizeof result->error, "out of memory");
        return false;
    }

    git->merge = merge;
    merge->index = index;
    merge->ours = *ours;
    merge->theirs = *theirs;

    git_index_conflict_iterator* it = NULL;

    if(git_index_conflict_iterator_new(&it, index) == 0)
    {
        const git_index_entry *ancestor, *mine, *their;

        while(!merge->failed && git_index_conflict_next(&ancestor, &mine, &their, it) == 0)
        {
            if(merge->count == COUNT_OF(merge->files))
                merge->failed = true;
            else
                mergeFile(git, merge, ancestor, mine, their);
        }

        git_index_conflict_iterator_free(it);
    }
    else
        merge->failed = true;

    if(merge->failed)
    {
        dropMerge(git);
        snprintf(result->error, sizeof result->error, "can't merge: too much changed on both sides");
        return false;
    }

    if(!merge->clashCount)
        return tic_git_finish(git, name, email, result);

    // the files with something to choose
    for(s32 i = 0; i < merge->clashCount; i++)
        if(!i || strcmp(merge->clashes[i].path, merge->clashes[i - 1].path) != 0)
            snprintf(result->conflict[result->conflicts++], TIC_TREE_PATH, "%s", merge->clashes[i].path);

    snprintf(result->error, sizeof result->error, "%d files changed on both sides", result->conflicts);
    return false;
}

tic_git_clash* tic_git_clashes(tic_git* git, s32* count)
{
    *count = git->merge ? git->merge->clashCount : 0;
    return *count ? git->merge->clashes : NULL;
}

// A settled file into the index: its text, or nothing when the side chosen
// removed it.
static bool settle(tic_git* git, const Merged* file)
{
    const Merge* merge = git->merge;
    size_t size = 0;
    bool gone = false;

    for(s32 i = 0; i < file->count; i++)
        size += file->segments[i].clash < 0 ? file->segments[i].size
                                            : MAX(merge->clashes[file->segments[i].clash].mineSize, merge->clashes[file->segments[i].clash].theirsSize);

    char* text = malloc(size + 1);
    char* ptr = text;

    if(!text)
        return false;

    for(s32 i = 0; i < file->count; i++)
    {
        const Segment* segment = &file->segments[i];
        const char* piece = segment->text;
        s32 length = segment->size;

        if(segment->clash >= 0)
        {
            const tic_git_clash* clash = &merge->clashes[segment->clash];
            const bool mine = clash->side == TIC_GIT_MINE;
            piece = mine ? clash->mine : clash->theirs;
            length = mine ? clash->mineSize : clash->theirsSize;
            gone |= !piece;
        }

        if(piece && length)
            memcpy(ptr, piece, length);

        ptr += piece ? length : 0;
    }

    bool done = git_index_conflict_remove(merge->index, file->path) == 0;

    if(done && !gone)
    {
        git_index_entry entry = {.path = file->path, .mode = file->mode};
        done = git_blob_create_from_buffer(&entry.id, git->repo, text, ptr - text) == 0 && git_index_add(merge->index, &entry) == 0;
    }

    free(text);
    return done;
}

bool tic_git_finish(tic_git* git, const char* name, const char* email, tic_git_result* result)
{
    clear(result);

    Merge* merge = git->merge;

    if(!merge)
    {
        snprintf(result->error, sizeof result->error, "nothing to merge");
        return false;
    }

    for(s32 i = 0; i < merge->clashCount; i++)
        if(merge->clashes[i].side == TIC_GIT_UNDECIDED)
        {
            snprintf(result->error, sizeof result->error, "choose a side first: %s", merge->clashes[i].path);
            return false;
        }

    git_oid head, tree;

    if(git_reference_name_to_id(&head, git->repo, Branch) != 0 || !git_oid_equal(&head, &merge->ours))
    {
        dropMerge(git);
        snprintf(result->error, sizeof result->error, "main has a new commit, pull again");
        return false;
    }

    git_commit *local = NULL, *remote = NULL;
    bool done = true;

    for(s32 i = 0; i < merge->count && done; i++)
        done = settle(git, &merge->files[i]);

    if(done && git_commit_lookup(&local, git->repo, &merge->ours) == 0 && git_commit_lookup(&remote, git->repo, &merge->theirs) == 0 && git_index_write_tree_to(&tree, merge->index, git->repo) == 0)
    {
        const git_commit* parents[] = {local, remote};
        done = makeCommit(git->repo, &tree, parents, 2, "Merge origin/main", name, email, result);
    }
    else
        done = fail(result, "can't merge");

    git_commit_free(remote);
    git_commit_free(local);

    // settled or broken, it does not go on from here
    dropMerge(git);

    return done;
}

bool tic_git_fetch(tic_git* git, const char* token, tic_git_result* result)
{
    clear(result);

    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") != 0)
        return fail(result, "no origin");

    char spec[] = "+refs/heads/main:refs/remotes/origin/main";
    char* specs[] = {spec};
    const git_strarray refspecs = {specs, 1};

    git_fetch_options options;
    git_fetch_options_init(&options, GIT_FETCH_OPTIONS_VERSION);

    Login login = {.token = token, .url = git_remote_url(remote)};
    connectBy(&options.callbacks, &options.proxy_opts, &options.follow_redirects, &login);

    const int code = git_remote_fetch(remote, &refspecs, &options, NULL);

    if(code != 0)
        failRemote(result, "can't fetch", code, &login);

    git_remote_free(remote);
    return code == 0;
}

bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result)
{
    return tic_git_fetch(git, token, result) && tic_git_join(git, name, email, result);
}

bool tic_git_join(tic_git* git, const char* name, const char* email, tic_git_result* result)
{
    clear(result);
    dropMerge(git);

    // no base, all zeros, when the two sides never met
    git_oid theirs, ours, base = {{0}};

    if(git_reference_name_to_id(&theirs, git->repo, Tracking) != 0)
    {
        // nothing on origin yet
        result->unchanged = true;
        return true;
    }

    git_reference* moved = NULL;

    // nothing here yet, or nothing new here: main moves to origin's
    if(git_reference_name_to_id(&ours, git->repo, Branch) != 0 || (git_merge_base(&base, git->repo, &ours, &theirs) == 0 && git_oid_equal(&base, &ours)))
    {
        if(git_reference_name_to_id(&ours, git->repo, Branch) == 0 && git_oid_equal(&ours, &theirs))
        {
            result->unchanged = true;
            return true;
        }

        const bool done = git_reference_create(&moved, git->repo, Branch, &theirs, 1, "pull: fast-forward") == 0;
        git_reference_free(moved);
        return done || fail(result, "can't move main");
    }

    // nothing new there
    if(git_oid_equal(&base, &theirs))
    {
        result->unchanged = true;
        return true;
    }

    git_commit *local = NULL, *remoteCommit = NULL;
    git_index* index = NULL;
    bool done = false;

    if(git_commit_lookup(&local, git->repo, &ours) == 0 && git_commit_lookup(&remoteCommit, git->repo, &theirs) == 0 && git_merge_commits(&index, git->repo, local, remoteCommit, NULL) == 0)
    {
        if(git_index_has_conflicts(index))
        {
            // takes the index
            done = startMerge(git, index, &ours, &theirs, name, email, result);
            index = NULL;
        }
        else
        {
            git_oid tree;
            const git_commit* parents[] = {local, remoteCommit};

            done = git_index_write_tree_to(&tree, index, git->repo) == 0 && makeCommit(git->repo, &tree, parents, 2, "Merge origin/main", name, email, result);
        }
    }
    else
        fail(result, "can't merge");

    git_index_free(index);
    git_commit_free(remoteCommit);
    git_commit_free(local);

    return done;
}
