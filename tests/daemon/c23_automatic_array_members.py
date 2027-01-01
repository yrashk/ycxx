"""C23 automatic array members respond to bound edits and braced designators (#4882)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_members(world):
    directory = FIXTURES / 'automatic-array-members'
    header = world.scope / 'api.h'
    source = world.scope / 'arrays.c'
    original = (directory / 'api.h').read_text()
    larger = original.replace('int values[4]', 'int values[5]')
    assert original != larger
    provider = (directory / 'provider.h').read_text()
    outside = (directory / 'outside.reject.c').read_text()
    excess = (directory / 'excess.reject.c').read_text()
    index = (directory / 'index.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, *functions):
                marks = marker_positions(text, ('return inspect_', 'triple(n + 2)'))
                assert len(marks) == len(functions) + int('batch' in functions), marks
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider, 'batch', 'frame')
            if pid is None:
                pid = world.pid()
            header.write_text(larger)
            binary, ir = valid(provider, 'batch', 'frame')
            assert binary != before[0] and ir['frame'] == before[1]['frame'], options
            # Both selecting slot 4 and advancing past slot 3 are legal with the new bound.
            valid(outside, 'outside')
            valid(excess, 'excess')
            header.write_text(original)
            check_error(world, source, excess, options, '5, 7', '7')
            check_error(world, source, outside, options, '[4]', '4')
            check_error(world, source, index, options, '[index]', 'index')
            assert valid(provider, 'batch', 'frame') == before, options
            world.same_daemon(f'C23 automatic array members in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_members(world)
    finally:
        world.close()
    sys.exit(bool(failures))
