"""C23 member reads via file-scope pointers and pointer copies (#4908)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_reads(world):
    directory = FIXTURES / 'file-literal-reads'
    source = world.scope / 'reads.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    aligned = original.replace('int value;', 'alignas(8) int value;')
    provider = (directory / 'provider.h').read_text()
    changed = provider.replace('return current->value;', 'return current->key;')
    assert original != aligned and provider != changed
    functions = ('direct', 'copied', 'imported', 'identity')
    incomplete = (directory / 'incomplete.reject.c').read_text()
    member = (directory / 'member.reject.c').read_text()
    drop = (directory / 'drop.reject.c').read_text()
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
            # A writable pointer must be loaded before accessing its current referent.
            for name in ('direct', 'imported'):
                ir = before[1][name]
                assert ' = global ' in ir and ir.count(' = load ') >= 2, ir
            binary, ir = valid(changed)
            assert binary != before[0] and ir['direct'] != before[1]['direct'], options
            for name in ('copied', 'imported', 'identity'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(aligned)
            assert valid(provider)[0] != before[0], options
            header.write_text(original)
            check_error(world, source, incomplete, options, 'current->value', 'current', 'C scalar member read requires a visible complete struct', syntax_only=True)
            check_error(world, source, member, options, 'external->missing', 'missing', syntax_only=True)
            check_error(world, source, drop, options, '*p = external', 'external', syntax_only=True)
            valid(drop.replace('struct Pair *p', 'const struct Pair *p'), ('bad',))
            assert valid(provider) == before, options
            world.same_daemon(f'C23 file literal reads in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_reads(world)
    finally:
        world.close()
    sys.exit(bool(failures))
