"""Automatic pointer initialization from C23 compound literal addresses (#4903)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_literals(world):
    directory = FIXTURES / 'literal-pointer-init'
    source = world.scope / 'pointers.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    larger = original.replace('int y;', 'int gap; int y;')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('&(int){n++}', '&(int){n}')
    assert original != larger and provider != edited
    functions = ('integers', 'records', 'effect', 'qualified')
    integer = (directory / 'type.reject.c').read_text()
    record = (directory / 'tag.reject.c').read_text()
    readonly = (directory / 'const.reject.c').read_text()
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
            binary, ir = valid(edited)
            assert binary != before[0] and ir['effect'] != before[1]['effect'], options
            for name in ('integers', 'records', 'qualified'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(larger)
            binary, ir = valid(provider)
            assert binary != before[0], options
            for name in ('integers', 'effect'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(original)
            check_error(world, source, integer, options, '&(int)', '&', syntax_only=True)
            check_error(world, source, record, options, '&(struct Other)', '&', syntax_only=True)
            check_error(world, source, readonly, options, '*p = 17', '=', syntax_only=True)
            valid(readonly.replace('const int *p', 'int *p'), ('bad',))
            assert valid(provider) == before, options
            world.same_daemon(f'C23 literal pointer initializers in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_literals(world)
    finally:
        world.close()
    sys.exit(bool(failures))
