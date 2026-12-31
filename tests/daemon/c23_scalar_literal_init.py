"""C23 automatic scalar initializer effects and selected member edits (#4905)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_scalars(world):
    directory = FIXTURES / 'scalar-literal-init'
    source = world.scope / 'scalars.c'
    (world.scope / 'api.h').write_text((directory / 'api.h').read_text())
    original = (directory / 'provider.h').read_text()
    effect = original.replace('.y = n++', '.y = n')
    value = original.replace('{n++, 5}', '{n++, 17}')
    assert len({original, effect, value}) == 3
    functions = ('sequence', 'branch', 'omitted')
    excess = (directory / 'excess.reject.c').read_text()
    pointer = (directory / 'pointer.reject.c').read_text()
    member = (directory / 'member.reject.c').read_text()
    repaired = member.replace('.missing', '.x')
    assert repaired != member
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=functions):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == (4 if names == functions else 1), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            before = valid(original)
            if pid is None:
                pid = world.pid()
            for text, changed in ((effect, 'sequence'), (value, 'branch')):
                binary, ir = valid(text)
                assert binary != before[0], (options, changed)
                for name in functions:
                    if name != changed:
                        assert ir[name] == before[1][name], (options, name)
            check_error(world, source, excess, options, '3, 5', '5', syntax_only=True)
            check_error(world, source, pointer, options, '(int){p}', 'p', syntax_only=True)
            check_error(world, source, member, options, '.missing', 'missing', syntax_only=True)
            # YCXX excludes self-reads. This is a subset guard, not a
            # portable constraint violation for an indeterminate value.
            for clause in ('value, 7', '.x = value'):
                self_read = ('#include "api.h"\nint bad(int n) { int value = (struct Pair){'
                             + clause + '}.x; return value; }\n')
                check_error(world, source, self_read, options, clause, 'value', syntax_only=True)
            valid(repaired, ('bad',))
            assert valid(original) == before, options
            world.same_daemon(f'C23 scalar literal initializers in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_scalars(world)
    finally:
        world.close()
    sys.exit(bool(failures))
