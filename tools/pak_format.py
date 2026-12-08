#!/usr/bin/env python3
"""
pak_format.py - the reader for the original pak container.

The container is big-endian by convention: the header fields are BE32 and
the DXT blocks are stored in the pak's own word order. This module is the
reference for the format; the C loader in src/core/fnaf_pak.c follows it
exactly, and the check tools use it to verify the C decoder against the
reference PNG dumps.

Usage:
    python3 tools/pak_format.py <input.pak>
"""

import argparse
import os
import struct
import sys
import zlib

# --------------------------------------------------------------------
# The original container
# --------------------------------------------------------------------

PAK_MAGIC = 0x464E4146  # 'FNAF'

# The texture format codes of the original container.
TEXFMT_DXT1 = 0
TEXFMT_A8R8G8B8 = 1
TEXFMT_DXT5 = 2

# The sound format codes of the original container.
SNDFMT_PCM = 0

class PakError(Exception):
    """Something is wrong with the input file."""


# --------------------------------------------------------------------
# Reading the original container
# --------------------------------------------------------------------

def be32(data, offset):
    return struct.unpack_from(">I", data, offset)[0]


def be16(data, offset):
    return struct.unpack_from(">H", data, offset)[0]


def le16(data, offset):
    return struct.unpack_from("<H", data, offset)[0]


def le32(data, offset):
    return struct.unpack_from("<I", data, offset)[0]


class Texture:
    def __init__(self, name, fmt, width, height, aligned_width, aligned_height, data):
        self.name = name
        self.format = fmt
        self.width = width
        self.height = height
        self.aligned_width = aligned_width
        self.aligned_height = aligned_height
        self.data = data


class Sound:
    def __init__(self, name, fmt, sample_rate, channels, bits, data):
        self.name = name
        self.format = fmt
        self.sample_rate = sample_rate
        self.channels = channels
        self.bits = bits
        self.data = data


def read_pak(data):
    """Parse the original big-endian container."""
    if len(data) < 32:
        raise PakError("the file is too short to hold a header")

    magic = be32(data, 0)
    if magic != PAK_MAGIC:
        raise PakError("bad magic 0x%08x, expected 0x%08x" % (magic, PAK_MAGIC))

    version = be32(data, 4)
    num_tex = be32(data, 8)
    num_snd = be32(data, 12)
    strings_offset = be32(data, 20)
    data_offset = be32(data, 24)

    if version not in (1, 2):
        raise PakError("unsupported pak version %d" % version)

    offset = 32
    textures = []
    for _ in range(num_tex):
        if offset + 36 > len(data):
            raise PakError("the texture table runs past the end of the file")
        name_off = be32(data, offset)
        data_off = be32(data, offset + 4)
        data_size = be32(data, offset + 8)
        fmt = be32(data, offset + 12)
        orig_w = be32(data, offset + 16)
        orig_h = be32(data, offset + 20)
        align_w = be32(data, offset + 24)
        align_h = be32(data, offset + 28)
        offset += 36

        name = read_cstring(data, name_off)
        blob = data[data_off:data_off + data_size]
        if len(blob) != data_size:
            raise PakError("the texture %r runs past the end of the file" % name)

        textures.append(
            Texture(name, fmt, orig_w, orig_h, align_w, align_h, blob)
        )

    sounds = []
    for _ in range(num_snd):
        # The sound entry is eight words in v1 and nine in v2: the bit depth
        # was added in v2.
        entry_size = 32 if version == 1 else 36
        if offset + entry_size > len(data):
            raise PakError("the sound table runs past the end of the file")
        name_off = be32(data, offset)
        data_off = be32(data, offset + 4)
        data_size = be32(data, offset + 8)
        fmt = be32(data, offset + 12)
        rate = be32(data, offset + 16)
        channels = be32(data, offset + 20)
        if version >= 2:
            bits = be32(data, offset + 24)
        else:
            bits = 16
        offset += entry_size

        name = read_cstring(data, name_off)
        blob = data[data_off:data_off + data_size]
        if len(blob) != data_size:
            raise PakError("the sound %r runs past the end of the file" % name)

        sounds.append(Sound(name, fmt, rate, channels, bits, blob))

    return version, textures, sounds, strings_offset, data_offset


def read_cstring(data, offset):
    end = data.find(b"\0", offset)
    if end < 0:
        raise PakError("a name at 0x%x has no terminator" % offset)
    return data[offset:end].decode("ascii", "replace")


# --------------------------------------------------------------------
# The DXT conversion
#
# The original container stores the DXT blocks with byte-swapped words,
# which is a different permutation from the 8-in-16 layout the Xbox 360
# GPU expects. The reference's ConvertDxt1Block and ConvertDxt5Block do the
# conversion; they are reproduced here exactly.
#
#                      PC/LE bytes       pak (BE words)    GPU (8-in-16)
#    DXT5 anchors      a0 a1             a0 a1             a1 a0
#    DXT5 alpha idx    i0..i5            i5..i0 (reverse)  i1 i0 i3 i2 i5 i4
#    DXT* color u16s   lo hi             hi lo             hi lo        (same)
#    DXT* color idx    i0 i1 i2 i3       i3 i2 i1 i0       i1 i0 i3 i2
# --------------------------------------------------------------------

def convert_dxt1_block(block):
    block[4], block[6] = block[6], block[4]
    block[5], block[7] = block[7], block[5]


def convert_dxt5_block(block):
    block[0], block[1] = block[1], block[0]

    tmp = block[2:8]
    block[2] = tmp[4]
    block[3] = tmp[5]
    block[4] = tmp[2]
    block[5] = tmp[3]
    block[6] = tmp[0]
    block[7] = tmp[1]

    block[12], block[14] = block[14], block[12]
    block[13], block[15] = block[15], block[13]


def convert_dxt(data, dxt5):
    """Convert a whole DXT image in place."""
    block_size = 16 if dxt5 else 8
    out = bytearray(data)
    for offset in range(0, len(out) - block_size + 1, block_size):
        block = out[offset:offset + block_size]
        if dxt5:
            convert_dxt5_block(block)
        else:
            convert_dxt1_block(block)
        out[offset:offset + block_size] = block
    return bytes(out)


# --------------------------------------------------------------------
# The DXT decompression, so that pak v3 can hold linear BGRA8
# --------------------------------------------------------------------

def expand_565(value):
    """Expand a 5/6/5 colour the way the GPU does, with bit replication."""
    r = ((value >> 11) & 31) << 3
    r |= r >> 5
    g = ((value >> 5) & 63) << 2
    g |= g >> 6
    b = (value & 31) << 3
    b |= b >> 5
    return r, g, b


def dxt1_palette(block, offset=0, always_interpolate=False):
    """
    The four colours of a DXT1 block, in the pak's own layout.

    A DXT1 block whose first colour is not larger than the second is in
    the one-colour mode, where the third colour is transparent black. A
    DXT5 block always uses the two-colour interpolation.
    """
    # The colour endpoints are stored as two 16-bit values in big-endian
    # order: the pak is big-endian by convention.
    c0 = struct.unpack_from(">H", block, offset)[0]
    c1 = struct.unpack_from(">H", block, offset + 2)[0]

    r0, g0, b0 = expand_565(c0)
    r1, g1, b1 = expand_565(c1)

    palette = [(r0, g0, b0), (r1, g1, b1)]
    if (c0 <= c1) and not always_interpolate:
        # The one-colour mode: the third colour is transparent black.
        palette.append(((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2))
        palette.append((0, 0, 0))
    else:
        palette.append(((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3))
        palette.append(((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3))
    return palette


def dxt5_alpha_palette(block):
    """The eight alpha values of a DXT5 block, in the pak's own layout."""
    a0 = block[0]
    a1 = block[1]

    palette = [a0, a1]
    if a0 > a1:
        for i in range(6):
            palette.append(((6 - i) * a0 + (1 + i) * a1) // 7)
    else:
        for i in range(4):
            palette.append(((4 - i) * a0 + (1 + i) * a1) // 5)
        palette += [0, 255]
    return palette


def decode_dxt1_block(block, out, out_stride):
    """Decode one DXT1 block of the pak into BGRA."""
    palette = dxt1_palette(block)
    indices = int.from_bytes(block[4:8], "big")

    for row in range(4):
        for column in range(4):
            index = (indices >> (2 * (4 * row + column))) & 0x3
            r, g, b = palette[index]
            offset = (row * out_stride + column) * 4
            out[offset + 0] = b
            out[offset + 1] = g
            out[offset + 2] = r
            out[offset + 3] = 255


def decode_dxt5_block(block, out, out_stride):
    """Decode one DXT5 block of the pak into BGRA."""
    palette = dxt5_alpha_palette(block)
    colors = dxt1_palette(block, 8, always_interpolate=True)

    alpha_indices = int.from_bytes(block[2:8], "big")
    color_indices = int.from_bytes(block[12:16], "big")

    for row in range(4):
        for column in range(4):
            pixel = 4 * row + column
            r, g, b = colors[(color_indices >> (2 * pixel)) & 0x3]
            a = palette[(alpha_indices >> (3 * pixel)) & 0x7]

            offset = (row * out_stride + column) * 4
            out[offset + 0] = b
            out[offset + 1] = g
            out[offset + 2] = r
            out[offset + 3] = a


def decode_dxt_image(data, width, height, dxt5, aligned_width=None):
    """
    Decode a DXT image into linear BGRA8, one block at a time.

    The blocks are laid out with the ALIGNED width, so the decode uses it
    and crops the result down to the original size.
    """
    if aligned_width is None:
        aligned_width = width
    out = bytearray(aligned_width * height * 4)
    block_size = 16 if dxt5 else 8
    blocks_wide = (aligned_width + 3) // 4
    blocks_high = (height + 3) // 4

    for block_y in range(blocks_high):
        for block_x in range(blocks_wide):
            offset = (block_y * blocks_wide + block_x) * block_size
            if offset + block_size > len(data):
                break
            block = data[offset:offset + block_size]

            # Decode the block into a small 4x4 tile and copy the part that
            # falls inside the image.
            tile = bytearray(4 * 4 * 4)
            if dxt5:
                decode_dxt5_block(block, tile, 4)
            else:
                decode_dxt1_block(block, tile, 4)

            for row in range(4):
                y = block_y * 4 + row
                if y >= height:
                    break
                for column in range(4):
                    x = block_x * 4 + column
                    if x >= width:
                        break
                    source = (row * 4 + column) * 4
                    target = (y * aligned_width + x) * 4
                    out[target:target + 4] = tile[source:source + 4]

    # Crop the aligned rows down to the original width.
    if aligned_width == width:
        return bytes(out)
    cropped = bytearray(width * height * 4)
    for y in range(height):
        cropped[y * width * 4:(y + 1) * width * 4] = \
            out[y * aligned_width * 4:y * aligned_width * 4 + width * 4]
    return bytes(cropped)


# --------------------------------------------------------------------
# The sound normalisation
#
# The reference's NormalizeSounds turns every sound into plain little-endian
# PCM16: it peels the RIFF headers, decides the byte order by comparing the
# mean amplitude read both ways, and expands 8-bit samples to 16-bit.
# --------------------------------------------------------------------

def riff_parse(blob):
    """Find the payload of a RIFF/WAVE blob, or None."""
    if len(blob) < 12 or blob[0:4] != b"RIFF" or blob[8:12] != b"WAVE":
        return None

    offset = 12
    while offset + 8 <= len(blob):
        tag = blob[offset:offset + 4]
        size_le = le32(blob, offset + 4)
        size_be = be32(blob, offset + 4)

        # The first size that fits inside the blob wins; the sizes may be
        # byte-swapped.
        if size_le <= len(blob) - offset - 8:
            size = size_le
        elif size_be <= len(blob) - offset - 8:
            size = size_be
        else:
            return None

        body = offset + 8
        if tag == b"fmt ":
            channels = le16(blob, body + 2)
            rate = le32(blob, body + 4)
            bits = le16(blob, body + 14)
            fmt = None
        elif tag == b"data":
            return {
                "offset": body,
                "size": size,
                "channels": channels,
                "rate": rate,
                "bits": bits,
                "format": fmt,
            }
        offset = body + size + (size & 1)

    return None


def mean_amplitude(samples):
    if not samples:
        return 0.0
    total = 0
    for value in samples:
        total += value if value >= 0 else -value
    return total / len(samples)


def decide_byte_order(samples):
    """Return True when the payload is big-endian."""
    if len(samples) < 2:
        return False

    little = [
        struct.unpack_from("<h", samples, i * 2)[0]
        for i in range(len(samples) // 2)
    ]
    big = [
        struct.unpack_from(">h", samples, i * 2)[0]
        for i in range(len(samples) // 2)
    ]

    little_mean = mean_amplitude(little)
    big_mean = mean_amplitude(big)

    # The wrong order moves the near-uniform low bytes into the high
    # position and inflates the amplitude several times over.
    if little_mean <= 0.0:
        return False
    return big_mean > little_mean * 1.5


def normalize_sound(sound, swap_all=False):
    """Turn a sound into plain little-endian PCM16."""
    blob = sound.data
    rate = sound.sample_rate
    channels = sound.channels
    bits = sound.bits

    info = riff_parse(blob)
    if info is not None:
        blob = blob[info["offset"]:info["offset"] + info["size"]]
        if info["rate"]:
            rate = info["rate"]
        if info["channels"]:
            channels = info["channels"]
        if info["bits"]:
            bits = info["bits"]

    if bits == 8:
        # Expand 8-bit samples to 16-bit.
        samples = []
        for value in blob:
            samples.append((value - 128) << 8)
        payload = struct.pack("<%dh" % len(samples), *samples)
        return payload, rate, channels

    if bits != 16:
        raise PakError(
            "the sound %r has %d bits, only 8 and 16 are supported"
            % (sound.name, bits)
        )

    if len(blob) % 2:
        blob = blob[:-1]

    if swap_all or decide_byte_order(blob):
        count = len(blob) // 2
        samples = [
            struct.unpack_from(">h", blob, i * 2)[0] for i in range(count)
        ]
        payload = struct.pack("<%dh" % count, *samples)
    else:
        payload = blob

    return payload, rate, channels


# --------------------------------------------------------------------
# Writing pak v3
# --------------------------------------------------------------------

# --------------------------------------------------------------------
# The PNG export, so that the textures can be checked by eye
# --------------------------------------------------------------------

def write_png(path, width, height, bgra):
    """Write a BGRA8 buffer as a PNG."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # the filter type: none
        row = bgra[y * width * 4:(y + 1) * width * 4]
        for x in range(width):
            b = row[x * 4 + 0]
            g = row[x * 4 + 1]
            r = row[x * 4 + 2]
            a = row[x * 4 + 3]
            raw.extend((r, g, b, a))

    def chunk(tag, payload):
        return (
            struct.pack(">I", len(payload))
            + tag
            + payload
            + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
        )

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")

    with open(path, "wb") as out:
        out.write(png)


# --------------------------------------------------------------------

