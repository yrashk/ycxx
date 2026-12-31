"""C23 static integer literals in block scope (#4912)."""

import os
from struct import pack
import sys

from c23_scalar_alignment import parse_storage, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_block(world, kind, function, edit, images, errors):
    directory = FIXTURES / f'static-{kind}-literals'
    source = world.scope / 'literal.c'
    (world.scope / 'api.h').write_bytes((directory / 'api.h').read_bytes())
    original = (directory / 'provider.h').read_text()
    edited = original.replace(*edit, 1)
    assert original != edited
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(text, values):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == 1, marks
                binary, ir = check_valid(world, source, text, options, (function,), marks, normalize_ir)
                storage = parse_storage(binary, target)
                objects = [obj for obj in storage.values() if not obj.external]
                assert len(objects) == len(values) == 2, storage
                width = 4 * len(values[0])
                for obj in objects:
                    assert obj.contents and obj.alignment >= 4 and obj.offset % 4 == 0, obj
                    assert target == 'arm64-apple-darwin' or obj.size == width, obj
                assert abs(objects[0].offset - objects[1].offset) >= width, objects
                expected = [pack('<' + 'i' * len(fields), *fields) for fields in values]
                assert sorted(obj.contents[:width] for obj in objects) == sorted(expected), objects
                return binary, ir

            before = inspect(original, images[0])
            if pid is None:
                pid = world.pid()
            assert inspect(edited, images[1])[0] != before[0], options
            # Raw external calls must not resolve to either private object.
            private = function + '.__ycxx.compound'
            raw = '_' + private if target == 'arm64-apple-darwin' else private
            source.write_text(original + f'\nextern int foreign(void) __asm__("{raw}");\n'
                              'int invoke(void) { return foreign(); }\n')
            binary, objects = require_placement(world, source, target, profile)
            assert private not in objects and raw.encode() + b'\0' in binary, (raw, objects)
            for case, written, token in errors:
                text = (directory / f'{case}.reject.c').read_text()
                check_error(world, source, text, options, written, token, syntax_only=True)
            assert inspect(original, images[0]) == before, options
            world.same_daemon(f'C23 static {kind} literals in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_block(world, 'block', 'visit', ('{3}', '{43}'),
                    (((3,), (3,)), ((43,), (3,))),
                    (('parameter', '{n}', 'n'), ('excess', '5, 7', '7')))
    finally:
        world.close()
    sys.exit(bool(failures))
