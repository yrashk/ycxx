"""C23 pointer and callback field initialization, cold and resident (#4916–4919)."""

import os
from struct import unpack_from
import sys

from c23_file_literal_address import elf_links, macho_links
from c23_scalar_alignment import c_string, check_symbol, parse_storage
from c23_static_arrays import (C_PROFILES, FIXTURES, TARGETS, check_error, check_valid,
                               compile_pair, marker_positions, normalize_ir)
from process import Env, failures


# N3096 §§6.5.16.1 and 6.7.10. Change a surviving clause, then check
# incompatible clauses even when a later designator replaces them.
AUTOMATIC = (
    ('pointer-fields', ('build', 'partial'), 'next, data, 13', 'next, data, 37',
     (('drop', '{source}', 'source'), ('type', 'nullptr, source', 'source'))),
    ('link-fields', ('connect', 'clear'), 'prior, data, 19', 'prior, data, 41',
     (('drop', '.next = source', 'source'), ('type', '.next = source', 'source'))),
    ('callback-fields', ('submit',), '.step = advance, 11', '.step = retreat, 11',
     (('signature', '.step = combine', 'combine'), ('overridden', '.step = combine', 'combine'))),
)


def elf_functions(data):
    """Add defined STT_FUNC positions to the object positions from elf_links."""
    table, = unpack_from('<Q', data, 40)
    stride, count = unpack_from('<HH', data, 58)
    sections = [unpack_from('<IIQQQQIIQQ', data, table + stride * i) for i in range(count)]
    [symbols] = [s for s in sections if s[1] == 2]
    strings = sections[symbols[6]][4]
    assert symbols[9] == 24
    for at in range(symbols[4], symbols[4] + symbols[5], 24):
        name, info, _, section, value, _ = unpack_from('<IBBHQQ', data, at)
        if info & 15 == 2 and section:
            yield c_string(data, strings + name), (section, value)


def check_links(data, target, direct, replaced):
    objects = parse_storage(data, target)
    if target == 'arm64-apple-darwin':
        positions, links = macho_links(data)
    else:
        positions, links = elf_links(data, target)
        positions.update(elf_functions(data))
    # All three LP64 targets place the pointer at byte eight, between
    # two four-byte integers. Ignore unrelated unwind or code relocations.
    slots = {}
    for name in ('direct', 'omitted', 'empty', 'cleared', 'replaced'):
        obj = check_symbol(objects, target, name, 8, 24)
        section, start = positions[name]
        record = {at - start: dest for (owner, at), dest in links.items()
                  if owner == section and start <= at < start + 24}
        if name in ('direct', 'replaced'):
            assert set(record) == {8}, (name, record)
            slots[name] = record[8]
        else:
            assert not record and obj.contents and obj.contents[8:16] == bytes(8), (name, record, obj)
    assert slots['direct'] != slots['replaced'], slots
    # Undefined symbols have no unique position. Supply a local definition
    # of advance in a second compilation to distinguish the two functions.
    expected = (0, 0) if direct is None else positions[direct]
    assert slots == {'direct': expected, 'replaced': positions[replaced]}, (slots, positions)


def check_static(world, source, options, target):
    directory = FIXTURES / 'static-callback-fields'
    (world.scope / 'api.h').write_bytes((directory / 'api.h').read_bytes())
    original = (directory / 'provider.h').read_text()
    defined = original + '\nint advance(int n) { return n + 23; }\n'
    swapped = defined.replace('.step = advance, 11', '.step = retreat, 11').replace('&retreat, 29', '&advance, 29')
    assert swapped != defined

    def valid(text, direct, replaced):
        (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
        assert status == 0 and not diagnostics and binary, (options, diagnostics)
        check_links(binary, target, direct, replaced)
        return binary

    before = valid(original, None, 'retreat')
    assert valid(defined, 'advance', 'retreat') != valid(swapped, 'retreat', 'advance'), options
    for case in ('signature', 'overridden'):
        text = (directory / f'{case}.reject.c').read_text()
        check_error(world, source, text, options, '.step = combine', 'combine', syntax_only=True)
    assert valid(original, None, 'retreat') == before, options


def check_automatic(world, source, options, directory, names, old, new, errors):
    fixtures = FIXTURES / directory
    (world.scope / 'api.h').write_bytes((fixtures / 'api.h').read_bytes())
    original = (fixtures / 'provider.h').read_text()
    edited = original.replace(old, new)
    assert original != edited

    def valid(text):
        marks = marker_positions(text, ('return ',), line_start=True)
        assert len(marks) == len(names), marks
        return check_valid(world, source, text, options, names, marks, normalize_ir)

    before = valid(original)
    binary, ir = valid(edited)
    assert binary != before[0], (directory, options)
    for name in names[1:]:
        assert ir[name] == before[1][name], (options, name)
    for case, written, token in errors:
        text = (fixtures / f'{case}.reject.c').read_text()
        check_error(world, source, text, options, written, token, syntax_only=True)
    assert valid(original) == before, (directory, options)


def check_fields(world):
    source = world.scope / 'fields.c'
    source.write_text('int warmup(void) { return 0; }\n')
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
            for case in AUTOMATIC:
                check_automatic(world, source, options, *case)
            check_static(world, source, options, target)
            world.same_daemon(f'C23 pointer fields in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_fields(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
