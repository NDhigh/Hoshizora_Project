"""Meaningful format, corruption and tampering regression tests; no UI/hardware."""
import copy
import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from screenshot_evidence import EvidenceError, inspect_image, normalize_and_index, verify_index


class ScreenshotEvidenceTests(unittest.TestCase):
    def setUp(self):
        base = Path(__file__).resolve().parents[1] / '.generated'
        base.mkdir(exist_ok=True)
        self.temp = tempfile.TemporaryDirectory(prefix='evidence-tests-', dir=base)
        self.report = Path(self.temp.name)
        self.shots = self.report / 'screenshots'
        self.shots.mkdir()

    def tearDown(self):
        self.temp.cleanup()

    def capture(self, name, fmt='PNG', size=(137, 91)):
        path = self.shots / name
        image = Image.new('RGB', size, (19, 37, 101))
        for x in range(min(size[0], 80)):
            image.putpixel((x, x % size[1]), (x, 101, 243))
        image.save(path, format=fmt)
        return path

    def test_png_and_jpeg_decode_real_dimensions(self):
        for name, fmt, dimensions in [('a.png', 'PNG', (137, 91)), ('b.jpg', 'JPEG', (683, 517)), ('c.jpeg', 'JPEG', (81, 193))]:
            path = self.capture(name, fmt, dimensions)
            result = inspect_image(path)
            self.assertEqual(result['format'], fmt)
            self.assertEqual((result['width'], result['height']), dimensions)
            self.assertEqual(result['sha256'], hashlib.sha256(path.read_bytes()).hexdigest())

    def test_mislabeled_jpeg_rejected_until_byte_preserving_normalization(self):
        original = self.capture('service.png', 'JPEG', (693, 501))
        raw = original.read_bytes()
        with self.assertRaisesRegex(EvidenceError, 'Extension'):
            inspect_image(original)
        rows = normalize_and_index(self.report)
        self.assertFalse(original.exists())
        self.assertEqual((self.shots/'service.jpg').read_bytes(), raw)
        self.assertEqual(rows[0]['original_path'], str(original))
        self.assertEqual((rows[0]['width'], rows[0]['height']), (693, 501))
        self.assertEqual(rows[0]['mime_type'], 'image/jpeg')
        self.assertEqual(normalize_and_index(self.report), rows)

    def test_mislabeled_png_and_jpeg_extension_are_canonicalized(self):
        self.capture('a.jpg', 'PNG')
        self.capture('b.jpeg', 'JPEG')
        rows = normalize_and_index(self.report)
        self.assertEqual([r['file'] for r in rows], ['screenshots/a.png', 'screenshots/b.jpg'])

    def test_format_collision_fails_before_renaming(self):
        first = self.capture('same.png', 'JPEG')
        second = self.capture('same.jpg', 'JPEG')
        before = [p.read_bytes() for p in (first, second)]
        with self.assertRaisesRegex(EvidenceError, 'overwrite'):
            normalize_and_index(self.report)
        self.assertEqual([p.read_bytes() for p in (first, second)], before)

    def test_invalid_or_fake_header_rejected(self):
        for index, raw in enumerate([b'', b'not image', b'\x89PNG\r\n\x1a\n' + b'0'*100, b'\xff\xd8\xff' + b'0'*100 + b'\xff\xd9']):
            path = self.shots/f'invalid{index}.png'
            path.write_bytes(raw)
            with self.assertRaises(EvidenceError):
                inspect_image(path)

    def test_truncated_jpeg_rejected(self):
        path = self.capture('image.jpg', 'JPEG', (640, 480))
        raw = path.read_bytes()
        # Exercise real incomplete captures. A deliberately forged early EOI is
        # accepted by libjpeg; that is not proof that all original pixels exist.
        for broken in (raw[:-2], raw[:len(raw)//2]):
            path.write_bytes(broken)
            with self.assertRaises(EvidenceError):
                inspect_image(path)

    def test_png_crc_and_truncated_pixel_data_rejected(self):
        path = self.capture('image.png')
        raw = path.read_bytes()
        corrupt = bytearray(raw)
        corrupt[40] ^= 128
        for broken in (bytes(corrupt), raw[:len(raw)//2]):
            path.write_bytes(broken)
            with self.assertRaises(EvidenceError):
                inspect_image(path)

    def test_index_metadata_tampering_rejected(self):
        self.capture('image.png')
        rows = normalize_and_index(self.report)
        for key, invalid in [('width', 999999), ('height', 1), ('format', 'JPEG'), ('mime_type', 'image/jpeg'), ('bytes', 1), ('sha256', '0'*64), ('decoder_verified', False)]:
            with self.subTest(key=key):
                modified = copy.deepcopy(rows)
                modified[0][key] = invalid
                with self.assertRaisesRegex(EvidenceError, 'mismatch'):
                    verify_index(self.report, modified)

    def test_index_file_set_and_path_tampering_rejected(self):
        self.capture('image.png')
        rows = normalize_and_index(self.report)
        for modified in ([], rows+rows, [dict(rows[0], file='../outside.png')], [dict(rows[0], original_path='relative.png')]):
            with self.assertRaises(EvidenceError):
                verify_index(self.report, modified)
        self.capture('unindexed.png')
        with self.assertRaisesRegex(EvidenceError, 'file set'):
            verify_index(self.report, rows)

    def test_replaced_image_same_dimensions_rejected_by_hash(self):
        self.capture('image.png')
        rows = normalize_and_index(self.report)
        Image.new('RGB', (137, 91), (8, 7, 6)).save(self.shots/'image.png')
        with self.assertRaises(EvidenceError):
            verify_index(self.report, rows)

    def test_invalid_second_image_does_not_rename_first(self):
        first = self.capture('a.png', 'JPEG')
        (self.shots/'z.png').write_bytes(b'garbage')
        with self.assertRaises(EvidenceError):
            normalize_and_index(self.report)
        self.assertTrue(first.exists())
        self.assertFalse((self.shots/'a.jpg').exists())

    def test_index_roundtrip_decoder_verified(self):
        self.capture('a.png')
        self.capture('b.jpg', 'JPEG')
        normalize_and_index(self.report)
        verify_index(self.report)
        rows=json.loads((self.report/'SCREENSHOT_INDEX.json').read_text(encoding='utf-8'))
        self.assertEqual(len(rows), 2)
        self.assertTrue(all(row['decoder_verified'] for row in rows))


if __name__ == '__main__':
    unittest.main(verbosity=2)
