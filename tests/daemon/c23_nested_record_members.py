"""C23 nested record initializers resume at the next leaf or after a brace pair (#4879)."""

import os
from struct import pack
import sys

from c23_scalar_alignment import check_storage, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_nested(world):
    directory = FIXTURES / 'nested-record-members'
    source = world.scope / 'nested.c'
    header = world.scope / 'api.h'
    provider = (directory / 'provider.h').read_text()
    excess = (directory / 'excess.reject.c').read_text()
    original = (directory / 'api.h').read_text()
    larger = original.replace('int b;', 'int b; int c;')
    assert original != larger
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def box(objects, name, *values):
                data = pack('<' + 'i' * len(values), *values)
                check_storage(objects, target, name, 4, len(data), int.from_bytes(data, 'little'))

            def inspect(layout):
                header.write_text(layout)
                source.write_text(provider)
                binary, objects = require_placement(world, source, target, profile)
                extra = (0,) if layout == larger else ()
                box(objects, 'mixed', 0, 3, *extra, 0, 4, 5)
                box(objects, 'braced', 7, 0, *extra, 11, 13, 0)
                box(objects, 'flat', 17, 19, 23, 29, 31, *extra)
                box(objects, 'patched', 37, 43, *extra, 0, 0, 0)
                # After .p = {53}, the next value always initializes buf[0].
                box(objects, 'replaced', 53, 0, *extra, 59, 0, 0)
                # After .p.b = 61, the next value selects p.c when it exists.
                box(objects, 'onward', 0, 61, 67, 71, 0, *extra)
                return binary

            before = inspect(original)
            if pid is None:
                pid = world.pid()
            assert inspect(larger) != before, options
            source.write_text(excess)
            _, objects = require_placement(world, source, target, profile)
            box(objects, 'bad', 17, 23, 29, 0, 0, 0)
            header.write_text(original)
            check_error(world, source, excess, options, '17, 23, 29', '29')
            assert inspect(original) == before, options
            world.same_daemon(f'C23 nested record members in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_nested(world)
    finally:
        world.close()
    sys.exit(bool(failures))
