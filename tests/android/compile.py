#!/usr/bin/env python3
"""C and Rust compiled by the app itself, on an Android device or emulator.

    compile.py <ticotico.apk> <folder for the screenshots>

Installs the APK (which has to carry the compilers: apk.sh with COMPILERS),
puts in the app's folder a cart in each language that was never compiled, loads
and runs it from the console as a person would, and looks at the screen: each
cart fills it with a color of its own. Needs adb and Pillow; .github/workflows/
android-compilers.yml runs it on several versions of Android.
"""

import base64
import io
import os
import struct
import subprocess
import sys
import time

from PIL import Image

APP = "io.github.pessoa736.ticotico"
ACTIVITY = APP + "/com.nesbox.tic.TICActivity"
FOLDER = "/sdcard/Android/data/%s/files/Ticotico/" % APP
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

CARTS = [("cee", C, (18, 180, 86)), ("rust", RUST, (200, 40, 150))]


def adb(*args, **options):
    return subprocess.run(["adb", *args], check=True, stdout=subprocess.PIPE, **options).stdout


def shell(*args):
    return adb("shell", *args).decode(errors="replace")


def cart(code):
    data = code.encode()
    return struct.pack("<BHB", CHUNK_CODE, len(data), 0) + data


def screen(shots, name):
    """The machine's screen, as the GIF the app writes for F8.

    An emulator's OpenGL may not draw the app's window, and this does not
    depend on it."""
    shell("rm", "-f", FOLDER + "*.gif")
    shell("input", "keyevent", "KEYCODE_F8")
    time.sleep(2)
    found = shell("ls", FOLDER).split()
    gifs = [file for file in found if file.endswith(".gif")]

    if not gifs:
        return None

    path = os.path.join(shots, name + ".gif")
    adb("pull", FOLDER + gifs[0], path)
    return path


def share(path, color):
    """How much of the screen has the color, give or take the GIF's palette."""
    if not path:
        return 0

    image = Image.open(path).convert("RGB")
    dots = [image.getpixel((x, y)) for x in range(0, image.width, 8) for y in range(0, image.height, 8)]
    return sum(all(abs(a - b) <= 12 for a, b in zip(dot, color)) for dot in dots) / len(dots)


def show(name, path):
    """The screen in the log, in base64: what went wrong is written there."""
    if not path:
        print("screen of %s: none, F8 wrote no file" % name)
        return

    out = io.BytesIO()
    Image.open(path).convert("RGB").resize((256, 144), Image.NEAREST).save(out, "PNG")
    print("screen of %s: %s" % (name, base64.b64encode(out.getvalue()).decode()))


def explain(name, path):
    """Everything the log can tell of an app that did not do it."""
    show(name, path)
    pid = shell("pidof", APP).strip()
    print(shell("ps", "-A", "-o", "PID,PPID,NAME,ARGS"))

    for line in shell("logcat", "-d").splitlines():
        # the app's own, and what the system refused: SELinux, seccomp
        if (pid and " %s " % pid in line) or "libtico" in line or "SIGSYS" in line or "avc:  denied" in line and "app" in line:
            print(line[:300])

    try:
        # an emulator's image gives root: where each thread is
        adb("root")
        adb("wait-for-device")
        print(shell("debuggerd", "-b", pid))
        print(shell("ls", "-laR", "/data/data/%s/files/compilers" % APP)[:6000])
    except subprocess.CalledProcessError as error:
        print("no backtrace:", error)


def write(text):
    # one by one: the app reads one key a frame
    for letter in text:
        shell("input", "text", "%s" if letter == " " else letter)

    shell("input", "keyevent", "KEYCODE_ENTER")
    time.sleep(2)


def main():
    apk, shots = sys.argv[1:]
    os.makedirs(shots, exist_ok=True)

    adb("install", "-r", apk)
    failed = False

    for name, code, color in CARTS:
        # a new console each time, with no question about what was left open
        shell("pm", "clear", APP)
        shell("am", "start", "-W", "-n", ACTIVITY)
        time.sleep(15)

        path = os.path.join(shots, name + ".tic")
        with open(path, "wb") as file:
            file.write(cart(code))
        adb("push", path, FOLDER + name + ".tic")

        write("load " + name + ".tic")
        show("the console", screen(shots, name + "-console"))
        write("run")
        start = time.time()
        found = 0

        while time.time() - start < 120 and found < 0.5:
            shot = screen(shots, name)
            found = share(shot, color)

        ok = found >= 0.5
        failed |= not ok

        if not ok:
            explain(name, shot)

        print("%s: %s, %.0f%% of the screen, %.0f s" % (name, "ok" if ok else "FAILED", found * 100, time.time() - start))

    with open(os.path.join(shots, "log.txt"), "wb") as file:
        file.write(adb("logcat", "-d"))

    sys.exit(failed)


if __name__ == "__main__":
    main()
