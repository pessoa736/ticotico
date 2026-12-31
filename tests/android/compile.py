#!/usr/bin/env python3
"""C and Rust compiled by the app itself, on an Android device or emulator.

    compile.py <ticotico.apk> <folder for the screenshots>

Installs the APK (which has to carry the compilers: apk.sh with COMPILERS),
puts in the app's folder a cart in each language that was never compiled, loads
and runs it from the console as a person would, and looks at the screen: each
cart fills it with a color of its own. Needs adb; .github/workflows/
android-compilers.yml runs it on several versions of Android.
"""

import base64
import os
import struct
import subprocess
import sys
import time
import zlib

APP = "io.github.pessoa736.ticotico"
ACTIVITY = APP + "/com.nesbox.tic.TICActivity"
CHUNK_CODE = 5

C = """// script: c
#include "tic80.h"
WASM_EXPORT("TIC") void TIC(void)
{
    poke(0x3FC0, 18, 8);
    poke(0x3FC1, (int8_t)180, 8);
    poke(0x3FC2, 86, 8);
    cls(0);
}
"""

RUST = """// script: rust
mod tic80;
use tic80::*;

#[unsafe(export_name = "TIC")]
pub fn tic() {
    unsafe {
        poke(0x3FC0, 200);
        poke(0x3FC1, 40);
        poke(0x3FC2, 150);
    }
    cls(0);
}
"""

CARTS = [("cart_c", C, (18, 180, 86)), ("cart_rust", RUST, (200, 40, 150))]


def adb(*args, **options):
    return subprocess.run(["adb", *args], check=True, stdout=subprocess.PIPE, **options).stdout


def shell(*args):
    return adb("shell", *args).decode(errors="replace")


def cart(code):
    data = code.encode()
    return struct.pack("<BHB", CHUNK_CODE, len(data), 0) + data


def pixels(png):
    """The PNG's width, height, bytes per pixel and rows, with no library."""
    assert png[:8] == b"\x89PNG\r\n\x1a\n", "no screenshot"
    at, data, head = 8, b"", None

    while at < len(png):
        size, kind = struct.unpack(">I4s", png[at:at + 8])
        body = png[at + 8:at + 8 + size]
        if kind == b"IHDR":
            head = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            data += body
        at += size + 12

    width, height, depth, color = head[:4]
    assert depth == 8 and color in (2, 6), "a kind of PNG this does not read"
    step = 3 if color == 2 else 4
    data, stride = zlib.decompress(data), width * step
    before, rows = bytearray(stride), []

    for y in range(height):
        kind = data[y * (stride + 1)]
        row = bytearray(data[y * (stride + 1) + 1:(y + 1) * (stride + 1)])

        for i in range(stride):
            left = row[i - step] if i >= step else 0
            up, corner = before[i], before[i - step] if i >= step else 0

            if kind == 1:
                row[i] = (row[i] + left) & 255
            elif kind == 2:
                row[i] = (row[i] + up) & 255
            elif kind == 3:
                row[i] = (row[i] + (left + up) // 2) & 255
            elif kind == 4:
                guess = left + up - corner
                a, b, c = abs(guess - left), abs(guess - up), abs(guess - corner)
                row[i] = (row[i] + (left if a <= b and a <= c else up if b <= c else corner)) & 255

        rows.append(row)
        before = row

    return width, height, step, rows


def share(png, color):
    """How much of the screen has the color, give or take the scaling."""
    width, height, step, rows = pixels(png)
    seen = found = 0

    for row in rows[::8]:
        for x in range(0, width, 8):
            seen += 1
            found += all(abs(row[x * step + i] - color[i]) <= 6 for i in range(3))

    return found / seen


def show(name, png):
    """The screen in the log, small and in base64: what went wrong is there."""
    width, height, step, rows = pixels(png)
    by = max(1, max(width, height) // 480)
    small = b"".join(b"\0" + b"".join(bytes(row[x * step:x * step + 3]) for x in range(0, width - by + 1, by))
                     for row in rows[:height - by + 1:by])
    size = struct.pack(">IIBBBBB", len(range(0, width - by + 1, by)), len(range(0, height - by + 1, by)), 8, 2, 0, 0, 0)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", size) + chunk(b"IDAT", zlib.compress(small, 9)) + chunk(b"IEND", b"")
    print("screen of %s: %s" % (name, base64.b64encode(out).decode()))


def write(text):
    shell("input", "text", text.replace(" ", "%s"))
    time.sleep(1)
    shell("input", "keyevent", "66")
    time.sleep(2)


def show(name, png):
    """The screen in the log, small and in base64: what went wrong is there."""
    width, height, step, rows = pixels(png)
    by = max(1, max(width, height) // 480)
    small = b"".join(b"\0" + b"".join(bytes(row[x * step:x * step + 3]) for x in range(0, width - by + 1, by))
                     for row in rows[:height - by + 1:by])
    size = struct.pack(">IIBBBBB", len(range(0, width - by + 1, by)), len(range(0, height - by + 1, by)), 8, 2, 0, 0, 0)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", size) + chunk(b"IDAT", zlib.compress(small, 9)) + chunk(b"IEND", b"")
    print("screen of %s: %s" % (name, base64.b64encode(out).decode()))


def write(text):
    shell("input", "text", text.replace(" ", "%s"))
    time.sleep(1)
    shell("input", "keyevent", "66")
    time.sleep(2)


def app_folder(folder):
    """The folder of the carts, which the app makes inside its own."""
    found = shell("find", folder, "-maxdepth", "1", "-type", "d").split()
    print("folders:", found)
    return folder + "/TIC-80"


def main():
    apk, shots = sys.argv[1:]
    os.makedirs(shots, exist_ok=True)

    adb("install", "-r", apk)

    folder = "/sdcard/Android/data/%s/files/Ticotico/" % APP
    failed = False

    for name, code, color in CARTS:
        # a new console each time, with no question about what was left open
        shell("pm", "clear", APP)
        shell("am", "start", "-W", "-n", ACTIVITY)
        time.sleep(15)

        path = os.path.join(shots, name + ".tic")
        with open(path, "wb") as file:
            file.write(cart(code))
        adb("push", path, folder + name + ".tic")

        write("load " + name + ".tic")
        write("run")
        start = time.time()
        found = 0

        while time.time() - start < 180 and found < 0.2:
            png = adb("exec-out", "screencap", "-p")
            found = share(png, color)

        with open(os.path.join(shots, name + ".png"), "wb") as file:
            file.write(png)

        ok = found >= 0.2
        failed |= not ok
        if not ok:
            show(name, png)
            print(shell("ps", "-A", "-o", "PID,PPID,NAME,ARGS"))

        print("%s: %s, %.0f%% of the screen, %.0f s" % (name, "ok" if ok else "FAILED", found * 100, time.time() - start))

    log = adb("logcat", "-d")

    with open(os.path.join(shots, "log.txt"), "wb") as file:
        file.write(log)

    # what the system refused: SELinux, seccomp, the linker
    for line in log.decode(errors="replace").splitlines():
        if failed and any(word in line for word in ("ticotico", "tic80", "libtico", "avc:", "SIGSYS", "DEBUG   :")):
            print(line[:300])

    sys.exit(failed)


if __name__ == "__main__":
    main()
