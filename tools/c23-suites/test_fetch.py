"""Test the C corpus cache boundary with synthetic archives."""

import hashlib
import io
import json
import os
from pathlib import Path
import runpy
import tarfile
import tempfile
import unittest
from unittest import mock


FETCH = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'fetch-c23-suites'))


def archive(entries):
    result = io.BytesIO()
    with tarfile.open(fileobj=result, mode='w:gz') as tar:
        for name, contents in entries:
            member = tarfile.TarInfo(name)
            if isinstance(contents, tuple):
                member.type, member.linkname = contents
                tar.addfile(member)
            else:
                member.size = len(contents)
                tar.addfile(member, io.BytesIO(contents))
    return result.getvalue()


def pin(data, files):
    return {
        'revision': 'test-revision',
        'sha256': hashlib.sha256(data).hexdigest(),
        'size': len(data),
        'inventory_sha256': FETCH['inventory_digest'](files),
        'root': 'release',
        'files': ['tests/*'],
    }


class FetchSuites(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.cache = Path(temporary.name)
        self.contents = b'unchanged test bytes\n'
        self.files = {'tests/case.c': hashlib.sha256(self.contents).hexdigest()}
        self.data = archive([('release/tests/case.c', self.contents),
                             ('release/implementation/source.c', b'excluded')])
        self.pin = pin(self.data, self.files)

    def write_archive(self, data):
        source = self.cache / 'input.tar.gz'
        source.write_bytes(data)
        return source

    def test_cache_contains_only_unchanged_allowed_files(self):
        source = self.write_archive(self.data)
        destination, files = FETCH['fetch']('suite', self.pin, self.cache, source)
        self.assertEqual(files, self.files)
        self.assertEqual((destination / 'tests/case.c').read_bytes(), self.contents)
        self.assertFalse((destination / 'implementation').exists())
        self.assertEqual(FETCH['fetch']('suite', self.pin, self.cache, None), (destination, files))

    def test_new_allowlist_keeps_existing_inventory_for_the_same_release(self):
        input_path = self.write_archive(archive([('release/tests/case.c', self.contents),
                                                ('release/tests/extra.c', self.contents)]))
        data = input_path.read_bytes()
        first = pin(data, self.files)
        first['files'] = ['tests/case.c']
        extended_files = {**self.files, 'tests/extra.c': self.files['tests/case.c']}
        extended = pin(data, extended_files)
        old_cache, _ = FETCH['fetch']('suite', first, self.cache, input_path)
        new_cache, _ = FETCH['fetch']('suite', extended, self.cache, input_path)
        self.assertNotEqual(old_cache, new_cache)
        self.assertEqual(FETCH['read_cache'](old_cache, first), self.files)
        self.assertEqual(FETCH['read_cache'](new_cache, extended), extended_files)

    def test_corrupt_or_truncated_archives_never_publish(self):
        for data in (self.data + b'trailing bytes', self.data[:len(self.data) // 2]):
            with self.subTest(length=len(data)):
                source = self.write_archive(data)
                with self.assertRaises((ValueError, EOFError, tarfile.TarError)):
                    FETCH['fetch']('suite', self.pin, self.cache, source)
                self.assertEqual(list(self.cache.iterdir()), [source])

    def test_unverified_archives_do_not_reach_tar(self):
        changed_byte = self.data[:-1] + bytes([self.data[-1] ^ 1])
        for data, reason in [(changed_byte, 'SHA-256'), (self.data + b'extra', 'size'),
                             (self.data[:-1], 'size')]:
            with self.subTest(reason=reason):
                source = self.write_archive(data)
                with mock.patch('tarfile.open', side_effect=AssertionError('unverified tar access')):
                    with self.assertRaisesRegex(ValueError, reason):
                        FETCH['fetch']('suite', self.pin, self.cache, source)
                self.assertEqual(list(self.cache.iterdir()), [source])

    def test_archive_cannot_follow_links_or_escape_staging(self):
        cases = [
            ('release/tests/../../outside', b'escape'),
            ('/release/tests/absolute', b'escape'),
            ('other/tests/wrong-root', b'escape'),
            ('release/tests/link', (tarfile.SYMTYPE, '../outside')),
            ('release/tests/link', (tarfile.LNKTYPE, 'release/implementation/source.c')),
        ]
        for entry in cases:
            with self.subTest(entry=entry[0]):
                data = archive([('release/tests/case.c', self.contents), entry])
                source = self.write_archive(data)
                with self.assertRaisesRegex(ValueError, 'archive path|archive root|test member'):
                    FETCH['fetch']('suite', pin(data, self.files), self.cache, source)
                self.assertEqual(list(self.cache.iterdir()), [source])

    def test_coordinated_cache_edits_disagree_with_the_pin(self):
        destination, _ = FETCH['fetch']('suite', self.pin, self.cache, self.write_archive(self.data))
        path = destination / 'tests/case.c'
        path.write_bytes(b'changed test bytes\n')
        manifest = destination / 'inventory.json'
        altered = json.loads(manifest.read_text())
        altered['files']['tests/case.c'] = hashlib.sha256(path.read_bytes()).hexdigest()
        manifest.write_text(json.dumps(altered))
        with self.assertRaisesRegex(ValueError, 'cache inventory SHA-256 differs'):
            FETCH['fetch']('suite', self.pin, self.cache, None)

    def test_unexpected_empty_directory_is_rejected(self):
        destination, _ = FETCH['fetch']('suite', self.pin, self.cache, self.write_archive(self.data))
        (destination / 'tests/extra').mkdir()
        with self.assertRaisesRegex(ValueError, 'unexpected directory'):
            FETCH['read_cache'](destination, self.pin)

    def test_cache_scan_error_is_not_silently_skipped(self):
        destination, _ = FETCH['fetch']('suite', self.pin, self.cache, self.write_archive(self.data))
        scan = os.scandir

        def interrupted(path):
            if Path(path) == destination / 'tests':
                raise OSError('synthetic scan failure')
            return scan(path)

        with mock.patch('os.scandir', interrupted):
            with self.assertRaisesRegex(OSError, 'synthetic scan failure'):
                FETCH['read_cache'](destination, self.pin)

    def test_oversized_cache_inventory_is_rejected_before_decoding(self):
        destination, _ = FETCH['fetch']('suite', self.pin, self.cache, self.write_archive(self.data))
        with (destination / 'inventory.json').open('r+b') as manifest:
            manifest.truncate(16 * 1024 * 1024 + 1)
        with mock.patch('json.loads', side_effect=AssertionError('oversized inventory reached JSON decoder')):
            with self.assertRaisesRegex(ValueError, 'cache inventory too large'):
                FETCH['read_cache'](destination, self.pin)

    def test_unexpected_cached_file_is_rejected_before_open(self):
        destination, _ = FETCH['fetch']('suite', self.pin, self.cache, self.write_archive(self.data))
        unexpected = destination / 'tests/extra.c'
        unexpected.write_bytes(b'unexpected case')
        open_file = Path.open

        def guarded_open(path, *args, **kwargs):
            if path == unexpected:
                raise AssertionError('unexpected cached file was opened')
            return open_file(path, *args, **kwargs)

        with mock.patch.object(Path, 'open', guarded_open):
            with self.assertRaisesRegex(ValueError, 'unexpected file'):
                FETCH['fetch']('suite', self.pin, self.cache, None)


if __name__ == '__main__':
    unittest.main()
