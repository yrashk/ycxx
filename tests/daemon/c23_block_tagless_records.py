"""Tagless C23 record identity across edits to block declarators (#4894)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_records(world):
    directory = FIXTURES / 'block-tagless-records'
    source = world.scope / 'records.c'
    provider = (directory / 'records.h').read_text()
    wider = provider.replace('int x; int y;', 'int x; int gap; int y;', 1)
    functions = ('copy_pair', 'selected', 'omitted')
    separate = (directory / 'distinct.reject.c').read_text()
    joined = separate.replace(';\n    struct { int x; int y; } b', ',\n    b')
    missing = (directory / 'missing.reject.c').read_text()
    assert provider != wider and separate != joined
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=functions):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # The first definition changes. The later tagless structure and union stay put.
            binary, ir = valid(wider)
            assert binary != before[0], options
            for name in ('selected', 'omitted'):
                assert ir[name] == before[1][name], (options, name)
            # Keep the assignment at the same location and split its operands' declaration.
            legal = valid(joined, ('bad',))
            check_error(world, source, separate, options, 'b = a;', 'a', syntax_only=True)
            assert valid(joined, ('bad',)) == legal, options
            check_error(world, source, missing, options, '};', ';', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 tagless local records in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_records(world)
    finally:
        world.close()
    sys.exit(bool(failures))
