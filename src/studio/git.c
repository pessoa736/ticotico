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

// A pull or a merge that stopped at a conflict, until every clash has a side.
typedef struct
{
    git_index* index;
    git_oid ours;
    git_oid theirs;
    char message[TIC_GIT_BRANCH + 16]; // of the commit it ends with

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
    char branch[TIC_GIT_BRANCH]; // the current one: HEAD's
};

// Where a branch is, here and as it was on origin; origin's HEAD, among the
// second ones, keeps which of them is its default.
static const char Here[] = "refs/heads/";
static const char There[] = "refs/remotes/origin/";
static const char Default[] = "refs/remotes/origin/HEAD";

enum
{
    REF = TIC_GIT_BRANCH + sizeof There, // a branch's full name
};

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

// --- The branches ---------------------------------------------------------------

static const char* refOf(char ref[REF], const char* where, const char* name)
{
    snprintf(ref, REF, "%s%s", where, name);
    return ref;
}

// A ref's name without the folder it is in; NULL when it is in another one, or
// longer than a branch's may be.
static const char* nameIn(const char* where, const char* ref)
{
    const size_t size = strlen(where);
    return ref && strncmp(ref, where, size) == 0 && strlen(ref + size) < TIC_GIT_BRANCH ? ref + size : NULL;
}

// The last commit of a branch; false when it is not there, or has none yet.
static bool tipOf(const tic_git* git, const char* where, const char* name, git_oid* id)
{
    char ref[REF];
    return git_reference_name_to_id(id, git->repo, refOf(ref, where, name)) == 0;
}

static bool putBranch(tic_git* git, const char* name, const git_oid* id)
{
    char ref[REF];
    git_reference* made = NULL;
    const bool done = git_reference_create(&made, git->repo, refOf(ref, Here, name), id, 1, NULL) == 0;

    git_reference_free(made);
    return done;
}

static bool dropBranch(tic_git* git, const char* where, const char* name)
{
    char ref[REF];
    return git_reference_remove(git->repo, refOf(ref, where, name)) == 0;
}

// The current branch, which may have no commit yet.
static bool useBranch(tic_git* git, const char* name)
{
    char ref[REF];

    if(git_repository_set_head(git->repo, refOf(ref, Here, name)) != 0)
        return false;

    snprintf(git->branch, sizeof git->branch, "%s", name);
    return true;
}

// The branch a symbolic ref stands for, "" when there is no such ref.
static void readSymbolic(git_repository* repo, const char* ref, const char* where, char name[TIC_GIT_BRANCH])
{
    git_reference* symbolic = NULL;
    const char* found = git_reference_lookup(&symbolic, repo, ref) == 0 ? nameIn(where, git_reference_symbolic_target(symbolic)) : NULL;

    snprintf(name, TIC_GIT_BRANCH, "%s", found ? found : "");
    git_reference_free(symbolic);
}

// A branch here by another name. HEAD is on a branch with all its commits
// after each step, so nothing is lost if the program ends between two.
static bool renameBranch(tic_git* git, const char* from, const char* to)
{
    git_oid id;
    const bool made = tipOf(git, Here, from, &id);

    return (!made || putBranch(git, to, &id)) &&
           (strcmp(git->branch, from) != 0 || useBranch(git, to)) &&
           (!made || dropBranch(git, Here, from));
}

const char* tic_git_current(const tic_git* git)
{
    return git->branch;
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

    tic_git* git = calloc(1, sizeof *git);

    if(git)
    {
        git->repo = repo;
        readSymbolic(repo, "HEAD", Here, git->branch);

        if(!git->branch[0])
            useBranch(git, "main");
    }
    else
        git_repository_free(repo);

    return git;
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

    // what a branch to delete there is at, when it is as it was; or NULL
    const git_oid* expected;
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

// Before a push goes: a branch that moved since the last pull has commits no
// one here saw, and is not to be deleted.
static int agreed(const git_push_update** updates, size_t count, void* payload)
{
    const Login* login = payload;

    if(!login->expected || (count == 1 && git_oid_equal(&updates[0]->src, login->expected)))
        return 0;

    git_error_set_str(GIT_ERROR_REFERENCE, "the branch is not as the last pull left it");
    return GIT_ENONFASTFORWARD;
}

static void connectBy(git_remote_callbacks* callbacks, git_proxy_options* proxy, git_remote_redirect_t* redirects, Login* login)
{
    callbacks->credentials = credentials;
    callbacks->push_update_reference = pushed;
    callbacks->push_negotiation = agreed;
    callbacks->payload = login;
    proxy->type = GIT_PROXY_AUTO;

    // to the same server only
    *redirects = GIT_REMOTE_REDIRECT_NONE;
}

// A connection that failed, and whether it was over the login. A server that
// took the token can still say no to what was asked with it, and tells it in
// the status alone: 403, or 404 for what the login does not see.
static bool failRemote(tic_git_result* result, const char* what, int code, const Login* login)
{
    static const char Status[] = "status code: ";

    const git_error* error = git_error_last();
    const char* status = error && error->message ? strstr(error->message, Status) : NULL;
    const s32 http = status ? atoi(status + sizeof Status - 1) : 0;

    result->denied = login->asked && (http == 403 || http == 404);
    result->auth = code == GIT_EAUTH || http == 401 || result->denied;
    result->behind = code == GIT_ENONFASTFORWARD;
    fail(result, what);

    if(http == 404 || result->denied)
        snprintf(result->error, sizeof result->error, "%s: %s", what,
                 http == 403    ? "this login may not do that there"
                 : login->asked ? "no repository there that this login can see"
                                : "no repository there");

    return false;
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

// A way to origin for one connection, and the login of it.
static git_remote* originFor(tic_git* git, const char* token, Login* login, tic_git_result* result)
{
    git_remote* remote = NULL;

    if(git_remote_lookup(&remote, git->repo, "origin") != 0)
        fail(result, "no origin");
    else
        *login = (Login){.token = token, .url = git_remote_url(remote)};

    return remote;
}

static bool offers(git_remote* remote, const char* name)
{
    const git_remote_head** heads = NULL;
    size_t count = 0;
    char ref[REF];
    refOf(ref, Here, name);

    if(git_remote_ls(&heads, &count, remote) == 0)
        for(size_t i = 0; i < count; i++)
            if(strcmp(heads[i]->name, ref) == 0)
                return true;

    return false;
}

// origin's default is this branch. What stood for it here takes its name: the
// main of a repository that never heard one, or the default before, when the
// server has renamed it.
static bool follow(tic_git* git, git_remote* remote, const char* name)
{
    char before[TIC_GIT_BRANCH], ref[REF];
    readSymbolic(git->repo, Default, There, before);

    if(strcmp(before, name) == 0)
        return true;

    git_oid id;
    const char* old = *before ? before : "main";

    if(strcmp(old, name) != 0 && !(*before && offers(remote, old)) && !tipOf(git, Here, name, &id) && !renameBranch(git, old, name))
        return false;

    git_reference* made = NULL;
    const bool done = git_reference_symbolic_create(&made, git->repo, Default, refOf(ref, There, name), 1, NULL) == 0;

    git_reference_free(made);
    return done;
}

// Connects to origin, to fetch, which is when a server says what its default
// branch is: to who comes to push it does not. An empty one has none to say,
// and makes it of the first branch it gets.
static bool meet(tic_git* git, git_remote* remote, Login* login, const char* what, tic_git_result* result)
{
    git_remote_connect_options options;
    git_remote_connect_options_init(&options, GIT_REMOTE_CONNECT_OPTIONS_VERSION);
    connectBy(&options.callbacks, &options.proxy_opts, &options.follow_redirects, login);

    const int code = git_remote_connect_ext(remote, GIT_DIRECTION_FETCH, &options);

    if(code != 0)
        return failRemote(result, what, code, login);

    git_buf ref = {0};
    const char* name = git_remote_default_branch(&ref, remote) == 0 ? nameIn(Here, ref.ptr) : NULL;
    const bool done = !name || follow(git, remote, name) || fail(result, what);

    git_buf_dispose(&ref);
    return done;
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

    if(git_reference_name_to_id(&oid, repo, "HEAD") == 0)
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

    bool done = git_signature_now(&author, name, email) == 0 && git_tree_lookup(&object, repo, tree) == 0 && git_commit_create(&commit, repo, "HEAD", author, author, NULL, message, object, count, parents) == 0;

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

bool tic_git_has_cart(tic_git* git)
{
    git_commit* head = headCommit(git->repo);
    git_tree* tree = NULL;
    Files* files = head && git_commit_tree(&tree, head) == 0 ? openFiles(git->repo, tree) : NULL;
    const bool has = files && files->count > 0;

    closeFiles(files);
    git_tree_free(tree);
    git_commit_free(head);

    return has;
}

static bool loadCommit(tic_git* git, git_commit* commit, tic_cartridge* cart, const tic_script* main, tic_git_result* result)
{
    git_tree* tree = NULL;
    Files* files = git_commit_tree(&tree, commit) == 0 ? openFiles(git->repo, tree) : NULL;
    bool done = false;

    // nothing would come in the place of the cart there is
    if(files && !files->count)
        snprintf(result->error, sizeof result->error, "there is no cart in that version");
    else if(files)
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

// Walks the commits from the last one; visit returns false to stop.
static void walk(git_repository* repo, git_revwalk* walker, bool (*visit)(git_commit* commit, void* data), void* data)
{
    git_oid oid;

    git_revwalk_sorting(walker, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME);

    for(bool more = true; more && git_revwalk_next(&oid, walker) == 0;)
    {
        git_commit* commit = NULL;
        more = git_commit_lookup(&commit, repo, &oid) == 0 && visit(commit, data);
        git_commit_free(commit);
    }
}

// The refs a walk starts from, or where it does not go, but for one.
typedef struct
{
    git_repository* repo;
    git_revwalk* walker;
    const char* except;
    bool hide;
} Refs;

static int addRef(const char* ref, void* data)
{
    const Refs* refs = data;
    git_oid id;

    // a name with no commit of its own is passed over: origin's HEAD may stand
    // for a branch that no pull has brought yet
    if((!refs->except || strcmp(ref, refs->except) != 0) && git_reference_name_to_id(&id, refs->repo, ref) == 0)
        (refs->hide ? git_revwalk_hide : git_revwalk_push)(refs->walker, &id);

    return 0;
}

// How many commits lead to this one and to none of the refs of a pattern, but
// for one of them; to this one at all without a pattern.
static s32 countOnly(git_repository* repo, const git_oid* id, const char* pattern, const char* except)
{
    git_revwalk* walker = NULL;
    git_oid oid;
    s32 count = 0;

    if(git_revwalk_new(&walker, repo) == 0 && git_revwalk_push(walker, id) == 0)
    {
        if(pattern)
            git_reference_foreach_glob(repo, pattern, addRef, &(Refs){repo, walker, except, true});

        while(git_revwalk_next(&oid, walker) == 0)
            count++;
    }

    git_revwalk_free(walker);
    return count;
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
    git_revwalk* walker = NULL;

    if(git_revwalk_new(&walker, git->repo) == 0 && git_revwalk_push_head(walker) == 0)
        walk(git->repo, walker, addEntry, &log);

    git_revwalk_free(walker);
    return log.count;
}

// Two trees by their cart's files alone: a README that came later does not
// make an older version of the cart another one.
typedef struct
{
    const git_tree* other; // NULL only counts
    s32 count;
    bool same;
} Compare;

static int compareEntry(const char* root, const git_tree_entry* entry, void* payload)
{
    Compare* compare = payload;
    char path[TIC_TREE_PATH * 2];
    snprintf(path, sizeof path, "%s%s", root, git_tree_entry_name(entry));

    if(git_tree_entry_type(entry) == GIT_OBJECT_TREE)
        return strcmp(path, "assets") != 0;

    if(git_tree_entry_type(entry) != GIT_OBJECT_BLOB || !tic_cart_tree_owns(path))
        return 0;

    compare->count++;

    if(compare->other)
    {
        git_tree_entry* other = NULL;
        compare->same = git_tree_entry_bypath(&other, compare->other, path) == 0 && git_oid_equal(git_tree_entry_id(entry), git_tree_entry_id(other));
        git_tree_entry_free(other);
    }

    return compare->same ? 0 : -1;
}

typedef struct
{
    git_tree* tree;
    s32 files;
    tic_git_entry* entry;
    s32 left;
    bool found;
} Find;

static bool sameCart(git_commit* commit, void* data)
{
    Find* find = data;
    git_tree* tree = NULL;

    if(git_commit_tree(&tree, commit) == 0)
    {
        Compare compare = {.other = find->tree, .same = true};
        git_tree_walk(tree, GIT_TREEWALK_PRE, compareEntry, &compare);
        find->found = compare.same && compare.count == find->files;
    }

    if(find->found)
        describe(find->entry, commit);

    git_tree_free(tree);
    return !find->found && --find->left > 0;
}

bool tic_git_find(tic_git* git, const tic_cartridge* cart, const tic_script* main, tic_git_entry* entry)
{
    tic_git_result result;
    clear(&result);

    Find find = {.entry = entry, .left = 200};
    Compare own = {.same = true};
    git_revwalk* walker = NULL;
    git_oid id;

    if(writeTree(git->repo, cart, main, &id, &result) && git_tree_lookup(&find.tree, git->repo, &id) == 0 &&
       git_tree_walk(find.tree, GIT_TREEWALK_PRE, compareEntry, &own) == 0 && git_revwalk_new(&walker, git->repo) == 0)
    {
        find.files = own.count;
        git_reference_foreach_glob(git->repo, "refs/*", addRef, &(Refs){git->repo, walker, NULL, false});
        walk(git->repo, walker, sameCart, &find);
    }

    git_revwalk_free(walker);
    git_tree_free(find.tree);
    return find.found;
}

bool tic_git_distance(tic_git* git, s32* ahead, s32* behind)
{
    git_oid ours, theirs;
    const bool here = tipOf(git, Here, git->branch, &ours);
    const bool there = tipOf(git, There, git->branch, &theirs);

    *ahead = *behind = 0;

    if(here && there)
    {
        size_t mine = 0, yours = 0;
        git_graph_ahead_behind(&mine, &yours, git->repo, &ours, &theirs);
        *ahead = (s32)mine;
        *behind = (s32)yours;
    }
    else if(here)
        *ahead = countOnly(git->repo, &ours, "refs/remotes/origin/*", NULL);
    else if(there)
        *behind = countOnly(git->repo, &theirs, NULL, NULL);

    return there;
}

typedef struct
{
    tic_git_branch* branches;
    s32 count;
    s32 max;
} Branches;

static tic_git_branch* branchOf(Branches* list, const char* name)
{
    for(s32 i = 0; i < list->count; i++)
        if(strcmp(list->branches[i].name, name) == 0)
            return &list->branches[i];

    if(list->count == list->max)
        return NULL;

    tic_git_branch* branch = &list->branches[list->count++];
    *branch = (tic_git_branch){0};
    snprintf(branch->name, sizeof branch->name, "%s", name);
    return branch;
}

static int listHere(const char* ref, void* data)
{
    const char* name = nameIn(Here, ref);
    tic_git_branch* branch = name ? branchOf(data, name) : NULL;

    if(branch)
        branch->here = true;

    return 0;
}

static int listThere(const char* ref, void* data)
{
    const char* name = strcmp(ref, Default) != 0 ? nameIn(There, ref) : NULL;
    tic_git_branch* branch = name ? branchOf(data, name) : NULL;

    if(branch)
        branch->there = true;

    return 0;
}

static int byName(const void* a, const void* b)
{
    return strcmp(((const tic_git_branch*)a)->name, ((const tic_git_branch*)b)->name);
}

// Where a branch is now: here, or on origin when that is only ahead of here.
static bool lastOf(const tic_git* git, const char* name, git_oid* id)
{
    git_oid ours, theirs;
    const bool here = tipOf(git, Here, name, &ours);
    const bool there = tipOf(git, There, name, &theirs);

    if(here || there)
        *id = !here || (there && git_graph_descendant_of(git->repo, &theirs, &ours) == 1) ? theirs : ours;

    return here || there;
}

s32 tic_git_branches(tic_git* git, tic_git_branch* branches, s32 max)
{
    Branches list = {.branches = branches, .max = max};
    char first[TIC_GIT_BRANCH];
    git_oid head;

    // the current one is there with no commit too
    tic_git_branch* current = branchOf(&list, git->branch);

    if(current)
        current->current = current->here = true;

    git_reference_foreach_glob(git->repo, "refs/heads/*", listHere, &list);
    git_reference_foreach_glob(git->repo, "refs/remotes/origin/*", listThere, &list);
    qsort(branches, list.count, sizeof *branches, byName);

    readSymbolic(git->repo, Default, There, first);
    const bool started = tipOf(git, Here, git->branch, &head);

    for(s32 i = 0; i < list.count; i++)
    {
        tic_git_branch* branch = &branches[i];
        git_commit* commit = NULL;
        git_oid last;

        branch->first = strcmp(branch->name, first) == 0;

        if(!lastOf(git, branch->name, &last))
            continue;

        if(git_commit_lookup(&commit, git->repo, &last) == 0)
            branch->time = git_commit_time(commit);

        git_commit_free(commit);

        size_t more = 0, less = 0;

        if(branch->current)
            continue;

        if(!started)
            branch->news = countOnly(git->repo, &last, NULL, NULL);
        else if(git_graph_ahead_behind(&more, &less, git->repo, &last, &head) == 0)
            branch->news = (s32)more;
    }

    return list.count;
}

bool tic_git_create(tic_git* git, const char* name, const char* from, tic_git_result* result)
{
    clear(result);

    git_oid start, id;
    s32 valid = 0;

    if(strlen(name) >= TIC_GIT_BRANCH || git_branch_name_is_valid(&valid, name) != 0 || !valid)
    {
        snprintf(result->error, sizeof result->error, "not a name for a branch: %.64s", name);
        return false;
    }

    if(strcmp(git->branch, name) == 0 || lastOf(git, name, &id))
    {
        snprintf(result->error, sizeof result->error, "there is a %.64s already", name);
        return false;
    }

    // with no commit yet, the first one is the new branch's
    const bool started = from ? git_oid_fromstr(&start, from) == 0 : tipOf(git, Here, git->branch, &start);

    if((from && !started) || (started && !putBranch(git, name, &start)) || !useBranch(git, name))
        return fail(result, "can't make the branch");

    dropMerge(git);
    return true;
}

bool tic_git_switch(tic_git* git, const char* name, tic_git_result* result)
{
    clear(result);

    git_oid last;

    if(strlen(name) >= TIC_GIT_BRANCH || !lastOf(git, name, &last))
    {
        snprintf(result->error, sizeof result->error, "there is no branch %.64s", name);
        return false;
    }

    if(!putBranch(git, name, &last) || !useBranch(git, name))
        return fail(result, "can't change the branch");

    dropMerge(git);
    return true;
}

s32 tic_git_lost(tic_git* git, const char* name, bool there)
{
    git_oid id;
    char ref[REF];
    refOf(ref, there ? There : Here, name);

    return git_reference_name_to_id(&id, git->repo, ref) == 0 ? countOnly(git->repo, &id, "refs/*", ref) : 0;
}

bool tic_git_delete(tic_git* git, const char* name, tic_git_result* result)
{
    clear(result);

    git_oid id;

    if(strcmp(git->branch, name) == 0 || !tipOf(git, Here, name, &id))
    {
        snprintf(result->error, sizeof result->error, strcmp(git->branch, name) == 0 ? "%.64s is the branch in use" : "there is no branch %.64s here", name);
        return false;
    }

    return dropBranch(git, Here, name) || fail(result, "can't delete the branch");
}

// Sends one refspec to origin, over a connection of its own.
static bool sendRef(tic_git* git, char* spec, const git_oid* expected, const char* token, const char* what, tic_git_result* result)
{
    Login login;
    git_remote* remote = originFor(git, token, &login, result);

    if(!remote)
        return false;

    const git_strarray refspecs = {&spec, 1};
    git_push_options options;
    git_push_options_init(&options, GIT_PUSH_OPTIONS_VERSION);
    connectBy(&options.callbacks, &options.proxy_opts, &options.follow_redirects, &login);
    login.expected = expected;

    const int code = git_remote_push(remote, &refspecs, &options);
    bool done = code == 0;

    if(!done)
        failRemote(result, what, code, &login);
    else if(login.refused[0])
    {
        done = false;
        snprintf(result->error, sizeof result->error, "%s", login.refused);
    }

    git_remote_free(remote);
    return done;
}

bool tic_git_push(tic_git* git, const char* token, tic_git_result* result)
{
    static const char What[] = "can't push";

    clear(result);

    // by the name it has there, which another device may have changed
    Login login;
    git_remote* remote = originFor(git, token, &login, result);
    const bool met = remote && meet(git, remote, &login, What, result);

    git_remote_free(remote);

    if(!met)
        return false;

    char ref[REF], spec[REF * 2];
    refOf(ref, Here, git->branch);
    snprintf(spec, sizeof spec, "%s:%s", ref, ref);

    return sendRef(git, spec, NULL, token, What, result);
}

bool tic_git_delete_there(tic_git* git, const char* name, const char* token, tic_git_result* result)
{
    clear(result);

    git_oid id;

    if(!tipOf(git, There, name, &id))
    {
        snprintf(result->error, sizeof result->error, "there is no branch %.64s there", name);
        return false;
    }

    char ref[REF], spec[REF + 1];
    snprintf(spec, sizeof spec, ":%s", refOf(ref, Here, name));

    return sendRef(git, spec, &id, token, "can't delete it there", result);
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
static bool startMerge(tic_git* git, git_index* index, const git_oid* ours, const git_oid* theirs, const char* message, const char* name, const char* email, tic_git_result* result)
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
    snprintf(merge->message, sizeof merge->message, "%s", message);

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

    if(!tipOf(git, Here, git->branch, &head) || !git_oid_equal(&head, &merge->ours))
    {
        dropMerge(git);
        snprintf(result->error, sizeof result->error, "there is a new commit here: start again");
        return false;
    }

    git_commit *local = NULL, *remote = NULL;
    bool done = true;

    for(s32 i = 0; i < merge->count && done; i++)
        done = settle(git, &merge->files[i]);

    if(done && git_commit_lookup(&local, git->repo, &merge->ours) == 0 && git_commit_lookup(&remote, git->repo, &merge->theirs) == 0 && git_index_write_tree_to(&tree, merge->index, git->repo) == 0)
    {
        const git_commit* parents[] = {local, remote};
        done = makeCommit(git->repo, &tree, parents, 2, merge->message, name, email, result);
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
    static const char What[] = "can't fetch";

    clear(result);

    Login login;
    git_remote* remote = originFor(git, token, &login, result);
    bool done = remote && meet(git, remote, &login, What, result);

    if(done)
    {
        git_fetch_options options;
        git_fetch_options_init(&options, GIT_FETCH_OPTIONS_VERSION);
        connectBy(&options.callbacks, &options.proxy_opts, &options.follow_redirects, &login);

        // what is gone there goes before the rest comes: a branch "a" would be
        // in the way of an "a/b"
        git_remote_prune(remote, NULL);

        const int code = git_remote_fetch(remote, NULL, &options, NULL);
        done = code == 0 || failRemote(result, What, code, &login);
    }

    git_remote_free(remote);
    return done;
}

bool tic_git_pull(tic_git* git, const char* token, const char* name, const char* email, tic_git_result* result)
{
    return tic_git_fetch(git, token, result) && tic_git_join(git, name, email, result);
}

// A commit into the current branch: a fast-forward, or a commit that has both.
static bool joinCommit(tic_git* git, const git_oid* theirs, const char* message, const char* name, const char* email, tic_git_result* result)
{
    // no base, all zeros, when the two sides never met
    git_oid ours, base = {{0}};
    const bool started = tipOf(git, Here, git->branch, &ours);
    const bool met = started && git_merge_base(&base, git->repo, &ours, theirs) == 0;

    // nothing new there
    if(met && git_oid_equal(&base, theirs))
    {
        result->unchanged = true;
        return true;
    }

    // nothing here yet, or nothing new here: the branch moves to theirs
    if(!started || (met && git_oid_equal(&base, &ours)))
        return putBranch(git, git->branch, theirs) || fail(result, "can't move the branch");

    git_commit *local = NULL, *remote = NULL;
    git_index* index = NULL;
    bool done = false;

    if(git_commit_lookup(&local, git->repo, &ours) == 0 && git_commit_lookup(&remote, git->repo, theirs) == 0 && git_merge_commits(&index, git->repo, local, remote, NULL) == 0)
    {
        if(git_index_has_conflicts(index))
        {
            // takes the index
            done = startMerge(git, index, &ours, theirs, message, name, email, result);
            index = NULL;
        }
        else
        {
            git_oid tree;
            const git_commit* parents[] = {local, remote};

            done = (git_index_write_tree_to(&tree, index, git->repo) == 0 || fail(result, "can't merge")) &&
                   makeCommit(git->repo, &tree, parents, 2, message, name, email, result);
        }
    }
    else
        fail(result, "can't merge");

    git_index_free(index);
    git_commit_free(remote);
    git_commit_free(local);

    return done;
}

bool tic_git_join(tic_git* git, const char* name, const char* email, tic_git_result* result)
{
    clear(result);
    dropMerge(git);

    git_oid theirs;

    if(!tipOf(git, There, git->branch, &theirs))
    {
        // the branch is not on origin yet
        result->unchanged = true;
        return true;
    }

    char message[TIC_GIT_BRANCH + 16];
    snprintf(message, sizeof message, "Merge origin/%s", git->branch);

    return joinCommit(git, &theirs, message, name, email, result);
}

bool tic_git_merge(tic_git* git, const char* branch, const char* name, const char* email, tic_git_result* result)
{
    clear(result);
    dropMerge(git);

    git_oid theirs;

    if(strlen(branch) >= TIC_GIT_BRANCH || !lastOf(git, branch, &theirs))
    {
        snprintf(result->error, sizeof result->error, "there is no branch %.64s", branch);
        return false;
    }

    char message[TIC_GIT_BRANCH + 16];
    snprintf(message, sizeof message, "Merge %s", branch);

    return joinCommit(git, &theirs, message, name, email, result);
}
