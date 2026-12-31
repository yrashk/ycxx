"""Automatic C23 literal storage in direct and conditional blocks (#4904)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_nested(world):
    directory = FIXTURES / 'nested-literal-storage'
    source = world.scope / 'nested.c'
    (world.scope / 'api.h').write_text((directory / 'api.h').read_text())
    original = (directory / 'provider.h').read_text()
    effect = original.replace('&(int){n++}', '&(int){n}')
    changed = original.replace('*b = &(struct Pair){n, 11}', '*b = &(struct Pair){n, 43}')
    assert len({original, effect, changed}) == 3
    integer = (directory / 'type.reject.c').read_text()
    record = (directory / 'tag.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == 3, marks
                return check_valid(world, source, text, options, ('nested', 'conditional'), marks, normalize_ir)

            before = valid(original)
            if pid is None:
                pid = world.pid()
            for text, stable in ((effect, 'conditional'), (changed, 'nested')):
                binary, ir = valid(text)
                assert binary != before[0], (options, stable)
                assert ir[stable] == before[1][stable], (options, stable)
            # Source locations must move with both exits even if the operations stay unchanged.
            assert valid('\n' + original)[1] == before[1], options
            check_error(world, source, integer, options, '&(int)', '&', syntax_only=True)
            check_error(world, source, record, options, '&(struct Other)', '&', syntax_only=True)
            assert valid(original) == before, options
            world.same_daemon(f'C23 nested literal storage in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_nested(world)
    finally:
        world.close()
    sys.exit(bool(failures))
