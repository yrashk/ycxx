"""C23 file-scope structure literals, private storage and member layout edits (#4907)."""

import os
from struct import Struct
import sys

from c23_file_literal_address import elf_links, macho_links
from c23_scalar_alignment import C_PROFILES, TARGETS, check_symbol, require_placement
from c23_static_arrays import FIXTURES, check_error
from process import Env, failures


def check_literals(world):
    directory = FIXTURES / 'file-structure-literal'
    source = world.scope / 'literal.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    aligned = original.replace('int value;', 'alignas(8) int value;')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('.value = 31', '.value = 47')
    assert provider != edited and original != aligned
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(layout, text):
                header.write_text(layout)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                darwin = target == 'arm64-apple-darwin'
                positions, links = macho_links(binary) if darwin else elf_links(binary, target)
                # Check the compiler's zero-filled static image, including internal and tail padding.
                alignment = 8 if layout == aligned else 4
                sample = Struct('<B7xiB3x' if layout == aligned else '<B3xiB3x')
                expected = dict(left=(7, -13, 19), right=(7, -13, 19),
                                view=(29, 47 if text == edited else 31, 0), empty=(0, 0, 0))
                assert {key for key, obj in objects.items() if obj.external} == expected.keys(), objects
                assert len(links) == len(set(links.values())) == len(expected), links
                for name, fields in expected.items():
                    check_symbol(objects, target, name, 8, 8)
                    [obj] = [obj for key, obj in objects.items() if positions[key] == links[positions[name]]]
                    assert not obj.external and obj.alignment >= alignment and obj.offset % alignment == 0, obj
                    assert obj.size >= sample.size if darwin else obj.size == sample.size, obj
                    data = obj.contents[:sample.size] if obj.contents is not None else bytes(sample.size)
                    assert data == sample.pack(*fields), (name, obj)
                return binary

            before = inspect(original, provider)
            if pid is None:
                pid = world.pid()
            assert inspect(aligned, provider) != before, options
            assert inspect(original, edited) != before, options
            for case, written, token in (('tag', '&(struct Other)', '&'), ('later', '(Alias)', 'Alias'),
                                         ('incomplete', '(struct Later)', 'Later'), ('nonconstant', '= source', 'source')):
                text = (directory / f'{case}.reject.c').read_text()
                check_error(world, source, text, options, written, token, syntax_only=True)
            assert inspect(original, provider) == before, options
            world.same_daemon(f'C23 file structure literal addresses in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_literals(world)
    finally:
        world.close()
    sys.exit(bool(failures))
