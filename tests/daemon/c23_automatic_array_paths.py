"""C23 designator paths and elided positions in automatic array members (#4883)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_paths(world):
    directory = FIXTURES / 'automatic-array-paths'
    source = world.scope / 'paths.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    larger = original.replace('int a[3]', 'int a[4]')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('.a[1] = n + 1', '.a[0] = n + 1')
    assert original != larger and provider != edited
    functions = ('flat', 'onward', 'interrupt', 'replace', 'patch')
    excess = (directory / 'excess.reject.c').read_text()
    outside = (directory / 'outside.reject.c').read_text()
    overridden = (directory / 'overridden.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, names):
                marks = marker_positions(text, ('return inspect(',))
                assert len(marks) == len(names), marks
                return check_valid(world, source, text, options, names, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider, functions)
            if pid is None:
                pid = world.pid()
            # Moving the selected index back one keeps the final positional value inside a.
            binary, ir = valid(edited, functions)
            assert binary != before[0], options
            for name in ('flat', 'interrupt', 'replace', 'patch'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(larger)
            assert valid(provider, functions)[0] != before[0], options
            # Slot 3 now exists, even when the entire array is subsequently replaced.
            valid(outside, ('outside',))
            valid(excess, ('excess',))
            header.write_text(original)
            check_error(world, source, excess, options, '89, 97', '97')
            check_error(world, source, outside, options, '.a[3]', '3')
            check_error(world, source, overridden, options, '.a[1] = p', 'p')
            assert valid(provider, functions) == before, options
            # N3096 §§6.2.1, 6.7.10. Changing the hiding declaration
            # changes only the selected element in the direct case.
            enums = (directory / 'enum-index.run.c').read_text()
            both = ('direct', 'nested')
            prior = valid(enums, both)
            assert valid(enums.replace('I = 1', 'I = 0'), both) != prior, options
            check_error(world, source, enums.replace('I = 1', 'I = 3'), options, '.a[I]', 'I')
            assert valid(enums, both) == prior, options
            world.same_daemon(f'C23 automatic array paths in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_paths(world)
    finally:
        world.close()
    sys.exit(bool(failures))
