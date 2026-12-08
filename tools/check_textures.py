#!/usr/bin/env python3
"""
check_textures.py - compare the converter's DXT decoding against the
reference PNG dumps.

The dumps come from the ctfak build of the original game; they are the
ground truth for what the textures look like. The converter's decoder is
run over every texture of the pak and the result is compared against the
dump pixel by pixel.

Usage: python3 tools/check_textures.py <pak> <dump dir> [limit]
"""

import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import pak_format as pak_v3  # noqa: E402


def load_png_rgba(path):
    """Read a PNG into a plain RGBA buffer."""
    data = open(path, "rb").read()
    position = 8
    idat = b""
    width = height = 0
    color_type = 6

    while position < len(data):
        length = struct.unpack_from(">I", data, position)[0]
        tag = data[position + 4:position + 8]
        body = data[position + 8:position + 8 + length]
        if tag == b"IHDR":
            width, height = struct.unpack_from(">II", body, 0)
            color_type = body[9]
        elif tag == b"IDAT":
            idat += body
        position += 12 + length

    raw = zlib.decompress(idat)
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    stride = width * channels
    out = bytearray(width * height * 4)
    previous = bytearray(stride)
    position = 0

    for y in range(height):
        filter_type = raw[position]
        position += 1
        line = bytearray(raw[position:position + stride])
        position += stride

        if filter_type == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 255
        elif filter_type == 2:
            for i in range(stride):
                line[i] = (line[i] + previous[i]) & 255
        elif filter_type == 3:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + previous[i]) >> 1)) & 255
        elif filter_type == 4:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                up = previous[i]
                upper_left = previous[i - channels] if i >= channels else 0
                estimate = left + up - upper_left
                da = abs(estimate - left)
                db = abs(estimate - up)
                dc = abs(estimate - upper_left)
                if da <= db and da <= dc:
                    predictor = left
                elif db <= dc:
                    predictor = up
                else:
                    predictor = upper_left
                line[i] = (line[i] + predictor) & 255

        for x in range(width):
            source = x * channels
            target = (y * width + x) * 4
            if channels == 4:
                out[target:target + 4] = line[source:source + 4]
            elif channels == 3:
                out[target:target + 3] = line[source:source + 3]
                out[target + 3] = 255
            else:
                out[target] = line[source]
                out[target + 1] = line[source]
                out[target + 2] = line[source]
                out[target + 3] = 255

        previous = line

    return width, height, bytes(out)


def main():
    if len(sys.argv) < 3:
        print("usage: %s <pak> <dump dir> [limit]" % sys.argv[0])
        return 2

    pak_path = sys.argv[1]
    dump_dir = sys.argv[2]
    limit = int(sys.argv[3]) if len(sys.argv) > 3 else 0

    data = open(pak_path, "rb").read()
    _, textures, _, _, _ = pak_v3.read_pak(data)

    worst = []
    checked = 0
    skipped = 0

    for texture in textures:
        if not texture.name.startswith("img_"):
            continue
        if limit and checked >= limit:
            break

        dump_path = os.path.join(dump_dir, texture.name[4:] + ".png")
        if not os.path.isfile(dump_path):
            skipped += 1
            continue

        width, height, expected = load_png_rgba(dump_path)
        if (width, height) != (texture.width, texture.height):
            skipped += 1
            continue
        if texture.format not in (pak_v3.TEXFMT_DXT1, pak_v3.TEXFMT_DXT5):
            skipped += 1
            continue

        dxt5 = texture.format == pak_v3.TEXFMT_DXT5
        # The pak is read as it is: no conversion, no byte swapping.
        got = pak_v3.decode_dxt_image(
            texture.data,
            texture.width,
            texture.height,
            dxt5,
            texture.aligned_width,
        )

        # The decoder produces BGRA and the dumps are RGBA, so the red and
        # blue channels are exchanged before the comparison.
        total = 0
        count = 0
        for i in range(0, width * height * 4, 4):
            total += abs(expected[i + 0] - got[i + 2])
            total += abs(expected[i + 1] - got[i + 1])
            total += abs(expected[i + 2] - got[i + 0])
            count += 3
        worst.append((total / count, texture.name, width, height))
        checked += 1

    worst.sort(reverse=True)

    print("checked %d textures, skipped %d" % (checked, skipped))
    for error, name, width, height in worst[:8]:
        print("  worst %-10s %5dx%-5d average RGB error %.3f"
              % (name, width, height, error))
    for error, name, width, height in worst[-3:]:
        print("  best  %-10s %5dx%-5d average RGB error %.3f"
              % (name, width, height, error))

    mean = sum(entry[0] for entry in worst) / len(worst)
    bad = sum(1 for entry in worst if entry[0] > 1.0)
    print("mean average RGB error: %.4f" % mean)
    print("textures with an error above 1: %d" % bad)

    return 0 if bad == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
