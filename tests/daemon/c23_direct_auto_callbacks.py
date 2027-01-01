"""C23 directly declared automatic callback pointers and their scopes (#4873)."""

import os
import re
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_locals(world):
    directory = FIXTURES / 'direct-auto-callbacks'
    source = world.scope / 'locals.c'
    header = world.scope / 'api.h'
    original = (directory / 'provider.h').read_text()
    redirected = original.replace('int (*op)(int) = increment;', 'int (*op)(int) = reflect;')
    declarations = (directory / 'api.h').read_text()
    mismatch = declarations.replace('int increment(int);', 'int increment(int, int);')
    expired = (directory / 'escaped.reject.c').read_text()
    calls = {'direct': 1, 'replace': 3, 'shadow': 3}
    marks = marker_positions(original, ('return op(',), line_start=True)
    assert len(marks) == 3 and original != redirected and declarations != mismatch
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                binary, functions = check_valid(world, source, text, options, calls, marks, normalize_ir)
                for name, count in calls.items():
                    assert len(re.findall(r'\bcall_ind\b', functions[name])) == count, functions[name]
                return binary, functions

            header.write_text(declarations)
            before = valid(original)
            if pid is None:
                pid = world.pid()
            after = valid(redirected)
            assert before[0] != after[0], options
            for name in ('replace', 'shadow'):
                assert before[1][name] == after[1][name], (options, name)
            header.write_text(mismatch)
            check_error(world, source, original, options, '(*op)(int) = increment', 'increment', syntax_only=True)
            header.write_text(declarations)
            check_error(world, source, expired, options, 'return op(n);', 'op', syntax_only=True)
            assert valid(original) == before, options
            world.same_daemon(f'C23 automatic callbacks in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_locals(world)
    finally:
        world.close()
    sys.exit(bool(failures))
