"""C23 explicit static compound literals in file-scope pointer initializers (#4911)."""

import os
from struct import pack
import sys

from c23_file_literal_address import elf_links, macho_links
from c23_scalar_alignment import check_symbol, parse_storage
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, compile_pair
from process import Env, failures


def check_literals(world):
    directory = FIXTURES / 'static-file-literals'
    source = world.scope / 'literal.c'
    (world.scope / 'api.h').write_bytes((directory / 'api.h').read_bytes())
    original = (directory / 'provider.h').read_text()
    edited = original.replace('{13}', '{31}', 1).replace('.y = 23', '.x = 47')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(text):
                (status, diagnostics, binary), _ = compile_pair(world, source, text, options)
                assert status == 0 and not diagnostics and binary, (options, diagnostics)
                objects = parse_storage(binary, target)
                darwin = target == 'arm64-apple-darwin'
                positions, links = macho_links(binary) if darwin else elf_links(binary, target)
                expected = dict(left=(13,), right=(13,), east=(0, 23), west=(0, 23))
                if text == edited:
                    expected.update(left=(31,), east=(47, 0))
                assert {key for key, obj in objects.items() if obj.external} == expected.keys(), objects
                assert len(links) == len(set(links.values())) == len(expected), links
                for name, fields in expected.items():
                    check_symbol(objects, target, name, 8, 8)
                    [obj] = [obj for key, obj in objects.items() if positions[key] == links[positions[name]]]
                    assert not obj.external and obj.alignment >= 4 and obj.offset % 4 == 0, obj
                    image = pack('<' + 'i' * len(fields), *fields)
                    assert obj.contents and obj.contents.startswith(image), (name, obj)
                    assert darwin or obj.size == len(image), obj
                return binary

            before = inspect(original)
            if pid is None:
                pid = world.pid()
            assert inspect(edited) != before, options
            for case, written, token in (('duplicate', 'static int', 'static'), ('linkage', 'extern int', 'extern'),
                                         ('nonconstant', '{source}', 'source')):
                text = (directory / f'{case}.reject.c').read_text()
                check_error(world, source, text, options, written, token, syntax_only=True)
            assert inspect(original) == before, options
            world.same_daemon(f'C23 static file literal addresses in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_literals(world)
    finally:
        world.close()
    sys.exit(bool(failures))
