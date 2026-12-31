"""C23 block record completion, enclosing tags and local bound edits (#4893)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_definitions(world):
    directory = FIXTURES / 'block-record-definitions'
    source = world.scope / 'definitions.c'
    header = world.scope / 'outer.h'
    original = (directory / 'outer.h').read_text()
    hidden = original.replace('N = 7', 'N = 9')
    larger = original.replace('int b;', 'int b; int c;')
    provider = (directory / 'definitions.h').read_text()
    edited = provider.replace('N = 3', 'N = 5')
    functions = ('recursive_size', 'pair_value', 'union_value', 'restored', 'local_size')
    conflict = (directory / 'redefinition.reject.c').read_text()
    repaired = conflict.replace('struct Local { int key; };', 'struct Local;')
    incomplete = (directory / 'recursive.reject.c').read_text()
    bound = (directory / 'bound.reject.c').read_text()
    assert len({original, hidden, larger}) == 3 and provider != edited and conflict != repaired
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names=functions):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # The file enumerator never determines the bound of the local structure member.
            header.write_text(hidden)
            assert valid(provider) == before, options
            for layout, text, changed in ((hidden, edited, 'local_size'), (larger, provider, 'restored')):
                header.write_text(layout)
                binary, ir = valid(text)
                assert binary != before[0], (options, changed)
                for name in functions:
                    if name != changed:
                        assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            legal = valid(repaired, ('conflict',))
            check_error(world, source, conflict, options, 'Local { unsigned', 'Local', syntax_only=True)
            assert valid(repaired, ('conflict',)) == legal, options
            check_error(world, source, incomplete, options, 'struct Node child', 'struct', syntax_only=True)
            check_error(world, source, bound, options, 'slots[N]', 'N', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block record definitions in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_definitions(world)
    finally:
        world.close()
    sys.exit(bool(failures))
