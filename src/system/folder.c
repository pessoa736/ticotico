#include "folder.h"
#include "studio/system.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>
#endif

#if defined(_WIN32)
#define SEPARATOR "\\"
typedef wchar_t PathChar;
#else
#define SEPARATOR "/"
typedef char PathChar;
#endif

enum
{
    PathSize = 4096,

    // Deeper than any cart's folder: a junction to a folder above itself never
    // ends on its own.
    MaxDepth = 64,
};

// A path that names are added to and taken from as the tree is walked, so its
// depth costs no stack.
typedef struct
{
    PathChar text[PathSize];
    size_t length;
} Path;

////// what differs between the systems //////

#if defined(_WIN32)

static bool pathSet(Path* path, const char* text)
{
    const int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, path->text, PathSize);
    path->length = size > 0 ? (size_t)size - 1 : 0;

    return size > 0;
}

static size_t nameLength(const PathChar* name)
{
    return wcslen(name);
}

static bool isDir(const Path* path)
{
    const DWORD attributes = GetFileAttributesW(path->text);

    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

static bool makeDir(const Path* path)
{
    return CreateDirectoryW(path->text, NULL) != 0;
}

static bool moveDir(const Path* from, const Path* to)
{
    return MoveFileW(from->text, to->text) != 0;
}

static unsigned long processId(void)
{
    return GetCurrentProcessId();
}

#else

static bool pathSet(Path* path, const char* text)
{
    path->length = strlen(text);

    if(path->length >= PathSize)
        return false;

    memcpy(path->text, text, path->length + 1);

    return true;
}

static size_t nameLength(const PathChar* name)
{
    return strlen(name);
}

static bool isDir(const Path* path)
{
    struct stat info;

    return stat(path->text, &info) == 0 && S_ISDIR(info.st_mode);
}

static bool makeDir(const Path* path)
{
    return mkdir(path->text, 0777) == 0;
}

static bool moveDir(const Path* from, const Path* to)
{
    return rename(from->text, to->text) == 0;
}

static unsigned long processId(void)
{
    return (unsigned long)getpid();
}

#endif

////// the walk //////

static bool isSeparator(PathChar c)
{
#if defined(_WIN32)
    return c == '/' || c == '\\';
#else
    return c == '/';
#endif
}

static bool pathAdd(Path* path, const PathChar* name)
{
    const size_t length = nameLength(name);

    if(path->length + 1 + length >= PathSize)
        return false;

    path->text[path->length] = SEPARATOR[0];
    memcpy(path->text + path->length + 1, name, (length + 1) * sizeof *name);
    path->length += 1 + length;

    return true;
}

static void pathCut(Path* path, size_t length)
{
    path->length = length;
    path->text[length] = 0;
}

// Without the separator at the end, which a rename does not want.
static bool pathFolder(Path* path, const char* folder)
{
    if(!pathSet(path, folder))
        return false;

    size_t length = path->length;

    while(length > 1 && isSeparator(path->text[length - 1]))
        length--;

    pathCut(path, length);

    return length > 0;
}

static bool isSelf(const PathChar* name)
{
    return name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0));
}

#if defined(_WIN32)

typedef struct
{
    HANDLE find;
    WIN32_FIND_DATAW item;
    bool first;
} Dir;

static bool dirOpen(Dir* dir, Path* path)
{
    const size_t length = path->length;

    if(!pathAdd(path, L"*"))
        return false;

    dir->find = FindFirstFileW(path->text, &dir->item);
    dir->first = true;
    pathCut(path, length);

    return dir->find != INVALID_HANDLE_VALUE;
}

// The next name, or NULL at the end; `ok` turns false if it stopped before it.
static const PathChar* dirNext(Dir* dir, bool* ok)
{
    if(!dir->first && !FindNextFileW(dir->find, &dir->item))
    {
        *ok = *ok && GetLastError() == ERROR_NO_MORE_FILES;
        return NULL;
    }

    dir->first = false;

    return dir->item.cFileName;
}

static void dirClose(Dir* dir)
{
    FindClose(dir->find);
}

#else

typedef DIR* Dir;

static bool dirOpen(Dir* dir, Path* path)
{
    *dir = opendir(path->text);

    return *dir != NULL;
}

static const PathChar* dirNext(Dir* dir, bool* ok)
{
    errno = 0;
    const struct dirent* item = readdir(*dir);

    if(item)
        return item->d_name;

    *ok = *ok && errno == 0;

    return NULL;
}

static void dirClose(Dir* dir)
{
    closedir(*dir);
}

#endif

static bool removeTree(Path* path)
{
#if defined(_WIN32)
    // git makes its objects read-only, and those can't be deleted.
    SetFileAttributesW(path->text, FILE_ATTRIBUTE_NORMAL);

    if(!isDir(path))
        return DeleteFileW(path->text) != 0;
#else
    struct stat info;

    if(lstat(path->text, &info) != 0)
        return false;

    if(!S_ISDIR(info.st_mode))
        return unlink(path->text) == 0;

    chmod(path->text, 0700);
#endif

    const size_t length = path->length;
    bool ok = true;
    Dir dir;

    if(!dirOpen(&dir, path))
        return false;

    for(const PathChar* name; (name = dirNext(&dir, &ok));)
        if(!isSelf(name))
        {
            ok = pathAdd(path, name) && removeTree(path) && ok;
            pathCut(path, length);
        }

    dirClose(&dir);

#if defined(_WIN32)
    return RemoveDirectoryW(path->text) != 0 && ok;
#else
    return rmdir(path->text) == 0 && ok;
#endif
}

#if !defined(_WIN32)

static bool copyBytes(int from, int to)
{
    static char buffer[1 << 16];

    for(;;)
    {
        const ssize_t size = read(from, buffer, sizeof buffer);

        if(size == 0)
            return true;

        if(size < 0)
        {
            if(errno == EINTR)
                continue;

            return false;
        }

        for(ssize_t done = 0; done < size;)
        {
            const ssize_t wrote = write(to, buffer + done, (size_t)(size - done));

            if(wrote > 0)
                done += wrote;
            else if(wrote == 0 || errno != EINTR)
                return false;
        }
    }
}

// With its date and its permissions: a language server in the folder has to
// stay a program.
static bool copyFile(const Path* from, const Path* to, const struct stat* info)
{
    bool ok = false;
    const int in = open(from->text, O_RDONLY);

    if(in >= 0)
    {
        const int out = open(to->text, O_WRONLY | O_CREAT | O_EXCL, 0600);

        if(out >= 0)
        {
            ok = copyBytes(in, out) && fchmod(out, info->st_mode & 0777) == 0;
            ok = close(out) == 0 && ok;
        }

        close(in);
    }

    const struct utimbuf times = {.actime = info->st_atime, .modtime = info->st_mtime};

    return ok && utime(to->text, &times) == 0;
}

// A link goes on pointing at the same place, which a relative one would not
// from another folder.
static bool copyLink(const Path* from, const Path* to)
{
    char target[PathSize];
    char* full = realpath(from->text, NULL);
    ssize_t size;

    if(full)
        size = snprintf(target, sizeof target, "%s", full);
    else
        size = readlink(from->text, target, sizeof target - 1);

    free(full);

    if(size < 0 || size >= (ssize_t)sizeof target)
        return false;

    target[size] = '\0';

    return symlink(target, to->text) == 0;
}

#endif

static bool copyTree(Path* from, Path* to, s32 depth)
{
    if(depth > MaxDepth)
        return false;

#if defined(_WIN32)
    // The date goes with it, and so should the attributes; Wine leaves those.
    if(!isDir(from))
        return CopyFileW(from->text, to->text, TRUE) && SetFileAttributesW(to->text, GetFileAttributesW(from->text));
#else
    struct stat info;

    // The folder itself may be a link; what is in it is copied all the same.
    if((depth ? lstat(from->text, &info) : stat(from->text, &info)) != 0)
        return false;

    if(S_ISLNK(info.st_mode))
        return copyLink(from, to);

    if(S_ISREG(info.st_mode))
        return copyFile(from, to, &info);

    // A socket or a pipe holds nothing to keep.
    if(!S_ISDIR(info.st_mode))
        return true;
#endif

    if(!makeDir(to))
        return false;

    const size_t fromLength = from->length;
    const size_t toLength = to->length;
    bool ok = true;
    Dir dir;

    if(!dirOpen(&dir, from))
        return false;

    for(const PathChar* name; ok && (name = dirNext(&dir, &ok));)
        if(!isSelf(name))
        {
            ok = pathAdd(from, name) && pathAdd(to, name) && copyTree(from, to, depth + 1);
            pathCut(from, fromLength);
            pathCut(to, toLength);
        }

    dirClose(&dir);

#if !defined(_WIN32)
    ok = ok && chmod(to->text, info.st_mode & 0777) == 0;
#endif

    return ok;
}

const char* folder_adopt(const char* own, const char* old)
{
    static Path ownPath, from, to;

    if(!pathFolder(&ownPath, own) || !pathFolder(&from, old) || isDir(&ownPath) || !isDir(&from))
        return own;

    // Under another name until it is whole, so that a copy cut short is never
    // taken for the folder.
    char part[PathSize];
    snprintf(part, sizeof part, "%.*s.%lu.part", (int)(strlen(own) - 1), own, processId());

    if(!pathFolder(&to, part))
        return old;

    if(copyTree(&from, &to, 0) && moveDir(&to, &ownPath))
        return own;

    // Back to its start: the walk may have stopped in the middle.
    if(pathFolder(&to, part))
        removeTree(&to);

    // Another window may have got there first.
    return isDir(&ownPath) ? own : old;
}

// Every folder on the way: a fresh machine has none of them.
static void makeAll(const char* folder)
{
    static Path path;

    if(!pathSet(&path, folder))
        return;

    for(size_t i = 1; i < path.length; i++)
        if(isSeparator(path.text[i]))
        {
            const PathChar separator = path.text[i];

            path.text[i] = 0;
            makeDir(&path);
            path.text[i] = separator;
        }
}

static void dataFolder(char* out, size_t size)
{
#if defined(_WIN32)

    // The wide one: the other is in the machine's code page, and a name with an
    // accent in it would be lost.
    const wchar_t* data = _wgetenv(L"APPDATA");

    if(!data || !WideCharToMultiByte(CP_UTF8, 0, data, -1, out, (int)size, NULL, NULL))
        snprintf(out, size, ".");

#else

    const char* home = getenv("HOME");

    if(!home)
        home = ".";

#if defined(__APPLE__)
    snprintf(out, size, "%s/Library/Application Support", home);
#else
    const char* data = getenv("XDG_DATA_HOME");

    if(data && *data)
        snprintf(out, size, "%s", data);
    else
        snprintf(out, size, "%s/.local/share", home);
#endif

#endif
}

const char* folder_desktop(void)
{
    static char own[TICNAME_MAX];
    static char old[TICNAME_MAX];

    // With room for the names that come after it.
    char data[TICNAME_MAX - sizeof(TIC_PACKAGE TIC_FOLDER TIC_NAME) - 4];

    dataFolder(data, sizeof data);
    snprintf(old, sizeof old, "%s" SEPARATOR TIC_PACKAGE SEPARATOR TIC_FOLDER SEPARATOR, data);

#if defined(BUILD_EDITORS)
    snprintf(own, sizeof own, "%s" SEPARATOR TIC_NAME SEPARATOR, data);
    const char* folder = folder_adopt(own, old);
#else
    (void)own;
    const char* folder = old;
#endif

    makeAll(folder);

    return folder;
}
