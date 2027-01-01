"""Post-proof checks for the native-loaded BC7 thumbnail artifact format."""
import contextlib
import io
from pathlib import Path
import struct
import tempfile
import unittest

import numpy as np
from PIL import Image

from tools import thumbnail_codec as codec


class ThumbnailCodecTests(unittest.TestCase):
    # Captured native header only; the expensive 670x376 image is never encoded
    # in these checks. Its BC7 artifact already loaded in the actual game.
    header = bytes.fromhex(
        '62757247010100008c0000008cdb03000100000042435854000001002c000000'
        '8c00000000db030000db03004843585480050800380000005000000000000000'
        '0000000000000000000000019e02000078010000010000000100010600000000'
        '0000000000000000000000004000000044000000090000004c000000ffffffff'
        '00db030000000000ffffffff'
    )

    def roundtrip(self, pixels):
        height, width, channels = pixels.shape
        self.assertEqual(channels, 4)
        compiled = codec.encode_swatchbin(pixels.tobytes(), width, height, self.header)
        self.assertEqual(len(compiled), codec.HEADER_BYTES + codec.payload_size(width, height))
        self.assertEqual(codec.validate_template_header(compiled[:codec.HEADER_BYTES]), (width, height))
        decoded = Image.frombytes('RGBA', (width, height), compiled[codec.HEADER_BYTES:], 'bcn', (7, 'BC7'))
        return np.array(decoded), compiled

    def test_opaque_yellow_and_transparent_blocks(self):
        for color in ((250, 210, 35, 255), (0, 0, 0, 0)):
            pixels = np.full((4, 4, 4), color, dtype=np.uint8)
            decoded, _ = self.roundtrip(pixels)
            self.assertLessEqual(np.max(np.abs(decoded.astype(int) - pixels.astype(int))), 1)
            self.assertTrue(np.all(decoded[:, :, 3] == color[3]))

    def test_endpoint_anchor_and_alpha_gradient(self):
        for levels in ((255, 170, 85, 0), (0, 85, 170, 255)):
            pixels = np.zeros((4, 4, 4), dtype=np.uint8)
            pixels[:, :, :3] = np.array(levels)[None, :, None]
            pixels[:, :, 3] = 255
            decoded, _ = self.roundtrip(pixels)
            self.assertLessEqual(np.max(np.abs(decoded.astype(int) - pixels.astype(int))), 4)
        pixels[:, :, :3] = (250, 210, 35)
        pixels[:, :, 3] = (0, 85, 170, 255)
        decoded, _ = self.roundtrip(pixels)
        self.assertLessEqual(np.max(np.abs(decoded.astype(int) - pixels.astype(int))), 4)

    def test_odd_dimensions_pad_both_edges_and_keep_header_dimensions(self):
        pixels = np.zeros((3, 5, 4), dtype=np.uint8)
        pixels[:, :, :3] = np.array((0, 64, 128, 192, 255))[None, :, None]
        pixels[:, :, 3] = 255
        decoded, compiled = self.roundtrip(pixels)
        self.assertEqual(len(compiled) - codec.HEADER_BYTES, 32)
        self.assertLessEqual(np.max(np.abs(decoded.astype(int) - pixels.astype(int))), 5)
        self.assertTrue(np.all(decoded[:, -1, :3] >= 254))
        variable = set()
        for offset in (0x0C, 0x24, 0x28, 0x4C, 0x50, 0x80):
            variable.update(range(offset, offset + 4))
        for offset in range(codec.HEADER_BYTES):
            if offset not in variable:
                self.assertEqual(compiled[offset], self.header[offset])

    def test_rejects_unsupported_or_inconsistent_native_headers(self):
        self.assertEqual(codec.validate_template_header(self.header), (670, 376))
        for offset in (0, 4, 8, 0x14, 0x2C, 0x58, 0x0C, 0x24, 0x28, 0x80):
            malformed = bytearray(self.header)
            malformed[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaises(codec.ThumbnailCodecError):
                codec.validate_template_header(bytes(malformed))
        for malformed in (self.header[:-1], self.header + b'\0'):
            with self.assertRaises(codec.ThumbnailCodecError):
                codec.validate_template_header(malformed)

    def test_rejects_invalid_sizes_before_encoding(self):
        for width, height in ((0, 4), (4, -1), (True, 4), (4097, 1), (513, 512)):
            with self.subTest(dimensions=(width, height)), self.assertRaises(codec.ThumbnailCodecError):
                codec.encode_swatchbin(b'', width, height, self.header)
        with self.assertRaises(codec.ThumbnailCodecError):
            codec.encode_swatchbin(b'\0' * 63, 4, 4, self.header)

    def test_cli_requires_explicit_destination_and_does_not_replace_by_default(self):
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            image, template, output = (directory / name for name in ('input.png', 'header.bin', 'result.swatchbin'))
            Image.new('RGBA', (4, 4), (250, 210, 35, 255)).save(image)
            template.write_bytes(self.header)
            arguments = [str(image), '--template', str(template), '--output', str(output)]
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(codec.main(arguments), 0)
            original = output.read_bytes()
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as raised:
                codec.main(arguments)
            self.assertEqual(raised.exception.code, 2)
            self.assertEqual(output.read_bytes(), original)
            template.write_bytes(self.header + b'truncated')
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                codec.main(arguments + ['--force'])
            self.assertEqual(output.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
