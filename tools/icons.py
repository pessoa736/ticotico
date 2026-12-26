#!/usr/bin/env python3
"""Draws every icon of the program from the pixels below, and writes them where
the builds take them from. Run it after changing the drawing, look at the result
and commit it: the files it writes are tracked. Needs Pillow.

The window's icon is not here: it is made as the program starts, from the first
tiles of config.js (setWindowIcon). This prints them, to paste there.

Usage: python3 tools/icons.py
"""

import io
import struct
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent

# The TICOTICO palette, as in config.js.
PALETTE = bytes.fromhex(
    "0b07095a0c1fd6141ff7961aefd48abcbd4e6f7d2e15323c"
    "8b32161f7480ff6f4e48b3c5fdf9efc9b8a38b7466362528"
)

SKY = 4  # the faded yellow
STRIPES = (2, 10, 3)
KEY = 14  # transparent in the tiles of config.js

# The bird of the splash (src/studio/screens/start.c), a colour to a letter.
BIRD = """
................
......00000.....
.....0dddd00....
....00000ddd0...
....0dddd000d0..
....0cccc0c0c033
....00000000d330
...0888dcccccd0.
..0888880cccc0..
.0f888f880cccd0.
0f8f8f8f80cccd0.
0ff8f8f8f0cccd0.
00fff8ff0ccdd0..
ff0ffff0ddd00...
0..00000000.....
......0..0......
""".split()

# Where the whole drawing is 24 pixels wide, and the bird stands on the stripes.
SCENE = 24
STRIPE = 2


def rgba(color):
    return (*PALETTE[color * 3 : color * 3 + 3], 255)


def bird(image, left, top):
    for y, row in enumerate(BIRD):
        for x, pixel in enumerate(row):
            if pixel != "." and 0 <= x + left < image.width and 0 <= y + top < image.height:
                image.putpixel((x + left, y + top), rgba(int(pixel, 16)))


def stripes(image, top, colors=STRIPES, height=STRIPE):
    """The last one goes on to the bottom."""
    for i, color in enumerate(colors):
        image.paste(rgba(color), (0, top + i * height, image.width, image.height))


def round_corners(image, cut):
    for y in range(image.height):
        for x in range(image.width):
            if min(x, image.width - 1 - x) + min(y, image.height - 1 - y) < cut:
                image.putpixel((x, y), (0, 0, 0, 0))


def enlarge(image, scale):
    return image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)


def scene(size, scale=None):
    """The whole bird on the stripes, over nothing: what the desktops show."""
    image = Image.new("RGBA", (SCENE, SCENE), rgba(SKY))
    top = SCENE - len(STRIPES) * STRIPE
    stripes(image, top)
    bird(image, (SCENE - 16) // 2, top - 16)
    round_corners(image, 2)

    image = enlarge(image, scale or size // SCENE)
    icon = Image.new("RGBA", (size, size))
    icon.paste(image, ((size - image.width) // 2, (size - image.height) // 2))
    return icon


def head(size):
    """The bird from up close, for the sizes the scene is too small in."""
    image = Image.new("RGBA", (16, 16), rgba(SKY))
    bird(image, -2, 1)
    stripes(image, 14, STRIPES[:2], 1)
    round_corners(image, 1)
    return enlarge(image, size // 16)


def cover(size, scale, layer=None):
    """The scene with the sky and the stripes up to the edges, for a system that
    cuts the icon to a shape of its own. Layer 0 is what is behind the bird, and
    layer 1 the bird."""
    image = Image.new("RGBA", (size, size), rgba(SKY) if layer != 1 else (0, 0, 0, 0))

    # The bird and what it stands on, in the middle.
    left = (size - 16 * scale) // 2
    top = (size - (16 + STRIPE) * scale) // 2

    if layer != 1:
        stripes(image, top + 16 * scale, height=STRIPE * scale)

    if layer != 0:
        small = Image.new("RGBA", (16, 16))
        bird(small, 0, 0)
        image.alpha_composite(enlarge(small, scale), (left, top))

    return image


def png(image):
    out = io.BytesIO()
    image.save(out, "PNG", optimize=True)
    return out.getvalue()


def bmp(image):
    """An image of an .ico as the older readers want it: no header of a file,
    twice the height, and a mask after the colours."""
    size = image.width
    flipped = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    alpha = flipped.getchannel("A").point(lambda a: 0 if a else 255).convert("1")
    row = (size + 31) // 32 * 4
    bits = alpha.tobytes()
    width = (size + 7) // 8
    mask = b"".join(bits[y * width : (y + 1) * width].ljust(row, b"\0") for y in range(size))
    return header + flipped.tobytes("raw", "BGRA") + mask


def ico(images):
    entries, data = b"", b""
    for image in images:
        size = image.width
        body = png(image) if size >= 256 else bmp(image)
        offset = 6 + 16 * len(images) + len(data)
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(body), offset)
        data += body
    return struct.pack("<HHH", 0, 1, len(images)) + entries + data


def icns(images):
    data = b"".join(kind + struct.pack(">I", len(body) + 8) + body for kind, body in ((k, png(i)) for k, i in images))
    return b"icns" + struct.pack(">I", len(data) + 8) + data


def tiles():
    """The first four tiles of config.js: 0, 1 and, under them, 16 and 17."""
    colors = {rgba(i): "%x" % i for i in range(16)} | {(0, 0, 0, 0): "%x" % KEY}
    image = head(16)
    for tile, x, y in (0, 0, 0), (1, 8, 0), (16, 0, 8), (17, 8, 8):
        cells = (image.getpixel((x + i % 8, y + i // 8)) for i in range(64))
        yield "// %03d:%s" % (tile, "".join(colors[c] for c in cells))


def write(path, data):
    path = ROOT / path
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def main():
    write("build/linux/ticotico.png", png(scene(256)))
    write("build/windows/icon.ico", ico([head(16), scene(24), head(32), scene(48), head(64), scene(256)]))

    # The kinds with a size in points: 16 and 32 in the screens of twice the
    # pixels, then 128, 256 and 512.
    write(
        "build/macosx/ticotico.icns",
        icns([(b"ic11", head(32)), (b"ic12", head(64)), (b"ic07", scene(128)), (b"ic08", scene(256, 9)), (b"ic09", scene(512, 18))]),
    )

    for size, scale in (180, 6), (192, 7), (512, 18):
        write(f"build/webapp/tic80-{size}.png", png(cover(size, scale)))

    # The launchers of Android 8 and newer cut the two layers themselves; the
    # older ones show the one image as it is.
    for density, size in ("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192):
        for res in "build/android/app/src/main/res", "build/android-sokol/res":
            write(f"{res}/mipmap-{density}/ic_launcher.png", png(scene(size)))
            write(f"{res}/mipmap-{density}/ic_launcher_background.png", png(cover(size * 9 // 4, size // 16, 0)))
            write(f"{res}/mipmap-{density}/ic_launcher_foreground.png", png(cover(size * 9 // 4, size // 16, 1)))

    write("fastlane/metadata/android/en-US/images/icon.png", png(cover(512, 20)))
    write("build/n3ds/icon.png", png(scene(48)))
    write("src/system/tanmatsu/appfs/icon32.png", png(head(32)))

    out = io.BytesIO()
    cover(256, 10).convert("RGB").save(out, "JPEG", quality=95, subsampling=0)
    write("build/nswitch/icon.jpg", out.getvalue())

    print("\n".join(tiles()))


if __name__ == "__main__":
    main()
