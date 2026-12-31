"""C23 file-scope compound literal identity and private relocation targets (#4906)."""

import os
from struct import unpack_from
import sys

from c23_scalar_alignment import C_PROFILES, TARGETS, c_string, check_symbol, require_placement
from c23_static_arrays import FIXTURES, check_error
from process import Env, failures


def elf_links(data, target):
    """Resolve ELF64 absolute RELA entries, including section-symbol plus offset."""
    table, = unpack_from('<Q', data, 40)
    stride, count = unpack_from('<HH', data, 58)
    sections = [unpack_from('<IIQQQQIIQQ', data, table + stride * i) for i in range(count)]
    [symtab] = [s for s in sections if s[1] == 2]
    strings = sections[symtab[6]][4]
    symbols = [unpack_from('<IBBHQQ', data, at) for at in range(symtab[4], symtab[4] + symtab[5], 24)]
    positions = {}
    for name, info, _, section, value, _ in symbols:
        if info & 15 == 1 and section:
            assert sections[section][2] & 3 == 3  # SHF_ALLOC | SHF_WRITE
            positions[c_string(data, strings + name)] = (section, value)
    links = {}
    for _, kind, _, _, start, length, _, owner, _, stride in sections:
        if kind != 4 or not sections[owner][2] & 1:
            continue
        assert stride == 24
        for at in range(start, start + length, stride):
            offset, info, addend = unpack_from('<QQq', data, at)
            assert info & 0xffffffff == (1 if target.startswith('x86_64') else 257)
            _, _, _, section, value, _ = symbols[info >> 32]
            assert (owner, offset) not in links
            links[owner, offset] = (section, value + addend)
    return positions, links


def macho_links(data):
    """Resolve ARM64_RELOC_UNSIGNED with either a symbol or a local section index."""
    sections = {}
    at = 32
    for _ in range(unpack_from('<I', data, 16)[0]):
        command, size = unpack_from('<II', data, at)
        if command == 0x19:  # LC_SEGMENT_64
            for i in range(unpack_from('<I', data, at + 64)[0]):
                base = at + 72 + 80 * i
                sections[len(sections) + 1] = unpack_from('<QQIIII', data, base + 32)
        if command == 2:  # LC_SYMTAB
            symbols, count, strings = unpack_from('<III', data, at + 8)
        at += size
    entries = [unpack_from('<IBBHQ', data, symbols + 16 * i) for i in range(count)]
    positions = {}
    for name, kind, section, _, value in entries:
        if kind & 0xee == 0x0e:
            spelling = c_string(data, strings + name)
            if spelling.startswith('_'):
                positions[spelling[1:]] = (section, value)
    links = {}
    for owner, (address, _, start, _, relocations, count) in sections.items():
        for i in range(count):
            offset, info = unpack_from('<II', data, relocations + 8 * i)
            assert info >> 24 in (6, 14)  # 64-bit, non-PC-relative, type zero
            index = info & 0xffffff
            value, = unpack_from('<Q', data, start + offset)
            if info & (1 << 27):
                _, _, section, _, base = entries[index]
                value += base
            else:
                section = index
            assert (owner, address + offset) not in links
            links[owner, address + offset] = (section, value)
    return positions, links


def check_literals(world):
    directory = FIXTURES / 'file-literal-address'
    source = world.scope / 'literal.c'
    header = world.scope / 'cell.h'
    original = (directory / 'provider.h').read_text()
    cell = (directory / 'cell.h').read_text()
    edited = original.replace('second = CELL', 'second = &(int){59}')
    changed = cell.replace('17', '61')
    assert edited != original and changed != cell
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(macro, text):
                header.write_text(macro)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                darwin = target == 'arm64-apple-darwin'
                positions, links = macho_links(binary) if darwin else elf_links(binary, target)
                initial = 17 if macro == cell else 61
                expected = dict(first=initial, second=59 if text == edited else initial,
                                cleared=0, trailing=-23, view=29)
                assert {name for name, obj in objects.items() if obj.external} == expected.keys(), objects
                assert len(links) == len(set(links.values())) == len(expected), links
                for name, value in expected.items():
                    check_symbol(objects, target, name, 8, 8)
                    [obj] = [obj for key, obj in objects.items() if positions[key] == links[positions[name]]]
                    assert not obj.external and obj.alignment >= 4 and obj.offset % 4 == 0, obj
                    assert obj.size >= 4 if darwin else obj.size == 4, obj
                    actual = obj.contents[:4] if obj.contents is not None else bytes(4)
                    assert actual == value.to_bytes(4, 'little', signed=True), (name, obj)
                return binary

            before = inspect(cell, original)
            if pid is None:
                pid = world.pid()
            assert len({before, inspect(changed, original), inspect(cell, edited)}) == 3, options
            # A raw asm label can spell the generated storage name.
            # Its call must not resolve to the writable backing object.
            private = '__ycxx.compound.first.0'
            raw = '_' + private if target == 'arm64-apple-darwin' else private
            header.write_text(cell)
            source.write_text(original + f'\nextern int foreign(void) __asm__("{raw}");\n'
                              'int invoke(void) { return foreign(); }\n')
            binary, objects = require_placement(world, source, target, profile)
            assert private not in objects and raw.encode() + b'\0' in binary, (raw, objects)
            for case, written, token in (('type', '&(int)', '&'), ('excess', '7, 11', '11'),
                                         ('nonconstant', '{input}', 'input')):
                text = (directory / f'{case}.reject.c').read_text()
                check_error(world, source, text, options, written, token, syntax_only=True)
            assert inspect(cell, original) == before, options
            world.same_daemon(f'C23 file literal addresses in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_literals(world)
    finally:
        world.close()
    sys.exit(bool(failures))
