/* The folder a desktop keeps the files in, and the copy of TIC-80's folder that
 * the first run makes: src/system/folder.c over real folders, on each system.
 *
 * Target folder-test in cmake/tests.cmake; `ctest -R folder` runs it.
 */
#include "system/folder.h"
#include "studio/system.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(_WIN32)
#define SEP "\\"
#else
#define SEP "/"
#endif

// An accent, for the machine's code page not to be what carries it.
#define DATA "dados \xc3\xa9"

static char Root[1024];

static const char* at(const char* name)
{
    static char paths[8][2048];
    static s32 next;

    char* path = paths[next++ % COUNT_OF(paths)];
    snprintf(path, sizeof paths[0], "%s" SEP "%s", Root, name);

    return path;
}

#if defined(_WIN32)

static const wchar_t* wide(const char* text)
{
    static wchar_t texts[4][2048];
    static s32 next;

    wchar_t* out = texts[next++ % COUNT_OF(texts)];
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out, 2048);

    return out;
}

static void makeDir(const char* path)
{
    assert(CreateDirectoryW(wide(path), NULL));
}

static FILE* openFile(const char* path, const char* mode)
{
    return _wfopen(wide(path), wide(mode));
}

static bool exists(const char* path)
{
    return GetFileAttributesW(wide(path)) != INVALID_FILE_ATTRIBUTES;
}

static s32 countItems(const char* path)
{
    char all[2048];
    snprintf(all, sizeof all, "%s\\*", path);

    WIN32_FIND_DATAW item;
    const HANDLE find = FindFirstFileW(wide(all), &item);
    assert(find != INVALID_HANDLE_VALUE);

    s32 count = 0;
    do
        count++;
    while(FindNextFileW(find, &item));
    FindClose(find);

    return count - 2;
}

static void makeRoot(void)
{
    wchar_t temp[MAX_PATH];
    assert(GetTempPathW(MAX_PATH, temp));

    char utf[1024];
    WideCharToMultiByte(CP_UTF8, 0, temp, -1, utf, sizeof utf, NULL, NULL);
    snprintf(Root, sizeof Root, "%stic80-folder-%lu-%lu", utf, GetCurrentProcessId(), GetTickCount());
    makeDir(Root);
}

static void setData(const char* path)
{
    assert(_wputenv_s(L"APPDATA", wide(path)) == 0);
}

static void protect(const char* path, bool on)
{
    assert(SetFileAttributesW(wide(path), on ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL));
}

static bool isProtected(const char* path)
{
    return (GetFileAttributesW(wide(path)) & FILE_ATTRIBUTE_READONLY) != 0;
}

#else

static void makeDir(const char* path)
{
    assert(mkdir(path, 0777) == 0);
}

static FILE* openFile(const char* path, const char* mode)
{
    return fopen(path, mode);
}

static bool exists(const char* path)
{
    struct stat info;

    return lstat(path, &info) == 0;
}

static s32 countItems(const char* path)
{
    DIR* dir = opendir(path);
    assert(dir);

    s32 count = 0;
    while(readdir(dir))
        count++;
    closedir(dir);

    return count - 2;
}

static void makeRoot(void)
{
    const char* temp = getenv("TMPDIR");
    snprintf(Root, sizeof Root, "%s/tic80-folder-XXXXXX", temp ? temp : "/tmp");
    assert(mkdtemp(Root));
}

static void setData(const char* path)
{
    assert(setenv("HOME", path, 1) == 0);
    assert(unsetenv("XDG_DATA_HOME") == 0);
}

static void protect(const char* path, bool on)
{
    assert(chmod(path, on ? 0555 : 0755) == 0);
}

static bool isProtected(const char* path)
{
    struct stat info;
    assert(stat(path, &info) == 0);

    return (info.st_mode & 0777) == 0555;
}

#endif

static void writeFile(const char* path, const char* text, size_t size)
{
    FILE* file = openFile(path, "wb");
    assert(file);
    assert(fwrite(text, 1, size, file) == size);
    assert(fclose(file) == 0);
}

static void checkFile(const char* path, const char* text, size_t size)
{
    FILE* file = openFile(path, "rb");
    assert(file);

    char* data = malloc(size + 1);
    assert(fread(data, 1, size + 1, file) == size);
    assert(memcmp(data, text, size) == 0);
    free(data);
    fclose(file);
}

enum
{
    BigSize = 200000
};

static char Big[BigSize];

// A folder as TIC-80 leaves it, and as git and a language server do.
static void fillOld(const char* old)
{
    char path[2048];

#define PATH(name) (snprintf(path, sizeof path, "%s" SEP "%s", old, name), path)
    makeDir(old);
    writeFile(PATH("jogo.tic"), "cart", 4);
    writeFile(PATH("vazio.txt"), "", 0);
    makeDir(PATH(".local"));
    writeFile(PATH(".local" SEP "git.txt"), "token", 5);
    makeDir(PATH(".local" SEP "git"));
    writeFile(PATH(".local" SEP "git" SEP "objeto"), Big, BigSize);
    protect(PATH(".local" SEP "git" SEP "objeto"), true);
    makeDir(PATH("fase \xc3\xa7"));
    writeFile(PATH("fase \xc3\xa7" SEP "mapa.tico"), "map", 3);
#undef PATH
}

static void checkFolder(const char* folder)
{
    char path[2048];

#define PATH(name) (snprintf(path, sizeof path, "%s" SEP "%s", folder, name), path)
    assert(countItems(folder) == 4);
    checkFile(PATH("jogo.tic"), "cart", 4);
    checkFile(PATH("vazio.txt"), "", 0);
    checkFile(PATH(".local" SEP "git.txt"), "token", 5);
    checkFile(PATH(".local" SEP "git" SEP "objeto"), Big, BigSize);
    assert(isProtected(PATH(".local" SEP "git" SEP "objeto")));
    checkFile(PATH("fase \xc3\xa7" SEP "mapa.tico"), "map", 3);
#undef PATH
}

static void testAdopt(void)
{
    makeDir(at("a"));

    char own[2048], old[2048];
    snprintf(own, sizeof own, "%s" SEP, at("a" SEP "own"));
    snprintf(old, sizeof old, "%s" SEP, at("a" SEP "old"));

    // Neither is there: a fresh machine, and nothing is made here.
    assert(folder_adopt(own, old) == own);
    assert(countItems(at("a")) == 0);

    fillOld(at("a" SEP "old"));
    assert(folder_adopt(own, old) == own);
    checkFolder(at("a" SEP "own"));
    checkFolder(at("a" SEP "old"));

    // Nothing but the two: the copy's first name is gone.
    assert(countItems(at("a")) == 2);

    // Only once: what is in the old one later stays there.
    writeFile(at("a" SEP "old" SEP "depois.tic"), "x", 1);
    writeFile(at("a" SEP "own" SEP "jogo.tic"), "mudou", 5);
    assert(folder_adopt(own, old) == own);
    assert(!exists(at("a" SEP "own" SEP "depois.tic")));
    checkFile(at("a" SEP "own" SEP "jogo.tic"), "mudou", 5);

    puts("adopt ok");
}

// A folder deeper than the walk goes: the copy fails in the middle, with files
// already copied.
static void testFailure(void)
{
    makeDir(at("b"));
    fillOld(at("b" SEP "old"));

    char path[2048];
    snprintf(path, sizeof path, "%s", at("b" SEP "old" SEP "d"));

    for(s32 i = 0; i < 70; i++)
    {
        makeDir(path);
        strcat(path, SEP "d");
    }

    char own[2048], old[2048];
    snprintf(own, sizeof own, "%s" SEP, at("b" SEP "own"));
    snprintf(old, sizeof old, "%s" SEP, at("b" SEP "old"));

    assert(folder_adopt(own, old) == old);
    assert(countItems(at("b")) == 1);
    assert(countItems(at("b" SEP "old")) == 5);

    puts("failure ok");
}

#if !defined(_WIN32)
static void testLinks(void)
{
    makeDir(at("c"));
    makeDir(at("c/fora"));
    writeFile(at("c/fora/x.tic"), "fora", 4);
    makeDir(at("c/old"));
    assert(symlink("../fora", at("c/old/link")) == 0);
    assert(symlink("nada", at("c/old/solto")) == 0);
    assert(symlink(".", at("c/old/volta")) == 0);

    char own[2048], old[2048];
    snprintf(own, sizeof own, "%s/", at("c/own"));
    snprintf(old, sizeof old, "%s/", at("c/old"));
    assert(folder_adopt(own, old) == own);

    struct stat info;
    assert(lstat(at("c/own/link"), &info) == 0 && S_ISLNK(info.st_mode));
    assert(lstat(at("c/own/volta"), &info) == 0 && S_ISLNK(info.st_mode));
    assert(exists(at("c/own/solto")));
    checkFile(at("c/own/link/x.tic"), "fora", 4);

    puts("links ok");
}
#endif

static void testDesktop(void)
{
#if defined(_WIN32)
#define BASE DATA
#elif defined(__APPLE__)
#define BASE DATA SEP "Library" SEP "Application Support"
    makeDir(at(DATA));
    makeDir(at(DATA SEP "Library"));
#else
#define BASE DATA SEP ".local" SEP "share"
    makeDir(at(DATA));
    makeDir(at(DATA SEP ".local"));
#endif
    makeDir(at(BASE));
    setData(at(DATA));

    makeDir(at(BASE SEP TIC_PACKAGE));
    fillOld(at(BASE SEP TIC_PACKAGE SEP TIC_FOLDER));

    char own[2048];
    snprintf(own, sizeof own, "%s" SEP, at(BASE SEP TIC_NAME));

    assert(strcmp(folder_desktop(), own) == 0);
    checkFolder(at(BASE SEP TIC_NAME));
    assert(strcmp(folder_desktop(), own) == 0);

    // A fresh machine, where not even the way to it is there.
    setData(at("novo"));
    assert(exists(folder_desktop()));
    assert(countItems(folder_desktop()) == 0);

    puts("desktop ok");
}

int main(void)
{
    for(s32 i = 0; i < BigSize; i++)
        Big[i] = (char)(i * 7 + i / 251);

    // A failed assert ends the process with what it printed still held.
    setvbuf(stdout, NULL, _IONBF, 0);

    makeRoot();
    testAdopt();
    testFailure();
#if !defined(_WIN32)
    testLinks();
#endif
    testDesktop();

    puts("folder ok");
    return 0;
}
