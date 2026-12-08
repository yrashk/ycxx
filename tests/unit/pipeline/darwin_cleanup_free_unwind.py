"""Check arm64 DWARF rows, native link preservation, and hosted exception propagation."""

import os
from pathlib import Path
import resource
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple

from scalar_aggregate_unwind import check_scalar_aggregate_unwind, fixtures as scalar_aggregate_fixtures


class Section(NamedTuple):
    index: int
    address: int
    size: int
    offset: int
    alignment: int
    reloc_offset: int
    reloc_count: int
    flags: int


class Image:
    def __init__(self, path, kind):
        self.data = path.read_bytes()
        magic, cpu, _, file_kind, commands = struct.unpack_from('<5I', self.data)
        assert (magic, cpu, file_kind) == (0xfeedfacf, 0x0100000c, kind)
        self.sections = {}
        self.symbols = []
        cursor = 32
        for _ in range(commands):
            command, length = struct.unpack_from('<II', self.data, cursor)
            if command == 0x19:  # LC_SEGMENT_64
                count, = struct.unpack_from('<I', self.data, cursor + 64)
                for i in range(count):
                    values = struct.unpack_from('<16s16sQQIIIII', self.data, cursor + 72 + 80 * i)
                    name, segment, *fields = values
                    key = (segment.rstrip(b'\0'), name.rstrip(b'\0'))
                    self.sections[key] = Section(len(self.sections) + 1, *fields)
            elif command == 0x2:  # LC_SYMTAB
                table, count, strings, _ = struct.unpack_from('<4I', self.data, cursor + 8)
                for i in range(count):
                    name, type_, section, _, address = struct.unpack_from('<IBBHQ', self.data, table + 16 * i)
                    start = strings + name
                    spelling = self.data[start:self.data.index(0, start)].decode()
                    self.symbols.append((spelling, type_, section, address))
            cursor += length

    def contents(self, section):
        return self.data[section.offset:section.offset + section.size]

    def frames(self):
        return self.sections.get((b'__TEXT', b'__eh_frame'))

    def text(self):
        return self.sections[b'__TEXT', b'__text']


ORDINARY_CIE = b'\x01zR\x00\x01\x78\x1e\x01\x10\x0c\x1f\x00\x08\x1d\x08\x1e'
# A frame with landing pads (#1930): the personality through a GOT cell, then 8-byte LSDA pointers.
PERSONALITY_CIE = b'\x01zPLR\x00\x01\x78\x1e\x07\x9b'


def records(data, terminator, lsdas=None):
    """The FDEs: (pc field, displacement, extent, CFI). `lsdas`, if given, collects the LSDA
    pointer fields of the frames with landing pads."""
    cursor = 0
    cies = {}
    fdes = []
    while cursor < len(data):
        length, = struct.unpack_from('<I', data, cursor)
        if length == 0:
            assert terminator and cursor + 4 == len(data)
            return fdes
        cie, = struct.unpack_from('<I', data, cursor + 4)
        end = cursor + 4 + length
        assert cursor + 8 <= end <= len(data) and end % 8 == 0
        if cie == 0:
            if data[cursor + 8:end] == ORDINARY_CIE:
                cies[cursor] = 0
            else:
                assert data[cursor + 8:cursor + 8 + len(PERSONALITY_CIE)] == PERSONALITY_CIE, data[cursor:end]
                assert data[cursor + 23:cursor + 25] == b'\x10\x10'
                assert data[cursor + 25:end].rstrip(b'\0') == ORDINARY_CIE[-7:]
                cies[cursor] = 8
        else:
            augmentation_size = cies[cursor + 4 - cie]
            displacement, extent, augmentation = struct.unpack_from('<qQB', data, cursor + 8)
            assert extent > 0 and augmentation == augmentation_size
            if augmentation and lsdas is not None:
                lsdas.append(cursor + 25)
            fdes.append((cursor + 8, displacement, extent, data[cursor + 25 + augmentation:end]))
        cursor = end
    assert not terminator and 0 in cies
    return fdes


def check_rows(cfi, code):
    # Exact Arm instructions from the ycxx-produced image. Each row takes effect after its
    # stack/frame change, including the first instruction of a later block after a return.
    words = [word for word, in struct.iter_unpack('<I', code)]
    assert words[:2] == [0xa9bf7bfd, 0x910003fd]  # stp x29, x30, [sp, #-16]!; add x29, sp, #0
    saved = bytes((0x0c, 31, 16, 0x9d, 2, 0x9e, 1))
    body = bytes((0x0c, 29, 16, 0x9d, 2, 0x9e, 1))
    entry = bytes((0x0c, 31, 0, 0xdd, 0xde))
    expected = [(4, saved), (8, body)]
    returns = 0
    for i, word in enumerate(words):
        if word == 0xd65f03c0:  # ret
            returns += 1
            assert words[i - 2:i] == [0x910003bf, 0xa8c17bfd]  # add sp, x29, #0; ldp x29, x30, [sp], #16
            expected.append((i * 4, entry))
            if i + 1 < len(words):
                expected.append(((i + 1) * 4, body))
    pc = 0
    cursor = 0
    for next_pc, operations in expected:
        advance = cfi[cursor]
        cursor += 1
        if advance in (2, 3, 4):
            size = 1 << (advance - 2)
            delta = int.from_bytes(cfi[cursor:cursor + size], 'little')
            cursor += size
        else:
            assert advance >> 6 == 1
            delta = advance & 0x3f
        pc += delta
        assert pc == next_pc and cfi[cursor:cursor + len(operations)] == operations
        cursor += len(operations)
    assert not any(cfi[cursor:])
    return returns


def object_frames(image, expected):
    text = image.text()
    bytes_ = image.contents(text)
    frame = image.frames()
    functions = {address: name for name, _, section, address in image.symbols
                 if section == text.index and not name.startswith('ltmp')}
    assert expected <= set(functions.values()), (expected, functions)
    if not expected:
        assert frame is None
        return {}
    assert frame is not None and frame.alignment == 3 and frame.flags & 0xff == 0x0b
    lsdas = []
    fdes = records(image.contents(frame), terminator=False, lsdas=lsdas)
    entries = [struct.unpack_from('<II', image.data, frame.reloc_offset + 8 * i) for i in range(frame.reloc_count)]
    # A personality CIE's GOT cell (#1930) is one PC-relative relocation; every pointer field of
    # an FDE is a SUBTRACTOR and UNSIGNED pair.
    personalities = [address for address, word in entries if word >> 24 == 0x7d]
    assert len(entries) == len(personalities) + 2 * (len(fdes) + len(lsdas))
    pairs = {}
    i = 0
    while i < len(entries):
        if entries[i][1] >> 24 == 0x7d:
            i += 1
            continue
        (r1, minus), (r2, plus) = entries[i:i + 2]
        # Both relocations address the same eight-byte field and use symbol-table indices.
        assert r1 == r2 and minus >> 24 == 0x1e and plus >> 24 == 0x0e and r1 not in pairs
        _, type_, section, address = image.symbols[minus & 0xffffff]
        assert type_ & 1 == 0 and section == frame.index and address == frame.address
        pairs[r1] = image.symbols[plus & 0xffffff]
        i += 2
    tables = image.sections.get((b'__TEXT', b'__gcc_except_tab'))
    for field in lsdas:
        assert tables is not None and pairs.pop(field)[2] == tables.index
    relocations = {}
    for field, (name, _, section, address) in pairs.items():
        # A weak definition's FDE names its bytes with a local label (`ltmp_code_`).
        assert section == text.index and (name == functions[address] or name.startswith('ltmp_code_'))
        relocations[field] = address
    covered = {}
    boundaries = sorted([*functions, text.address + text.size])
    for field, displacement, extent, cfi in fdes:
        start = relocations.pop(field)
        assert displacement == -field and start + extent == boundaries[boundaries.index(start) + 1]
        offset = start - text.address
        name = functions[start]
        assert name not in covered
        covered[name] = extent
        returns = check_rows(cfi, bytes_[offset:offset + extent])
        if name == '_bridge':
            assert returns == 2
    assert not relocations and covered.keys() == expected, (covered, expected)
    return covered


def check_native(path, covered):
    image = Image(path, kind=2)
    frame = image.frames()
    assert frame is not None and frame.reloc_count == 0
    actual = sorted((frame.address + field + displacement, extent)
                    for field, displacement, extent, _ in records(image.contents(frame), terminator=True))
    expected = sorted((address, covered[name]) for name, _, section, address in image.symbols
                      if section == image.text().index and name in covered)
    assert len(expected) == len(covered) and actual == expected, (actual, expected)


def main():
    ycxx, *host = sys.argv[1:]
    fixtures = Path(__file__).with_suffix('').resolve()
    env = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    with tempfile.TemporaryDirectory(prefix='ycxx-darwin-unwind-', dir='.') as temporary:
        scope = Path(temporary).resolve()
        (scope / '.ycxx').touch()

        def run(*args, status=0, error=''):
            result = subprocess.run(args, cwd=scope, env=env, capture_output=True, text=True, timeout=60)
            assert result.returncode == status and error in result.stderr, (args, result)

        def compile(*args, **options):
            run(ycxx, 'cxx', '--target=arm64-apple-darwin', '-std=c++26', *args, **options)

        compile('-c', fixtures / 'bridge.cpp', '-o', 'bridge.o')
        frames = object_frames(Image(scope / 'bridge.o', kind=1), {'_bridge', '_scalar_helper', '_callback_helper'})
        indirect = fixtures.with_name('scalar_indirect_unwind')
        compile('-c', indirect / 'frames.cpp', '-o', 'indirect.o')
        indirect_object = Image(scope / 'indirect.o', kind=1)
        indirect_names = {name for name, _, section, _ in indirect_object.symbols
                          if section == indirect_object.text().index}
        assert {'_reference_callback', '_variadic_callback', '_guarded_callback'} <= indirect_names
        # Frames irgen gave landing pads for every pending object let an exception through as the
        # certified ones do (#1930); so do those with nothing to destroy, `~Guard` among them.
        object_frames(indirect_object, {'_pointer_variable', '_typed_callback', '_pointer_default', '_reference_callback',
                                        '_variadic_callback', '_guarded_callback', '__ZN5GuardD1Ev'})

        compile('-c', fixtures / 'excluded.cpp', '-o', 'excluded.o')
        excluded = Image(scope / 'excluded.o', kind=1)
        names = {name for name, _, section, _ in excluded.symbols if section == excluded.text().index}
        assert {'_excluded_noexcept', '_excluded_cleanup'} <= names
        assert any('excluded_inline' in name for name in names)
        assert any('excluded_specialization' in name for name in names)
        # A noexcept function terminates an exception, so it has no FDE; nor do leaves (#1930).
        object_frames(excluded, {'_use_inline', '_use_specialization', '_excluded_cleanup', '__ZN4DropD1Ev'})

        redeclarations = fixtures.with_name('linux_cleanup_free_unwind') / 'omission/written-redeclarations.cpp'
        compile('-c', redeclarations, '-o', 'redeclarations.o')
        object_frames(Image(scope / 'redeclarations.o', kind=1), {'_prior', '_later', '_eligible'})

        # A throw with nothing to destroy unwinds through its frame, as on Linux (#2162, #1930).
        compile('-c', fixtures / 'native_throw.cpp', '-o', 'throw.o')
        thrown = Image(scope / 'throw.o', kind=1)
        object_frames(thrown, {'_excluded_native_throw'})
        assert '___cxa_throw' in {name for name, _, _, _ in thrown.symbols}

        def check_scalar_aggregate(obj, functions, omitted):
            image = Image(scope / obj, kind=1)
            names = {name for name, _, section, _ in image.symbols if section == image.text().index}
            assert {'_' + name for name in omitted} <= names
            object_frames(image, {'_' + name for name in functions})

        # A call in an aggregate's default member initializer, or in a result's initializer, with a
        # destructible local pending gets a landing pad (#1104, #1930).
        compile('-c', scalar_aggregate_fixtures / 'unsupported_result_cleanup.cpp', '-o', 'unsupported_result_cleanup.o')
        check_scalar_aggregate('unsupported_result_cleanup.o', ('_Z14cleanup_resulti', '_ZN5GuardD1Ev'), ())
        assert (b'__TEXT', b'__gcc_except_tab') in Image(scope / 'unsupported_result_cleanup.o', kind=1).sections

        # PARITY: by design: the records are checked everywhere and only macOS runs the Mach-O peers.
        check_scalar_aggregate_unwind(compile, run, check_scalar_aggregate, host[0] if host else None)
        compile('-c', scalar_aggregate_fixtures / 'unsupported_cleanup.cpp', '-o', 'unsupported_cleanup.o')
        check_scalar_aggregate('unsupported_cleanup.o', ('_Z15guarded_defaultv', '_ZN5GuardD1Ev'), ())
        assert (b'__TEXT', b'__gcc_except_tab') in Image(scope / 'unsupported_cleanup.o', kind=1).sections

        compile('-c', fixtures / 'native_peer.cpp', '-o', 'native.o')
        frames.update(object_frames(Image(scope / 'native.o', kind=1), {'_peer', '_main'}))
        compile('bridge.o', 'native.o', '-o', 'native')
        check_native(scope / 'native', frames)
        # PARITY: by design: only an arm64 macOS host can execute these linked Mach-O images.
        if host:
            run('./native')
            run(host[0], '-std=c++20', '-pedantic-errors', '-O0', '-fexceptions', '-fno-lto',
                fixtures / 'peer.cpp', 'bridge.o', '-o', 'hosted')
            run('./hosted')
            run(host[0], '-std=c++20', '-pedantic-errors', '-O0', '-fexceptions', '-fno-lto',
                indirect / 'peer.cpp', 'indirect.o', '-o', 'indirect')
            run('./indirect')


if __name__ == '__main__':
    main()
