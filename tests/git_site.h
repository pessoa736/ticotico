/* A repository as a site keeps it, made and changed there with libgit2 alone,
 * for the tests of the git module and of its screen: a person pressed "new",
 * and a README and a license came with it.
 */

#pragma once

#include <assert.h>
#include <git2.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

// One with nothing in it, that opens with this branch.
static void siteMake(const char* path, const char* branch)
{
    git_repository* repo = NULL;
    git_repository_init_options options;

    git_repository_init_options_init(&options, GIT_REPOSITORY_INIT_OPTIONS_VERSION);
    options.flags = GIT_REPOSITORY_INIT_BARE | GIT_REPOSITORY_INIT_MKPATH;
    options.initial_head = branch;

    assert(git_repository_init_ext(&repo, path, &options) == 0);
    git_repository_free(repo);
}

static git_repository* siteOpen(const char* path)
{
    git_repository* repo = NULL;
    assert(git_repository_open_bare(&repo, path) == 0);
    return repo;
}

// A file more on a branch, or a branch that starts with it.
static void siteAdd(const char* path, const char* branch, const char* name)
{
    git_repository* repo = siteOpen(path);
    git_oid blob, tree, id;
    git_commit* parent = NULL;
    git_tree *old = NULL, *next = NULL;
    git_treebuilder* builder = NULL;
    git_signature* who = NULL;
    char ref[128];

    snprintf(ref, sizeof ref, "refs/heads/%s", branch);

    if(git_reference_name_to_id(&id, repo, ref) == 0)
        assert(git_commit_lookup(&parent, repo, &id) == 0 && git_commit_tree(&old, parent) == 0);

    assert(git_blob_create_from_buffer(&blob, repo, "# game\n", 7) == 0);
    assert(git_treebuilder_new(&builder, repo, old) == 0);
    assert(git_treebuilder_insert(NULL, builder, name, &blob, GIT_FILEMODE_BLOB) == 0);
    assert(git_treebuilder_write(&tree, builder) == 0);
    assert(git_tree_lookup(&next, repo, &tree) == 0);
    assert(git_signature_now(&who, "Site", "site@example.com") == 0);

    const git_commit* parents[] = {parent};
    assert(git_commit_create(&id, repo, ref, who, who, NULL, name, next, parent ? 1 : 0, parents) == 0);

    git_signature_free(who);
    git_treebuilder_free(builder);
    git_tree_free(next);
    git_tree_free(old);
    git_commit_free(parent);
    git_repository_free(repo);
}

// Whether a branch has a file; its name alone asks for the branch.
static bool siteHas(const char* path, const char* branch, const char* name)
{
    git_repository* repo = siteOpen(path);
    git_object* object = NULL;
    char what[128];

    snprintf(what, sizeof what, "refs/heads/%s%s%s", branch, name ? ":" : "", name ? name : "");
    const bool has = git_revparse_single(&object, repo, what) == 0;

    git_object_free(object);
    git_repository_free(repo);
    return has;
}

// Another branch to open with; with rename, it is the old one's new name.
static void siteFirst(const char* path, const char* branch, bool rename)
{
    git_repository* repo = siteOpen(path);
    git_reference *head = NULL, *moved = NULL;
    char ref[128];

    snprintf(ref, sizeof ref, "refs/heads/%s", branch);

    if(rename)
        assert(git_repository_head(&head, repo) == 0 && git_branch_move(&moved, head, branch, 0) == 0);

    assert(git_repository_set_head(repo, ref) == 0);

    git_reference_free(moved);
    git_reference_free(head);
    git_repository_free(repo);
}

static void siteDelete(const char* path, const char* branch)
{
    git_repository* repo = siteOpen(path);
    char ref[128];

    snprintf(ref, sizeof ref, "refs/heads/%s", branch);
    assert(git_reference_remove(repo, ref) == 0);
    git_repository_free(repo);
}
