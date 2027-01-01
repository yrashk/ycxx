"""Static scalar array members resume initialization at the current extent (#4878)."""

import os
from struct import pack
import sys

from c23_scalar_alignment import check_storage, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_members(world):
    directory = FIXTURES / 'scalar-array-members'
    source = world.scope / 'arrays.c'
    header = world.scope / 'api.h'
    provider = (directory / 'provider.h').read_text()
    outside = (directory / 'outside.reject.c').read_text()
    original = (directory / 'api.h').read_text()
    larger = original.replace('int buf[3]', 'int buf[4]')
    assert original != larger
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def packet(objects, name, *values):
                data = pack('<' + 'i' * len(values), *values)
                check_storage(objects, target, name, 4, len(data), int.from_bytes(data, 'little'))

            def inspect(layout):
                header.write_text(layout)
                source.write_text(provider)
                binary, objects = require_placement(world, source, target, profile)
                extra = (0,) if layout == larger else ()
                # A closing brace leaves the array, but elision continues within it.
                packet(objects, 'partial', 0, 11, 13, 0, *extra, 17)
                packet(objects, 'onward', 0, 0, 19, 23, 29, *extra)
                packet(objects, 'flat', 31, 37, 41, 43, 47, *extra)
                packet(objects, 'replaced', 0, 67, 0, 0, *extra, 71)
                packet(objects, 'patched', 0, 73, 89, 83, *extra, 97)
                data = pack('<4Bi', 127, 0, 211, 251, 103)
                check_storage(objects, target, 'packed', 4, 8, int.from_bytes(data, 'little'))
                return binary

            before = inspect(original)
            if pid is None:
                pid = world.pid()
            assert inspect(larger) != before, options
            # The same designator selects the last element only with the larger header.
            source.write_text(outside)
            _, objects = require_placement(world, source, target, profile)
            packet(objects, 'bad', 0, 0, 0, 0, 1, 0)
            header.write_text(original)
            check_error(world, source, outside, options, '.buf[3]', '3')
            assert inspect(original) == before, options
            # N3096 §§6.6, 6.7.10. A single enumerator determines
            # both the position and the value in the object image.
            enums = (directory / 'enum-index.run.c').read_text()
            for index in (2, 1, 2):
                source.write_text(enums.replace('I = 2', f'I = {index}'))
                _, objects = require_placement(world, source, target, profile)
                check_storage(objects, target, 'row', 4, 12, index << (32 * index))
            world.same_daemon(f'C23 scalar array members in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_members(world)
    finally:
        world.close()
    sys.exit(bool(failures))
