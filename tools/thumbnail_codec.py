#!/usr/bin/env python3
"""Encode RGBA thumbnails into the live-proven single-mip BC7 swatchbin variant.

The native image loader maps a .png URI to .swatchbin. This module produces that
compiled texture; it does not write or register game assets. A caller supplies a
validated native header and chooses any output path explicitly.

Mode 6 is lossy. It preserves the dimensions and alpha channel, but small alpha
values and colors can change through endpoint quantization. The NumPy encoder
is intended for an offline/background worker, never a game UI callback.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct

import numpy as np

HEADER_BYTES = 0x8C
MAX_DIMENSION = 4096
MAX_PIXELS = 262_144
_WEIGHTS = np.array((0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64), dtype=np.int32)
_NATIVE_HEADER = bytes.fromhex(
    '62757247010100008c0000008cdb03000100000042435854000001002c000000'
    '8c00000000db030000db03004843585480050800380000005000000000000000'
    '0000000000000000000000019e02000078010000010000000100010600000000'
    '0000000000000000000000004000000044000000090000004c000000ffffffff'
    '00db030000000000ffffffff'
)
_VARIABLE_FIELDS = (0x0C, 0x24, 0x28, 0x4C, 0x50, 0x80)


class ThumbnailCodecError(ValueError):
    """Invalid dimensions, pixels, or an unsupported native texture header."""


def _dimensions(width: int, height: int) -> None:
    if (type(width) is not int or type(height) is not int or
            not 1 <= width <= MAX_DIMENSION or not 1 <= height <= MAX_DIMENSION or
            width * height > MAX_PIXELS):
        raise ThumbnailCodecError(f'dimensions must be positive, <= {MAX_DIMENSION}, and <= {MAX_PIXELS} pixels')


def payload_size(width: int, height: int) -> int:
    """BC7 stores one 16-byte block for every padded 4 by 4 pixel tile."""
    _dimensions(width, height)
    return ((width + 3) // 4) * ((height + 3) // 4) * 16


def validate_template_header(header: bytes) -> tuple[int, int]:
    """Accept only the proven burG/BCXT/HCXT, single-mip BC7 header layout.

    Dimensions and all three payload-size fields must agree. Unknown format,
    flags, offsets, versions, or extra header bytes are rejected.
    """
    if not isinstance(header, bytes) or len(header) != HEADER_BYTES:
        raise ThumbnailCodecError(f'template header must be exactly {HEADER_BYTES} bytes')
    fixed = bytearray(header)
    expected = bytearray(_NATIVE_HEADER)
    for offset in _VARIABLE_FIELDS:
        fixed[offset:offset + 4] = expected[offset:offset + 4] = b'\0' * 4
    if fixed != expected:
        raise ThumbnailCodecError('unsupported native texture header layout or BC7 format')
    width, height = struct.unpack_from('<II', header, 0x4C)
    size = payload_size(width, height)
    if (struct.unpack_from('<I', header, 0x0C)[0] != HEADER_BYTES + size or
            any(struct.unpack_from('<I', header, at)[0] != size for at in (0x24, 0x28, 0x80))):
        raise ThumbnailCodecError('native texture dimensions and payload sizes disagree')
    return width, height


def _quantize(endpoint: np.ndarray) -> tuple[np.ndarray, int, np.ndarray]:
    best = None
    for pbit in (0, 1):
        quantized = np.clip(np.rint((endpoint - pbit) / 2), 0, 127).astype(np.int32)
        reconstructed = quantized * 2 + pbit
        score = float(np.sum((endpoint - reconstructed) ** 2))
        if best is None or score < best[0]:
            best = score, quantized, pbit, reconstructed
    assert best is not None
    return best[1:]


def _encode_block(block: np.ndarray) -> bytes:
    pixels = block.reshape(16, 4).astype(np.float64)
    centered = pixels - pixels.mean(0)
    if np.max(np.abs(centered)) < 0.01:
        endpoints = np.stack((pixels[0], pixels[0]))
    else:
        _, vectors = np.linalg.eigh(centered.T @ centered)
        projected = centered @ vectors[:, -1]
        endpoints = np.stack((pixels[np.argmin(projected)], pixels[np.argmax(projected)]))
    importance = np.ones_like(pixels)
    importance[:, :3] = np.maximum(pixels[:, 3:4] / 255, 0.02)
    importance[:, 3] = 2
    for iteration in range(3):
        q0, p0, e0 = _quantize(endpoints[0])
        q1, p1, e1 = _quantize(endpoints[1])
        palette = ((64 - _WEIGHTS[:, None]) * e0 + _WEIGHTS[:, None] * e1 + 32) // 64
        errors = np.sum((pixels[:, None, :] - palette[None, :, :]) ** 2 * importance[:, None, :], axis=2)
        indices = np.argmin(errors, axis=1)
        if iteration < 2:
            fraction = _WEIGHTS[indices] / 64
            coefficients = np.stack((1 - fraction, fraction), axis=1)
            for channel in range(4):
                weighted = coefficients * np.sqrt(importance[:, channel:channel + 1])
                target = pixels[:, channel] * np.sqrt(importance[:, channel])
                endpoints[:, channel] = np.clip(np.linalg.lstsq(weighted, target, rcond=None)[0], 0, 255)
    # Mode 6's first texel has only three index bits. Reversing both endpoints
    # and every index preserves the interpolation and supplies that fixup bit.
    if indices[0] >= 8:
        q0, q1 = q1, q0
        p0, p1 = p1, p0
        indices = 15 - indices
    bits, offset = 1 << 6, 7
    for channel in range(4):
        for value in (q0[channel], q1[channel]):
            bits |= int(value) << offset
            offset += 7
    bits |= p0 << offset
    offset += 1
    bits |= p1 << offset
    offset += 1
    for index, value in enumerate(indices):
        bits |= int(value) << offset
        offset += 3 if index == 0 else 4
    assert offset == 128
    return bits.to_bytes(16, 'little')


def encode_swatchbin(rgba: bytes, width: int, height: int, template_header: bytes) -> bytes:
    """Return compiled BC7 bytes from tightly packed, straight-alpha RGBA8.

    Work is bounded to MAX_PIXELS. Non-multiple-of-four dimensions repeat the
    nearest edge pixel in the last block; the header retains the exact size.
    No files, game state, or native APIs are accessed.
    """
    _dimensions(width, height)
    validate_template_header(template_header)
    if not isinstance(rgba, bytes) or len(rgba) != width * height * 4:
        raise ThumbnailCodecError('RGBA input must be bytes with width * height * 4 length')
    pixels = np.frombuffer(rgba, dtype=np.uint8).reshape(height, width, 4)
    padded = np.pad(pixels, ((0, (-height) % 4), (0, (-width) % 4), (0, 0)), mode='edge')
    payload = b''.join(_encode_block(padded[y:y + 4, x:x + 4])
                       for y in range(0, padded.shape[0], 4)
                       for x in range(0, padded.shape[1], 4))
    assert len(payload) == payload_size(width, height)
    header = bytearray(template_header)
    struct.pack_into('<I', header, 0x0C, HEADER_BYTES + len(payload))
    for at in (0x24, 0x28, 0x80):
        struct.pack_into('<I', header, at, len(payload))
    struct.pack_into('<II', header, 0x4C, width, height)
    return bytes(header) + payload


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('image', type=Path, help='Single-frame PNG/WebP or other Pillow-supported image')
    parser.add_argument('--template', type=Path, required=True, help='Native header or complete supported swatchbin')
    parser.add_argument('--output', type=Path, required=True, help='Explicit destination .swatchbin path')
    parser.add_argument('--force', action='store_true', help='Replace the explicit output if it already exists')
    args = parser.parse_args(argv)
    try:
        template = args.template.read_bytes()
        header = template[:HEADER_BYTES]
        dimensions = validate_template_header(header)
        if len(template) not in (HEADER_BYTES, HEADER_BYTES + payload_size(*dimensions)):
            raise ThumbnailCodecError('template file has truncated or extra payload bytes')
        from PIL import Image
        with Image.open(args.image) as image:
            _dimensions(*image.size)
            if getattr(image, 'n_frames', 1) != 1:
                raise ThumbnailCodecError('animated images are unsupported')
            width, height = image.size
            output = encode_swatchbin(image.convert('RGBA').tobytes(), width, height, header)
        with args.output.open('wb' if args.force else 'xb') as stream:
            stream.write(output)
    except (OSError, ThumbnailCodecError) as error:
        parser.exit(2, f'{error}\n')
    print(f'{args.output}: {width}x{height}, {len(output)} bytes, BC7 mode 6')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
