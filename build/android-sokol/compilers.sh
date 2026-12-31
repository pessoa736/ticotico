#!/bin/bash
# The compilers that go inside the Android app, so a phone compiles the carts in
# C and Rust by itself: clang with wasm-ld, and rustc with the standard library
# for WASM. The result is a folder of files named lib*.so, the only name Android
# unpacks and lets an app run; apk.sh puts them in, and ccompile_bundle
# (src/studio/ccompile.c) finds them by these names.
#
#   libticollvm.so      clang and wasm-ld in one static program
#   libticomusl.so      musl, the C library of the rustc below, and its loader
#   libticorustc.so     rustc, and librustc_driver-*.so, which is all of it
#   libticogcc.so       libgcc_s.so.1 for rustc: LLVM's libunwind
#   libticostd_*.so     Rust's standard library for wasm32
#   libticoinc_*.so     clang's freestanding headers
#
# rustc is the official one for musl, as there is none for Android. clang is
# built here from LLVM's source for WASM alone, which takes about an hour, so
# CI keeps the result (.github/workflows/build.yml).

set -euo pipefail

usage() {
    echo "usage: $0 <aarch64|x86_64> <out folder>" >&2
    echo "  WORK=<folder> keeps what was downloaded and built, to go on from it" >&2
    echo "  needs: clang, lld, llvm, cmake, ninja, make, python3, curl, xz" >&2
    exit 2
}

[ $# -eq 2 ] || usage
ARCH=$1
case "$ARCH" in aarch64 | x86_64) ;; *) usage ;; esac
mkdir -p "$2"
OUT=$(cd "$2" && pwd)
WORK=${WORK:-$(mktemp -d "${TMPDIR:-/tmp}/ticotico-compilers.XXXXXX")}
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)

RUST=1.100.1
LLVM=22.1.8
MUSL=1.2.6
ZIG=0.17.1

RUST_URL=https://static.rust-lang.org/dist
declare -A SHA=(
    [rustc-aarch64]=eeda24a5c2077d3e9377ee223ac93810d1fe27e5b8e6b6e3475a4158dfa709d4
    [rustc-x86_64]=9fd334daa13e6c7a12ca0dd7ebeb5a10a4001c0969ce82be01cbc46de8d834f1
    [std-aarch64]=af15016b12ee0e63c54c6142c4dd141a6cdbd98cba2ccecbc1e1ab22eadc7353
    [std-x86_64]=077a34ee391534782ff4b33e7d47f9517f694b92ae7c60e2a8526cce043da8ad
    [std-wasm]=8021de8ffd8f11cd1f745fc9ea3cb3f48f6f4de453684aea7fd6e6d75c37a1f1
    [llvm]=922f1817a0df7b1489272d18134ee0087a8b068828f87ac63b9861b1a9965888
    [musl]=d585fd3b613c66151fc3249e8ed44f77020cb5e6c1e635a616d3f9f82460512a
    [zig]=ea6cc5d87b033cf0aedfbc8f9549a908cae6c50ac31f1698188fa48a74524b54
)

# fetch <name in SHA> <file> <url>...: the file, checked, from the first that has it
fetch() {
    local sum=${SHA[$1]} file=$WORK/dl/$2
    shift 2
    mkdir -p "$WORK/dl"

    for url in "$@"; do
        if [ -f "$file" ] && echo "$sum  $file" | sha256sum -c --status; then
            return
        fi
        curl -fsSL --retry 5 --retry-all-errors -o "$file" "$url" || rm -f "$file"
    done

    echo "$sum  $file" | sha256sum -c --quiet || {
        echo "compilers.sh: $file is missing or not the one expected" >&2
        exit 1
    }
}

# unpack <file> <folder> [tar options]: into a folder of its own, once
unpack() {
    local file=$WORK/dl/$1 folder=$WORK/$2
    shift 2
    if [ -f "$folder/.done" ]; then return; fi
    rm -rf "$folder"
    mkdir -p "$folder"
    tar xf "$file" -C "$folder" --strip-components 1 "$@"
    touch "$folder/.done"
}

MUSL_HOST=$ARCH-unknown-linux-musl
fetch "rustc-$ARCH" "rustc-$ARCH.tar.xz" "$RUST_URL/rustc-$RUST-$MUSL_HOST.tar.xz"
fetch "std-$ARCH" "std-$ARCH.tar.xz" "$RUST_URL/rust-std-$RUST-$MUSL_HOST.tar.xz"
fetch std-wasm std-wasm.tar.xz "$RUST_URL/rust-std-$RUST-wasm32-unknown-unknown.tar.xz"
fetch musl musl.tar.gz "https://musl.libc.org/releases/musl-$MUSL.tar.gz" \
    "http://archive.ubuntu.com/ubuntu/pool/universe/m/musl/musl_$MUSL.orig.tar.gz"
fetch llvm llvm.tar.xz "https://github.com/llvm/llvm-project/releases/download/llvmorg-$LLVM/llvm-project-$LLVM.src.tar.xz"

unpack "rustc-$ARCH.tar.xz" "rustc-$ARCH"
unpack "std-$ARCH.tar.xz" "std-$ARCH"
unpack std-wasm.tar.xz std-wasm
unpack musl.tar.gz musl
unpack llvm.tar.xz llvm --exclude='*/test/*' --exclude='*/unittests/*' --wildcards \
    '*/llvm/*' '*/clang/*' '*/lld/*' '*/cmake/*' '*/third-party/*' '*/libunwind/*'

# --- What Android lets an app ask the system -------------------------------------

# Android ends an app's program at a system call it doesn't expect, and Android's
# own C library uses none of the old ones, such as open and fork, which only
# x86_64 has: musl does what they do with the new ones where they don't exist, as
# on ARM. So they are taken out of the lists that musl and zig are built from.
calls() { grep -oE '__NR_[a-z0-9_]+' "$WORK/musl/arch/$1/bits/syscall.h.in" | sed 's/__NR_//' | sort -u; }
[ -f "$WORK/old-calls" ] || comm -23 <(calls x86_64) <(calls aarch64) | grep -vx arch_prctl > "$WORK/old-calls"
OLD=$(paste -sd '|' "$WORK/old-calls")

sed -i -E "/__NR_($OLD)[[:space:]]/d" "$WORK/musl/arch/x86_64/bits/syscall.h.in"

# Android 8 and 9 don't expect these two either, on any phone. musl has another
# way to do the first, and the system's random numbers are also in a file.
sed -i -E 's/^(\tint r = )__syscall\(SYS_membarrier, .*/\1-ENOSYS;/
    /^\t__syscall\(SYS_membarrier, /d
    s/^#include "syscall.h"/#include <errno.h>\n&/' "$WORK/musl/src/linux/membarrier.c"
cat > "$WORK/musl/src/linux/getrandom.c" <<'C'
#include <sys/random.h>
#include <fcntl.h>
#include <unistd.h>

ssize_t getrandom(void *buf, size_t buflen, unsigned flags)
{
	int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
	if (fd < 0) return -1;
	ssize_t size = read(fd, buf, buflen);
	close(fd);
	return size;
}
C

# --- What rustc stands on --------------------------------------------------------

TARGET=$ARCH-linux-musl
CC="clang --target=$TARGET -fuse-ld=lld"
PAGES=-Wl,-z,max-page-size=65536 # phones have pages of 4 KB or 16 KB
RUST_LIB=$WORK/std-$ARCH/rust-std-$MUSL_HOST/lib/rustlib/$MUSL_HOST/lib

M=$WORK/musl-$ARCH

if [ ! -f "$M/lib/libc.so" ]; then
    rm -rf "$M"
    mkdir -p "$M"

    # The product of two complex long doubles, which musl's libm asks the
    # compiler for and Rust's builtins don't have. Nothing here calls it.
    cat > "$M/multc3.c" <<'C'
#if defined(__x86_64__)
#define NAME __mulxc3
#else
#define NAME __multc3
#endif
_Complex long double NAME(long double a, long double b, long double c, long double d)
{
    union { _Complex long double z; long double part[2]; } r;
    r.part[0] = a * c - b * d;
    r.part[1] = a * d + b * c;
    return r.z;
}
C
    $CC -O2 -fPIC -ffreestanding -c "$M/multc3.c" -o "$M/multc3.o"
    (
        cd "$M"
        CC=$CC AR=llvm-ar RANLIB=llvm-ranlib LDFLAGS=$PAGES \
            LIBCC="$M/multc3.o $(ls "$RUST_LIB"/libcompiler_builtins-*.rlib)" \
            "$WORK/musl/configure" --target="$TARGET" --disable-static
        make -j"$(nproc)" lib/libc.so
    ) > "$WORK/musl-$ARCH.log" 2>&1 || { tail -n 20 "$WORK/musl-$ARCH.log" >&2; exit 1; }
fi

$CC -shared -nostdlib $PAGES -Wl,-soname,libgcc_s.so.1 \
    -Wl,--whole-archive "$RUST_LIB/self-contained/libunwind.a" -Wl,--no-whole-archive \
    -o "$WORK/libgcc-$ARCH.so"

# --- clang and wasm-ld -------------------------------------------------------------

S=$WORK/llvm
HOST=$WORK/llvm-host
B=$WORK/llvm-$ARCH

if [ ! -f "$B/bin/llvm" ]; then
    # zig is the C++ compiler and library that make a static program for musl
    fetch zig "ziglang-$ZIG.whl" "$(python3 -I - "$ZIG" <<'P'
import json, sys, urllib.request
data = json.load(urllib.request.urlopen("https://pypi.org/pypi/ziglang/%s/json" % sys.argv[1]))
print(next(f["url"] for f in data["urls"] if "manylinux" in f["filename"] and "x86_64" in f["filename"]))
P
)"
    [ -d "$WORK/zig" ] || python3 -I -m zipfile -e "$WORK/dl/ziglang-$ZIG.whl" "$WORK/zig"
    chmod +x "$WORK/zig/ziglang/zig"

    Z=$WORK/zig/ziglang/lib
    sed -i -E "/^#define (__NR|SYS)_($OLD)[[:space:]]/d" "$Z/libc/include/x86_64-linux-musl/bits/syscall.h"
    sed -i -E "/^pub const X64 = /,/^};/{/^    ($OLD) = /d}" "$Z/std/os/linux/syscalls.zig"

    T=$WORK/tools-$ARCH
    mkdir -p "$T"
    for tool in cc c++; do
        printf '#!/bin/sh\nexec "%s" %s -target %s "$@"\n' "$WORK/zig/ziglang/zig" "$tool" "$TARGET" > "$T/$tool"
    done
    for tool in ar ranlib; do
        printf '#!/bin/sh\nexec "%s" %s "$@"\n' "$WORK/zig/ziglang/zig" "$tool" > "$T/$tool"
    done
    chmod +x "$T"/*

    # of lld, only the linker for WASM
    sed -i -E '/^ *lld(COFF|ELF|MachO|MinGW)$/d' "$S/lld/tools/lld/CMakeLists.txt"
    sed -i -E '/^LLD_HAS_DRIVER\((coff|elf|mingw|macho)\)$/d
        s/LLD_ALL_DRIVERS/{{lld::Wasm, \&lld::wasm::link}}/' "$S/lld/tools/lld/lld.cpp"
    sed -i -E '/^add_subdirectory\((COFF|ELF|MachO|MinGW)\)$/d' "$S/lld/CMakeLists.txt"

    common=(-G Ninja "-DLLVM_ENABLE_PROJECTS=clang;lld" -DLLVM_TARGETS_TO_BUILD=WebAssembly
        -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF -DLLVM_INCLUDE_DOCS=OFF
        -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF
        -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF -DLLVM_ENABLE_LIBEDIT=OFF
        -DLLVM_ENABLE_BINDINGS=OFF -DCLANG_ENABLE_STATIC_ANALYZER=OFF -DCLANG_PLUGIN_SUPPORT=OFF -DLLVM_ENABLE_PLUGINS=OFF)

    # the programs that write source, for this machine
    cmake -S "$S/llvm" -B "$HOST" "${common[@]}" -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > "$WORK/llvm-host.log"
    ninja -C "$HOST" llvm-min-tblgen llvm-tblgen clang-tblgen >> "$WORK/llvm-host.log"

    # one program with the two tools in it: none of LLVM's others
    others=()
    for list in $(grep -rl GENERATE_DRIVER --include=CMakeLists.txt "$S/llvm/tools"); do
        others+=("-DLLVM_TOOL_$(basename "$(dirname "$list")" | tr 'a-z-' 'A-Z_')_BUILD=OFF")
    done

    cmake -S "$S/llvm" -B "$B" "${common[@]}" "${others[@]}" -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR="$ARCH" \
        -DCMAKE_C_COMPILER="$T/cc" -DCMAKE_CXX_COMPILER="$T/c++" -DCMAKE_AR="$T/ar" -DCMAKE_RANLIB="$T/ranlib" \
        -DLLVM_NATIVE_TOOL_DIR="$HOST/bin" -DLLVM_HOST_TRIPLE="$MUSL_HOST" \
        -DLLVM_DEFAULT_TARGET_TRIPLE=wasm32-unknown-unknown \
        -DLLVM_TOOL_LLVM_DRIVER_BUILD=ON -DCLANG_TOOL_CLANG_SCAN_DEPS_BUILD=OFF -DCLANG_TOOL_CLANG_INSTALLAPI_BUILD=OFF \
        -DLLVM_BUILD_STATIC=ON -DLLVM_ENABLE_PIC=OFF > "$WORK/llvm-$ARCH.log"
    ninja -C "$B" llvm-driver >> "$WORK/llvm-$ARCH.log" || { grep -A 20 FAILED "$WORK/llvm-$ARCH.log" | head -n 60 >&2; exit 1; }
fi

# --- The folder --------------------------------------------------------------------

rm -f "$OUT"/lib*.so
put() { llvm-strip --strip-unneeded -o "$OUT/$2" "$1"; chmod 755 "$OUT/$2"; }

put "$B/bin/llvm" libticollvm.so
put "$M/lib/libc.so" libticomusl.so
put "$WORK/libgcc-$ARCH.so" libticogcc.so
put "$WORK/rustc-$ARCH/rustc/bin/rustc" libticorustc.so
for driver in "$WORK/rustc-$ARCH"/rustc/lib/librustc_driver-*.so; do
    put "$driver" "$(basename "$driver")"
done

# not what only tests and procedural macros use
for file in "$WORK"/std-wasm/rust-std-*/lib/rustlib/wasm32-unknown-unknown/lib/*.r*; do
    case "$(basename "$file")" in
        libtest-* | libproc_macro-* | libgetopts-*) ;;
        *) cp "$file" "$OUT/libticostd_$(basename "$file").so" ;;
    esac
done

for header in stdint stdbool stddef stdarg limits float stdalign stdnoreturn iso646; do
    cp "$S/clang/lib/Headers/$header.h" "$OUT/libticoinc_$header.h.so"
done
for header in "$S"/clang/lib/Headers/__std{def,arg}_*.h; do
    cp "$header" "$OUT/libticoinc_$(basename "$header").so"
done

du -sh "$OUT"
