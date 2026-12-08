#!/usr/bin/env python3
"""
preview_ppm.py - show a PPM image as text.

The game has no viewer on the host, so this prints the picture as a grid of
characters, which is enough to tell whether the right thing was drawn.

Usage: python3 tools/preview_ppm.py <file.ppm> [rows] [columns]
"""

import sys


def load(path):
    data = open(path, "rb").read()
    position = 0
    fields = []

    while len(fields) < 4:
        while data[position:position + 1].isspace():
            position += 1
        if data[position:position + 1] == b"#":
            while data[position:position + 1] not in (b"\n", b""):
                position += 1
            continue
        start = position
        while not data[position:position + 1].isspace():
            position += 1
        fields.append(data[start:position])
    position += 1

    return int(fields[1]), int(fields[2]), data[position:]


def main():
    if len(sys.argv) < 2:
        print("usage: %s <file.ppm> [rows] [columns]" % sys.argv[0])
        return 2

    width, height, pixels = load(sys.argv[1])
    rows = int(sys.argv[2]) if len(sys.argv) > 2 else 30
    columns = int(sys.argv[3]) if len(sys.argv) > 3 else 120
    characters = " .:-=+*#%@"

    for y in range(0, height, max(1, height // rows)):
        line = ""
        for x in range(0, width, max(1, width // columns)):
            offset = (y * width + x) * 3
            luma = (pixels[offset] * 299 + pixels[offset + 1] * 587 +
                    pixels[offset + 2] * 114) // 1000
            line += characters[min(9, luma * 10 // 256)]
        print(line)

    return 0


if __name__ == "__main__":
    sys.exit(main())
