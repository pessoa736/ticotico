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

#include "typeckfiles.h"
#include "typecheck.h"
#include "fs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char* slashAfter(const char* folder)
{
    const size_t size = strlen(folder);

    return size && folder[size - 1] != '/' && folder[size - 1] != '\\' ? "/" : "";
}

bool typeck_find(const char* folder, char* out, s32 size)
{
    const char* named = getenv("TIC80_TYPESCRIPT");

    if(!folder)
        folder = "";

    if(named && *named)
        snprintf(out, (size_t)size, "%s", named);
    else
        snprintf(out, (size_t)size, "%s%stypescript/typescript.js", folder, slashAfter(folder));

    return fs_exists(out);
}

#if defined(TIC_TYPECHECK)

#include <zlib.h>

// --- Whether it is the package -------------------------------------------------

// dist.integrity of the version in the npm registry
static const u8 PackageDigest[TYPECK_DIGEST] = {
    0x8e,
    0x5d,
    0x6f,
    0x67,
    0x33,
    0xc3,
    0x8a,
    0x72,
    0xeb,
    0xf5,
    0xe5,
    0x2d,
    0xdc,
    0x9f,
    0xed,
    0xed,
    0x5e,
    0x85,
    0x80,
    0xd1,
    0x30,
    0xf5,
    0x08,
    0xef,
    0x04,
    0xf7,
    0x72,
    0xb3,
    0x3f,
    0x4a,
    0x7d,
    0x00,
    0xc3,
    0xe3,
    0x57,
    0xd0,
    0xac,
    0x2d,
    0x98,
    0xe2,
    0xf2,
    0x90,
    0x76,
    0x26,
    0x94,
    0xa4,
    0x54,
    0xf8,
    0x6d,
    0x79,
    0x5b,
    0xd5,
    0x11,
    0xe1,
    0x2e,
    0x9a,
    0x7c,
    0xc2,
    0xd9,
    0xba,
    0x33,
    0x94,
    0xe0,
    0x4b,
};

enum
{
    ShaBlock = 128,
    ShaRounds = 80,
};

static u64 turn(u64 x, s32 bits)
{
    return x >> bits | x << (64 - bits);
}

static void shaBlock(u64 state[8], const u8* data)
{
    static const u64 Keys[ShaRounds] = {
        0x428a2f98d728ae22ull,
        0x7137449123ef65cdull,
        0xb5c0fbcfec4d3b2full,
        0xe9b5dba58189dbbcull,
        0x3956c25bf348b538ull,
        0x59f111f1b605d019ull,
        0x923f82a4af194f9bull,
        0xab1c5ed5da6d8118ull,
        0xd807aa98a3030242ull,
        0x12835b0145706fbeull,
        0x243185be4ee4b28cull,
        0x550c7dc3d5ffb4e2ull,
        0x72be5d74f27b896full,
        0x80deb1fe3b1696b1ull,
        0x9bdc06a725c71235ull,
        0xc19bf174cf692694ull,
        0xe49b69c19ef14ad2ull,
        0xefbe4786384f25e3ull,
        0x0fc19dc68b8cd5b5ull,
        0x240ca1cc77ac9c65ull,
        0x2de92c6f592b0275ull,
        0x4a7484aa6ea6e483ull,
        0x5cb0a9dcbd41fbd4ull,
        0x76f988da831153b5ull,
        0x983e5152ee66dfabull,
        0xa831c66d2db43210ull,
        0xb00327c898fb213full,
        0xbf597fc7beef0ee4ull,
        0xc6e00bf33da88fc2ull,
        0xd5a79147930aa725ull,
        0x06ca6351e003826full,
        0x142929670a0e6e70ull,
        0x27b70a8546d22ffcull,
        0x2e1b21385c26c926ull,
        0x4d2c6dfc5ac42aedull,
        0x53380d139d95b3dfull,
        0x650a73548baf63deull,
        0x766a0abb3c77b2a8ull,
        0x81c2c92e47edaee6ull,
        0x92722c851482353bull,
        0xa2bfe8a14cf10364ull,
        0xa81a664bbc423001ull,
        0xc24b8b70d0f89791ull,
        0xc76c51a30654be30ull,
        0xd192e819d6ef5218ull,
        0xd69906245565a910ull,
        0xf40e35855771202aull,
        0x106aa07032bbd1b8ull,
        0x19a4c116b8d2d0c8ull,
        0x1e376c085141ab53ull,
        0x2748774cdf8eeb99ull,
        0x34b0bcb5e19b48a8ull,
        0x391c0cb3c5c95a63ull,
        0x4ed8aa4ae3418acbull,
        0x5b9cca4f7763e373ull,
        0x682e6ff3d6b2b8a3ull,
        0x748f82ee5defb2fcull,
        0x78a5636f43172f60ull,
        0x84c87814a1f0ab72ull,
        0x8cc702081a6439ecull,
        0x90befffa23631e28ull,
        0xa4506cebde82bde9ull,
        0xbef9a3f7b2c67915ull,
        0xc67178f2e372532bull,
        0xca273eceea26619cull,
        0xd186b8c721c0c207ull,
        0xeada7dd6cde0eb1eull,
        0xf57d4f7fee6ed178ull,
        0x06f067aa72176fbaull,
        0x0a637dc5a2c898a6ull,
        0x113f9804bef90daeull,
        0x1b710b35131c471bull,
        0x28db77f523047d84ull,
        0x32caab7b40c72493ull,
        0x3c9ebe0a15c9bebcull,
        0x431d67c49c100d4cull,
        0x4cc5d4becb3e42b6ull,
        0x597f299cfc657e2aull,
        0x5fcb6fab3ad6faecull,
        0x6c44198c4a475817ull,
    };

    u64 w[ShaRounds];

    for(s32 i = 0; i < 16; i++)
    {
        w[i] = 0;

        for(s32 b = 0; b < 8; b++)
            w[i] = w[i] << 8 | data[i * 8 + b];
    }

    for(s32 i = 16; i < ShaRounds; i++)
    {
        const u64 a = w[i - 15], b = w[i - 2];

        w[i] = w[i - 16] + (turn(a, 1) ^ turn(a, 8) ^ a >> 7) + w[i - 7] + (turn(b, 19) ^ turn(b, 61) ^ b >> 6);
    }

    u64 s[8];
    memcpy(s, state, sizeof s);

    for(s32 i = 0; i < ShaRounds; i++)
    {
        const u64 one = s[7] + (turn(s[4], 14) ^ turn(s[4], 18) ^ turn(s[4], 41)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + Keys[i] + w[i];
        const u64 two = (turn(s[0], 28) ^ turn(s[0], 34) ^ turn(s[0], 39)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));

        memmove(s + 1, s, 7 * sizeof s[0]);
        s[4] += one;
        s[0] = one + two;
    }

    for(s32 i = 0; i < 8; i++)
        state[i] += s[i];
}

void typeck_digest(const void* data, size_t size, u8 digest[TYPECK_DIGEST])
{
    u64 state[8] = {0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull, 0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull};

    const u8* bytes = data;
    const size_t whole = size / ShaBlock * ShaBlock;

    for(size_t at = 0; at < whole; at += ShaBlock)
        shaBlock(state, bytes + at);

    // the rest, a one, zeros, and the size in bits
    u8 last[2 * ShaBlock] = {0};
    const size_t rest = size - whole;
    const size_t end = rest + 1 + 16 > ShaBlock ? 2 * ShaBlock : ShaBlock;

    if(rest)
        memcpy(last, bytes + whole, rest);

    last[rest] = 0x80;

    for(s32 i = 0; i < 8; i++)
        last[end - 1 - i] = (u8)((u64)size * 8 >> (8 * i));

    for(size_t at = 0; at < end; at += ShaBlock)
        shaBlock(state, last + at);

    for(s32 i = 0; i < TYPECK_DIGEST; i++)
        digest[i] = (u8)(state[i / 8] >> (56 - i % 8 * 8));
}

// --- The files out of it ---------------------------------------------------------

enum
{
    TarBlock = 512,
    TarName = 100,
    TarSizeAt = 124,
    TarSizeDigits = 12,
    TarTypeAt = 156,

    // no file of the package is near it
    FileMax = 32 * 1024 * 1024,
};

// `size` more bytes of the archive; NULL drops them.
static bool archiveRead(z_stream* stream, void* to, s32 size)
{
    u8 dropped[4096];

    while(size > 0)
    {
        const s32 part = to ? size : MIN(size, (s32)sizeof dropped);

        stream->next_out = to ? to : dropped;
        stream->avail_out = (uInt)part;

        while(stream->avail_out > 0)
        {
            const int result = inflate(stream, Z_NO_FLUSH);

            if(result != Z_OK && !(result == Z_STREAM_END && stream->avail_out == 0))
                return false;
        }

        size -= part;
    }

    return true;
}

// What the checker needs of the package: the compiler, the types of the
// language, which are without the ones of a browser, and the license.
static const char* wantedName(const char* path)
{
    static const char Lib[] = "package/lib/";
    static const char Package[] = "package/";

    if(strcmp(path, "package/LICENSE.txt") == 0 || strcmp(path, "package/ThirdPartyNoticeText.txt") == 0)
        return path + STRLEN(Package);

    if(strncmp(path, Lib, STRLEN(Lib)) != 0)
        return NULL;

    const char* name = path + STRLEN(Lib);
    const size_t size = strlen(name);

    if(strcmp(name, "typescript.js") == 0)
        return name;

    if(strchr(name, '/') || strchr(name, '\\') || strncmp(name, "lib.", 4) != 0 || size < 5 || strcmp(name + size - 5, ".d.ts") != 0)
        return NULL;

    return strncmp(name, "lib.dom", 7) != 0 && strncmp(name, "lib.webworker", 13) != 0 ? name : NULL;
}

static bool writeFile(const char* folder, const char* name, const void* data, s32 size)
{
    char path[TYPECK_PATH];

    return snprintf(path, sizeof path, "%s%stypescript/%s", folder, slashAfter(folder), name) < (s32)sizeof path && fs_replace(path, data, size);
}

const char* typeck_unpack(const char* folder, const void* package, s32 size)
{
    static const char Broken[] = "the package is broken";
    static const char Unwritten[] = "its files could not be written";

    const char* problem = NULL;
    void* compiler = NULL;
    s32 compilerSize = 0;
    z_stream stream = {.next_in = (Bytef*)package, .avail_in = (uInt)size};

    // 16: it is a gzip
    if(size <= 0 || inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
        return Broken;

    char path[TYPECK_PATH];
    snprintf(path, sizeof path, "%s%stypescript", folder, slashAfter(folder));

    if(!fs_isdir(path) && !fs_mkdir(path))
        problem = Unwritten;

    while(!problem)
    {
        char head[TarBlock];

        if(!archiveRead(&stream, head, TarBlock))
        {
            problem = Broken;
            break;
        }

        // the end is a block of zeros
        if(!head[0])
            break;

        char name[TarName + 1] = {0};
        char digits[TarSizeDigits + 1] = {0};

        memcpy(name, head, TarName);
        memcpy(digits, head + TarSizeAt, TarSizeDigits);

        const long length = strtol(digits, NULL, 8);
        const bool plain = head[TarTypeAt] == '0' || head[TarTypeAt] == '\0';
        const char* wanted = plain ? wantedName(name) : NULL;

        if(length < 0 || length > FileMax)
        {
            problem = Broken;
            break;
        }

        const s32 padding = (TarBlock - (s32)(length % TarBlock)) % TarBlock;
        void* data = wanted ? malloc((size_t)length + 1) : NULL;

        if(wanted && !data)
            problem = "there is no memory for it";
        else if(!archiveRead(&stream, data, (s32)length) || !archiveRead(&stream, NULL, padding))
            problem = Broken;
        else if(wanted && !compiler && strcmp(wanted, "typescript.js") == 0)
        {
            compiler = data;
            compilerSize = (s32)length;
            data = NULL;
        }
        else if(wanted && !writeFile(folder, wanted, data, (s32)length))
            problem = Unwritten;

        free(data);
    }

    if(!problem && !compiler)
        problem = Broken;

    if(!problem && !writeFile(folder, "typescript.js", compiler, compilerSize))
        problem = Unwritten;

    free(compiler);
    inflateEnd(&stream);

    return problem;
}

const char* typeck_install(const char* folder, const void* package, s32 size)
{
    u8 digest[TYPECK_DIGEST];
    typeck_digest(package, (size_t)size, digest);

    if(memcmp(digest, PackageDigest, sizeof digest) != 0)
        return "what arrived is not TypeScript " TYPECK_VERSION;

    return typeck_unpack(folder, package, size);
}

#endif
