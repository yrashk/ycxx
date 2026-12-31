"""Block record aliases, completion, ordinary conflicts and restoration in C23 (#4896)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_aliases(world):
    directory = FIXTURES / 'block-record-typedefs'
    source = world.scope / 'aliases.c'
    header = world.scope / 'outer.h'
    original = (directory / 'outer.h').read_text()
    larger = original.replace('int tail;', 'int gap; int tail;')
    provider = (directory / 'aliases.h').read_text()
    once = provider.replace('typedef struct T T;\n    T item', 'T item')
    functions = ('completed', 'pair_sum', 'choice', 'restore')
    conflict = (directory / 'conflict.reject.c').read_text()
    repaired = conflict.replace('typedef struct Second Alias;', 'typedef struct First Alias;')
    ordinary = (directory / 'ordinary.reject.c').read_text()
    incomplete = (directory / 'incomplete.reject.c').read_text()
    assert original != larger and provider != once and conflict != repaired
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
            # Removing the repeated typedef must not affect the local object's storage.
            assert valid(once)[1] == before[1], options
            header.write_text(larger)
            binary, ir = valid(provider)
            assert binary != before[0], options
            for name in ('completed', 'pair_sum', 'choice'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            legal = valid(repaired, ('conflict',))
            check_error(world, source, conflict, options, 'Second Alias', 'Alias', syntax_only=True)
            assert valid(repaired, ('conflict',)) == legal, options
            check_error(world, source, ordinary, options, '} Item;', 'Item', syntax_only=True)
            check_error(world, source, incomplete, options, 'T item;', 'item', syntax_only=True)
            assert valid(provider) == before, options
            world.same_daemon(f'C23 block record typedefs in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_aliases(world)
    finally:
        world.close()
    sys.exit(bool(failures))
