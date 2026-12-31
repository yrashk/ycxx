"""Automatic C23 record initializer expressions and overridden clauses (#4881)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_clauses(world):
    directory = FIXTURES / 'record-integer-clauses'
    source = world.scope / 'clauses.c'
    (world.scope / 'api.h').write_text((directory / 'api.h').read_text())
    original = (directory / 'provider.h').read_text()
    edited = original.replace('evaluate(n + 2)', 'evaluate(n + 5)')
    changed = original.replace('Bias = 7', 'Bias = 9')
    overridden = (directory / 'overridden.reject.c').read_text()
    argument = (directory / 'argument.reject.c').read_text()
    functions = ('arithmetic', 'revised')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                # Only require spans for the calls that must execute.
                marks = marker_positions(text, ('return observe(', 'evaluate(n + '))
                assert len(marks) == 4, marks
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            before = valid(original)
            if pid is None:
                pid = world.pid()
            for text, name, stable in ((edited, 'revised', 'arithmetic'), (changed, 'arithmetic', 'revised')):
                binary, ir = valid(text)
                assert binary != before[0], (options, name)
                assert ir[stable] == before[1][stable], (options, stable)
            check_error(world, source, overridden, options, 'p + 1', 'p')
            check_error(world, source, argument, options, 'evaluate()', ')')
            assert valid(original) == before, options
            world.same_daemon(f'C23 record integer clauses in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_clauses(world)
    finally:
        world.close()
    sys.exit(bool(failures))
