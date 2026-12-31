"""C23 union selection survives same-type and layout edits (#4886)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_designators(world):
    directory = FIXTURES / 'union-designators'
    source = world.scope / 'selected.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    wider = original.replace('int full; unsigned char byte;', 'int full; unsigned short byte;')
    provider = (directory / 'provider.h').read_text()
    switched = provider.replace('.left = n', '.other = n')
    assert original != wider and switched != provider
    functions = ('shrink', 'extend', 'switch_back', 'switch_out')
    excess = (directory / 'excess.reject.c').read_text()
    overridden = (directory / 'overridden.reject.c').read_text()
    unknown = (directory / 'unknown.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                marks = marker_positions(text, ('return inspect_', 'effect(n)'))
                assert len(marks) == len(functions) + 1, marks
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # Identical type and input can yield identical bytes. The field step must still change.
            _, ir = valid(switched)
            assert ir['switch_back'] != before[1]['switch_back'], (options, ir['switch_back'])
            for name in ('shrink', 'extend', 'switch_out'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(wider)
            assert valid(provider)[0] != before[0], options
            header.write_text(original)
            assert valid('\n' + provider)[1] == before[1], options
            check_error(world, source, excess, options, '53, 59', '59')
            check_error(world, source, overridden, options, '.other = p', 'p')
            check_error(world, source, unknown, options, '.absent', 'absent')
            assert valid(provider) == before, options
            world.same_daemon(f'C23 union designators in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_designators(world)
    finally:
        world.close()
    sys.exit(bool(failures))
