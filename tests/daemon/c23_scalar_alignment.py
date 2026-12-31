"""File-scope C object placement and member alignment (#3923, #4863, #4864)."""

from dataclasses import dataclass
from pathlib import Path
import os
from struct import Struct, unpack_from
import sys

from process import Env, failures


C_PROFILES = ('spec', 'gcc', 'clang')
TARGETS = ('x86_64-unknown-linux-gnu', 'aarch64-unknown-linux-gnu', 'arm64-apple-darwin')
FIXTURES = Path(__file__).resolve().parents[1] / 'own/c23/declarations/scalar-object-alignment'
EDIT = (
    '#include "width.h"\n'
    'extern int stable_record;\n'
    'alignas(CurrentWidth) int stable_record = 17359;\n'
    'extern int stable_record;\n'
)


@dataclass(frozen=True)
class Storage:
    alignment: int
    offset: int
    size: int
    contents: bytes | None
    external: bool


def c_string(data, offset):
    return data[offset:data.index(0, offset)].decode('ascii')


def elf_storage(data):
    # ELF64 little-endian section table, symbol table and the symbol table's string table.
    start = unpack_from('<Q', data, 40)[0]
    stride, count = unpack_from('<HH', data, 58)
    section = Struct('<IIQQQQIIQQ')
    sections = [section.unpack_from(data, start + stride * i) for i in range(count)]
    symbol = Struct('<IBBHQQ')
    storage = {}
    for _, kind, _, _, offset, size, strings, _, _, entry_size in sections:
        if kind != 2:  # SHT_SYMTAB
            continue
        strings_offset = sections[strings][4]
        assert entry_size == symbol.size
        for at in range(offset, offset + size, entry_size):
            name, flags, _, shndx, value, length = symbol.unpack_from(data, at)
            if (flags & 15) != 1 or not 0 < shndx < count:  # a defined STT_OBJECT
                continue
            _, kind, _, address, position, section_size, _, _, align, _ = sections[shndx]
            relative = value - address
            assert 0 <= relative <= relative + length <= section_size
            contents = None if kind == 8 else data[position + relative:position + relative + length]
            spelling = c_string(data, strings_offset + name)
            assert spelling not in storage, spelling
            storage[spelling] = Storage(align, relative, length, contents, (flags >> 4) == 1)  # STB_GLOBAL
    return storage


def macho_storage(data):
    # Mach-O MH_OBJECT section records and nlist_64 symbols. Sections are numbered from one.
    commands = unpack_from('<I', data, 16)[0]
    segments = {}
    symtab = None
    at = 32
    for _ in range(commands):
        command, size = unpack_from('<II', data, at)
        if command == 0x19:  # LC_SEGMENT_64
            count = unpack_from('<I', data, at + 64)[0]
            for i in range(count):
                begins = at + 72 + 80 * i
                address, length, offset, power = unpack_from('<QQII', data, begins + 32)
                flags = unpack_from('<I', data, begins + 64)[0]
                segments[len(segments) + 1] = (address, length, offset, power, flags)
        if command == 2:  # LC_SYMTAB
            symtab = unpack_from('<IIII', data, at + 8)
        at += size
    assert symtab is not None
    symbols, count, strings, _ = symtab
    entries = [unpack_from('<IBBHQ', data, symbols + 16 * i) for i in range(count)]
    storage = {}
    for name, kind, section, _, value in entries:
        if (kind & 0xee) != 0x0e:  # N_SECT, excluding STAB entries
            continue
        spelling = c_string(data, strings + name)
        if not spelling.startswith('_'):
            continue
        address, section_size, position, power, flags = segments[section]
        relative = value - address
        assert 0 <= relative < section_size
        # Mach-O has no symbol size. The section extent bounds the bytes checked by the caller.
        available = section_size - relative
        contents = None if (flags & 0xff) in (1, 12, 18) else data[position + relative:position + section_size]
        assert spelling[1:] not in storage and power < 32, spelling
        storage[spelling[1:]] = Storage(1 << power, relative, available, contents, bool(kind & 1))  # N_EXT
    return storage


def parse_storage(binary, target):
    if target == 'arm64-apple-darwin':
        assert binary[:4] == b'\xcf\xfa\xed\xfe'
        assert unpack_from('<I', binary, 4)[0] == 0x0100000c  # CPU_TYPE_ARM64
        assert unpack_from('<I', binary, 12)[0] == 1  # MH_OBJECT
        return macho_storage(binary)
    assert binary[:6] == b'\x7fELF\x02\x01'
    kind, machine = unpack_from('<HH', binary, 16)
    assert kind == 1 and machine == (62 if target.startswith('x86_64-') else 183)
    return elf_storage(binary)


def check_symbol(storage, target, name, alignment, width):
    symbol = storage[name]
    assert symbol.external, (name, symbol)
    assert symbol.alignment >= alignment and symbol.offset % alignment == 0, (name, symbol, alignment)
    if target == 'arm64-apple-darwin':
        assert symbol.size >= width, (name, symbol, width)
    else:
        assert symbol.size == width, (name, symbol, width)
    return symbol


def check_storage(storage, target, name, alignment, width, value):
    symbol = check_symbol(storage, target, name, alignment, width)
    if symbol.contents is None:
        assert value == 0, (name, symbol, value)
    else:
        assert symbol.contents[:width] == value.to_bytes(width, 'little'), (name, symbol, value)
    return symbol.alignment


def compile_object(world, source, target, profile, standard='c23'):
    output = source.with_suffix('.o')
    args = [f'--target={target}', f'-fcompat={profile}', f'-std={standard}',
            '-ffreestanding', '-O0', '-c', source.name, '-o', output.name]
    attempts = []
    for environment in (world.cold, world.daemon):
        output.unlink(missing_ok=True)
        status, stdout, stderr = world.cxx(args, world.scope, environment, timeout=30)
        assert not stdout, (args, stdout)
        attempts.append((status, stderr, output.read_bytes() if output.is_file() else None))
    assert attempts[0] == attempts[1], (args, [attempt[:2] for attempt in attempts])
    return attempts[0]


def require_placement(world, source, target, profile, standard='c23'):
    status, stderr, binary = compile_object(world, source, target, profile, standard)
    assert status == 0 and binary, (source.name, target, profile, status, stderr)
    return binary, parse_storage(binary, target)


def require_diagnostic(world, source, target, profile, diagnostic, note=None):
    status, stderr, binary = compile_object(world, source, target, profile)
    lines = stderr.decode().splitlines()
    assert status == 1 and binary is None, (source.name, target, profile, status, lines)
    primary = [line for line in lines if ': error: ' in line]
    assert len(primary) == 1 and primary[0].startswith(f'{source.name}:{diagnostic}'), lines
    if note is not None:
        assert any(line.startswith(f'{source.name}:{note}') for line in lines), lines


def placement(world):
    source = world.scope / 'placement.c'
    source.write_bytes((FIXTURES / 'placement.run.c').read_bytes())
    grouped = world.scope / 'grouped.c'
    grouped.write_text('alignas(8) int a, b;\n'
                       'alignas(16) int x = 17, y = 29, z;\n'
                       'alignas(16) int z = 31;\n')
    cxx = world.scope / 'control.cpp'
    cxx.write_bytes((FIXTURES / 'cxx-object.accept.cpp').read_bytes())
    diagnostic = world.scope / 'operand.c'
    diagnostic.write_bytes((FIXTURES / 'non-power.reject.c').read_bytes())
    for target in TARGETS:
        for profile in C_PROFILES:
            _, objects = require_placement(world, source, target, profile)
            for name, alignment, width, value in (
                ('report', 8, 4, 8351), ('count', 16, 4, 0), ('signal_strength', 32, 4, 6143),
                ('marker', 8, 1, 0), ('neutral', 4, 4, 27), ('ordinary', 4, 4, 19),
            ):
                check_storage(objects, target, name, alignment, width, value)
            assert 'absent' not in objects, (target, profile, objects)
            _, group = require_placement(world, grouped, target, profile)
            for name, alignment, value in (('a', 8, 0), ('b', 8, 0), ('x', 16, 17),
                                           ('y', 16, 29), ('z', 16, 31)):
                check_storage(group, target, name, alignment, 4, value)
            require_diagnostic(world, diagnostic, target, profile,
                               '3:9: error: C alignment must be zero or a positive power of two')
        _, objects = require_placement(world, cxx, target, 'spec', standard='c++26')
        check_storage(objects, target, 'aligned_cxx', 32, 4, 97)


def diagnostic_boundaries(world):
    # The pinned peers diverge on the p8 case. This checks the current YCXX capability
    # boundary in every profile, with the earlier written alignment as its source note.
    boundary = world.scope / 'boundary.c'
    invalid_register_alignment = (
        'error: C alignment specifier cannot appear on a typedef, function or register declaration'
    )
    cases = (
        ('alignas(64) int outside;\n',
         '1:9: error: C file-scope alignment above 32 bytes is unsupported', None),
        ('alignas(8) register int inlet;\n', f'1:1: {invalid_register_alignment}', None),
        ('register alignas(8) int inlet;\n', f'1:10: {invalid_register_alignment}', None),
        ('register int alignas(8) inlet;\n', f'1:14: {invalid_register_alignment}', None),
        ('typedef int T;\nregister T alignas(8) inlet;\n', f'2:12: {invalid_register_alignment}', None),
        ('register int inlet;\n', '1:1: error: unsupported C declaration specifier', None),
        ('extern alignas(8) int channel;\nalignas(16) int channel = 1;\n',
         '2:1: error: C object redeclarations with differing written alignment are unsupported',
         '1:8: note: '),
    )
    for profile in C_PROFILES:
        for text, diagnostic, note in cases:
            boundary.write_text(text)
            require_diagnostic(world, boundary, TARGETS[0], profile, diagnostic, note)


def edits(world, daemon):
    source = world.scope / 'edit.c'
    header = world.scope / 'width.h'
    source.write_text(EDIT)
    for target in TARGETS:
        for profile in C_PROFILES:
            header.write_text('enum { CurrentWidth = 8 };\n')
            before, objects = require_placement(world, source, target, profile)
            before_alignment = check_storage(objects, target, 'stable_record', 8, 4, 17359)

            header.write_text('enum { CurrentWidth = 32 };\n')
            after, objects = require_placement(world, source, target, profile)
            after_alignment = check_storage(objects, target, 'stable_record', 32, 4, 17359)
            assert before != after and before_alignment < after_alignment, (target, profile)

            # A bad written operand survives a stronger valid request. After repair, both
            # cold and resident compilations produce the original object bytes again.
            source.write_text(EDIT.replace('alignas(CurrentWidth)', 'alignas(3) alignas(CurrentWidth)'))
            require_diagnostic(world, source, target, profile,
                               '3:9: error: C alignment must be zero or a positive power of two')
            source.write_text(EDIT)
            header.write_text('enum { CurrentWidth = 8 };\n')
            repaired, _ = require_placement(world, source, target, profile)
            assert repaired == before, (target, profile)
            world.same_daemon(f'C scalar alignment repair in {profile}/{target}', daemon)


def record_placement(world, daemon):
    fixtures = FIXTURES.parent / 'record-alignment'
    source = world.scope / 'records.c'
    source.write_bytes((fixtures / 'placement.run.c').read_bytes())
    cxx = world.scope / 'records.cpp'
    cxx.write_bytes((fixtures / 'cxx-object.accept.cpp').read_bytes())
    weak = world.scope / 'weak-record.c'
    weak.write_bytes((fixtures / 'weaker-than-natural.reject.c').read_bytes())
    below = 'error: C alignment is less strict than the natural alignment of the object type'
    edit = world.scope / 'record-edit.c'
    header = world.scope / 'record-width.h'
    edit.write_text('#include "record-width.h"\n'
                    'struct Sample { int code; int count; };\n'
                    'extern struct Sample reading;\n'
                    'alignas(Width) struct Sample reading = {107, 113};\n'
                    'static_assert(alignof(struct Sample) == 4);\n'
                    'static_assert(sizeof(struct Sample) == 8);\n'
                    'static_assert(__builtin_offsetof(struct Sample, count) == 4);\n')

    # The three targets store the two four-byte members in little-endian order.
    def sample(objects, target, name, alignment, code, count):
        return check_storage(objects, target, name, alignment, 8, code | (count << 32))

    for target in TARGETS:
        _, objects = require_placement(world, cxx, target, 'spec', standard='c++26')
        sample(objects, target, 'aligned_sample', 32, 97, 103)
        for profile in C_PROFILES:
            _, objects = require_placement(world, source, target, profile)
            sample(objects, target, 'ordinary', 4, 13, 29)
            sample(objects, target, 'small', 8, 31, 47)
            sample(objects, target, 'middle', 16, 53, 61)
            sample(objects, target, 'large', 32, 73, 89)
            require_diagnostic(world, weak, target, profile, f'3:1: {below}')

            # Keep the source unchanged across the layout change, diagnostic and repair.
            header.write_text('enum { Width = 8 };\n')
            before, objects = require_placement(world, edit, target, profile)
            initial = sample(objects, target, 'reading', 8, 107, 113)
            header.write_text('enum { Width = 32 };\n')
            after, objects = require_placement(world, edit, target, profile)
            raised = sample(objects, target, 'reading', 32, 107, 113)
            assert before != after and initial < raised, (target, profile)
            header.write_text('enum { Width = 2 };\n')
            require_diagnostic(world, edit, target, profile, f'4:1: {below}')
            header.write_text('enum { Width = 8 };\n')
            repaired, _ = require_placement(world, edit, target, profile)
            assert repaired == before, (target, profile)
            world.same_daemon(f'C record alignment in {profile}/{target}', daemon)


def member_placement(world, daemon):
    fixtures = FIXTURES.parent / 'member-alignment'
    source = world.scope / 'members.c'
    source.write_bytes((fixtures / 'placement.run.c').read_bytes())
    cxx = world.scope / 'members.cpp'
    cxx.write_bytes((fixtures / 'cxx-member.accept.cpp').read_bytes())
    weak = world.scope / 'weak-member.c'
    weak.write_bytes((fixtures / 'weaker-than-natural.reject.c').read_bytes())
    repeated = world.scope / 'repeated.c'
    repeated.write_bytes((fixtures / 'repeated.accept.c').read_bytes())
    changed = world.scope / 'changed.c'
    changed.write_bytes((fixtures / 'changed.reject.c').read_bytes())
    invalid = world.scope / 'non-power-member.c'
    invalid.write_bytes((fixtures / 'non-power.reject.c').read_bytes())
    bits = world.scope / 'bit-field.c'
    bits.write_bytes((fixtures / 'bit-field.reject.c').read_bytes())
    # A valid alignment exceeds this implementation's member placement limit.
    outside = world.scope / 'outside.c'
    outside.write_text('struct Limit { alignas(32) int member; };\n')
    by_value = world.scope / 'member-value.c'
    by_value.write_text('struct R { alignas(16) int member; };\n'
                        'int read(struct R value) { return value.member; }\n')
    edit = world.scope / 'member-edit.c'
    header = world.scope / 'member-width.h'
    edit.write_text('#include "member-width.h"\n'
                    'struct Row {\n'
                    '    int a;\n'
                    '    alignas(Width) int b;\n'
                    '    int c;\n'
                    '};\n'
                    'struct Row sample = {19, 43, 71};\n'
                    'int read_row(const struct Row *p) { return p->b - p->c; }\n')
    below = 'error: C alignment is less strict than the natural alignment of the object type'

    def fields(objects, target, name, alignment, size, offsets, values):
        # Only member bytes are significant. Skip internal and trailing padding.
        symbol = check_symbol(objects, target, name, alignment, size)
        assert symbol.contents is not None, symbol
        actual = tuple(unpack_from('<i', symbol.contents, offset)[0] for offset in offsets)
        assert actual == values, (name, symbol, offsets, actual, values)

    for target in TARGETS:
        _, objects = require_placement(world, cxx, target, 'spec', standard='c++26')
        fields(objects, target, 'cxx_row', 16, 32, (0, 16, 20), (19, 43, 71))
        for profile in C_PROFILES:
            _, objects = require_placement(world, source, target, profile)
            fields(objects, target, 'sample', 16, 32, (0, 16, 20), (19, 43, 71))
            fields(objects, target, 'group', 8, 24, (0, 8, 16), (31, 59, 83))
            require_diagnostic(world, weak, target, profile, f'3:5: {below}')

            _, objects = require_placement(world, repeated, target, profile)
            fields(objects, target, 'repeated_entry', 8, 16, (0, 8), (5, 37))
            require_diagnostic(world, changed, target, profile,
                               '4:8: error: incompatible definition of C structure tag', '3:8: note: ')
            require_diagnostic(world, invalid, target, profile,
                               '3:13: error: C alignment must be zero or a positive power of two')
            require_diagnostic(world, bits, target, profile,
                               '3:5: error: C alignment specifier cannot appear on a typedef, function or '
                               'register declaration, or on a bit-field')
            require_diagnostic(world, outside, target, profile, '1:16: error: unsupported C record layout')

            if target.startswith('x86_64-'):
                require_placement(world, by_value, target, profile)
            else:
                require_diagnostic(world, by_value, target, profile,
                                   '2:17: error: unsupported by-value record parameter in C function definition')

            header.write_text('enum { Width = 8 };\n')
            before, objects = require_placement(world, edit, target, profile)
            fields(objects, target, 'sample', 8, 16, (0, 8, 12), (19, 43, 71))
            header.write_text('enum { Width = 16 };\n')
            after, objects = require_placement(world, edit, target, profile)
            fields(objects, target, 'sample', 16, 32, (0, 16, 20), (19, 43, 71))
            assert before != after, (target, profile)
            header.write_text('enum { Width = 2 };\n')
            require_diagnostic(world, edit, target, profile, f'4:5: {below}')
            header.write_text('enum { Width = 8 };\n')
            repaired, _ = require_placement(world, edit, target, profile)
            assert repaired == before, (target, profile)
            world.same_daemon(f'C member alignment in {profile}/{target}', daemon)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    for environment in (world.base, world.cold, world.daemon):
        environment.update(LC_ALL='C', YCXX_THREADS='2')
    try:
        warmup = world.scope / 'warmup.c'
        warmup.write_text('int warmup(void) { return 0; }\n')
        code, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', warmup.name], world.scope, world.daemon, timeout=30)
        assert code == 0, stderr
        daemon = world.pid()
        placement(world)
        diagnostic_boundaries(world)
        edits(world, daemon)
        record_placement(world, daemon)
        member_placement(world, daemon)
        world.same_daemon('C alignment placement, diagnostics and repair', daemon)
    finally:
        world.close()
    sys.exit(bool(failures))
