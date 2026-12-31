"""Automatic C23 initialization through anonymous structure and union members (#4889)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_promoted(world):
    directory = FIXTURES / 'promoted-initializers'
    source = world.scope / 'promoted.c'
    (world.scope / 'api.h').write_text((directory / 'api.h').read_text())
    header = world.scope / 'records.h'
    original = (directory / 'records.h').read_text()
    larger = original.replace('int y;', 'int y; int z;')
    provider = (directory / 'provider.h').read_text()
    switched = provider.replace('.alias = n', '.value = n')
    assert original != larger and switched != provider
    functions = ('onward', 'update', 'sparse', 'select_alias', 'select_value')
    excess = (directory / 'excess.reject.c').read_text()
    overridden = (directory / 'overridden.reject.c').read_text()
    path = (directory / 'path.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                marks = marker_positions(text, ('return inspect_',))
                assert len(marks) == len(functions), marks
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            header.write_text(original)
            before = valid(provider)
            if pid is None:
                pid = world.pid()
            # Both promoted fields are int at the same offset. Their union steps differ.
            _, ir = valid(switched)
            assert ir['select_alias'] != before[1]['select_alias'], (options, ir['select_alias'])
            # The final positional value in onward now selects z instead of the outer tail.
            header.write_text(larger)
            binary, ir = valid(provider)
            assert binary != before[0], options
            for name in ('select_alias', 'select_value'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            check_error(world, source, excess, options, '83, 89', '89')
            check_error(world, source, overridden, options, '.alias = p', 'p')
            check_error(world, source, path, options, '.x.y', 'y')
            assert valid(provider) == before, options
            world.same_daemon(f'C23 promoted initializers in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_promoted(world)
    finally:
        world.close()
    sys.exit(bool(failures))
