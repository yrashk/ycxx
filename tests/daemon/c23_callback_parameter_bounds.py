"""Array bounds in automatic callback declarators are checked before adjustment (#4875)."""

import os
import re
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_bounds(world):
    directory = FIXTURES / 'callback-parameter-bounds'
    source = world.scope / 'bounds.c'
    header = world.scope / 'api.h'
    text = (directory / 'provider.h').read_text()
    original = (directory / 'api.h').read_text()
    wider = original.replace('Width = 3', 'Width = 9')
    invalid = original.replace('Width = 3', 'Width = 0')
    calls = {'fixed': 1, 'omitted': 1, 'local_bound': 1, 'shadow': 2}
    marks = marker_positions(text, ('return op(', 'return again('), line_start=True)
    assert len(marks) == 4 and len({original, wider, invalid}) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(layout):
                header.write_text(layout)
                binary, functions = check_valid(world, source, text, options, calls, marks, normalize_ir)
                for name, count in calls.items():
                    assert len(re.findall(r'\bcall_ind\b', functions[name])) == count, functions[name]
                return binary, functions

            before = valid(original)
            if pid is None:
                pid = world.pid()
            # No minimum extent is promised. Both valid bounds adjust to int *.
            assert valid(wider)[1] == before[1], options
            header.write_text(invalid)
            # Count is still positive and the nested Width hides zero until the block ends.
            check_error(world, source, text, options, '(*again)(int a[Width])', 'Width', syntax_only=True)
            header.write_text(original)
            local = (directory / 'zero.reject.c').read_text()
            check_error(world, source, local, options, '(*op)(int a[Width])', 'Width', syntax_only=True)
            assert valid(original) == before, options
            world.same_daemon(f'C23 callback parameter bounds in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_bounds(world)
    finally:
        world.close()
    sys.exit(bool(failures))
