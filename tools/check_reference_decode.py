#!/usr/bin/env python3
"""
check_reference_decode.py - compare the reference project's own DXT decoder
against the PNG dumps, with the row stride handled correctly.

The reference's verify_pak.py compares the decoded image against the dump
as if the stride were the original width. For the textures whose aligned
width differs from the original that compares the wrong pixels, so this
script does the comparison properly.
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from check_textures import load_png_rgba  # noqa: E402

PAK = "/home/user/FNAF1-UEFI/fnaf1.pak"
DUMP = "/home/user/FNAF1-Recomp/ctfak-cppnew/ctfak-cpp/build/Dumps/Five Nights at Freddys/Images"


def be32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def reference_decode(data, offset, aw, ah, fmt):
    """The decoder of the reference's tools/verify_pak.py."""
    rgba = bytearray(aw * ah * 4)
    bs = 8 if fmt == 0 else 16
    for by in range(ah // 4):
        for bx in range(aw // 4):
            off = offset + (by * (aw // 4) + bx) * bs
            blk = data[off:off + bs]
            if fmt == 2:
                a0, a1 = blk[0], blk[1]
                ab = int.from_bytes(blk[2:8], "big")
                pal = [a0, a1]
                if a0 > a1:
                    for i in range(6):
                        pal.append(((6 - i) * a0 + (1 + i) * a1) // 7)
                else:
                    for i in range(4):
                        pal.append(((4 - i) * a0 + (1 + i) * a1) // 5)
                    pal += [0, 255]
                c0, c1 = struct.unpack_from(">HH", blk, 8)
                cb = int.from_bytes(blk[12:16], "big")
            else:
                c0, c1 = struct.unpack_from(">HH", blk, 0)
                cb = int.from_bytes(blk[4:8], "big")
                ab = None

            def exp565(v):
                r = ((v >> 11) & 31) << 3
                r |= r >> 5
                g = ((v >> 5) & 63) << 2
                g |= g >> 6
                b = (v & 31) << 3
                b |= b >> 5
                return r, g, b

            pr = [exp565(c0), exp565(c1)]
            if fmt != 2 and c0 <= c1:
                pr.append(tuple((x + y) // 2 for x, y in zip(pr[0], pr[1])))
                pr.append((0, 0, 0))
            else:
                pr.append(tuple((2 * x + y) // 3 for x, y in zip(pr[0], pr[1])))
                pr.append(tuple((x + 2 * y) // 3 for x, y in zip(pr[0], pr[1])))

            for i in range(16):
                x, y = bx * 4 + i % 4, by * 4 + i // 4
                cc = pr[(cb >> (2 * i)) & 3]
                a = 255
                if ab is not None:
                    a = pal[(ab >> (3 * i)) & 7]
                o = (y * aw + x) * 4
                rgba[o:o + 4] = bytes((cc[0], cc[1], cc[2], a))
    return bytes(rgba)


def main():
    data = open(PAK, "rb").read()

    magic = be32(data, 0)
    version = be32(data, 4)
    num_tex = be32(data, 8)
    assert magic == 0x464E4146

    offset = 32
    textures = []
    for _ in range(num_tex):
        name_off = be32(data, offset)
        data_off = be32(data, offset + 4)
        data_size = be32(data, offset + 8)
        fmt = be32(data, offset + 12)
        ow = be32(data, offset + 16)
        oh = be32(data, offset + 20)
        aw = be32(data, offset + 24)
        ah = be32(data, offset + 28)
        offset += 36
        end = data.index(b"\0", name_off)
        textures.append({
            "name": data[name_off:end].decode(),
            "off": data_off,
            "size": data_size,
            "fmt": fmt,
            "w": ow,
            "h": oh,
            "aw": aw,
            "ah": ah,
        })

    print("pak version %d, %d textures" % (version, len(textures)))

    worst = []
    checked = 0
    for texture in textures:
        if not texture["name"].startswith("img_"):
            continue
        path = os.path.join(DUMP, texture["name"][4:] + ".png")
        if not os.path.isfile(path):
            continue
        w, h, expected = load_png_rgba(path)
        if (w, h) != (texture["w"], texture["h"]):
            continue

        decoded = reference_decode(
            data, texture["off"], texture["aw"], texture["ah"], texture["fmt"]
        )

        total = 0
        count = 0
        for y in range(h):
            for x in range(w):
                o = (y * w + x) * 4
                d = (y * texture["aw"] + x) * 4
                for channel in range(3):
                    total += abs(expected[o + channel] - decoded[d + channel])
                    count += 1
        worst.append((total / count, texture["name"], w, h, texture["aw"]))
        checked += 1

    worst.sort(reverse=True)
    print("checked %d textures" % checked)
    for error, name, w, h, aw in worst[:8]:
        print("  worst %-10s %5dx%-5d aligned_w=%-5d error %.3f"
              % (name, w, h, aw, error))
    print("mean error %.4f" % (sum(e for e, *_ in worst) / len(worst)))
    print("textures with an error above 1: %d"
          % sum(1 for e, *_ in worst if e > 1.0))


if __name__ == "__main__":
    main()
