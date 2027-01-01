"""C23 member stores through replaceable pointers with file scope (#4909)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_stores(world):
    directory = FIXTURES / 'file-literal-stores'
    source = world.scope / 'stores.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    aligned = original.replace('int value;', 'alignas(8) int value;')
    provider = (directory / 'provider.h').read_text()
    changed = provider.replace('active->value = n;', 'active->key = n;')
    assert original != aligned and provider != changed
    functions = ('store_value', 'store_key', 'retained')
    incomplete = (directory / 'incomplete.reject.c').read_text()
    missing = (directory / 'missing.reject.c').read_text()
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
            for name in ('store_value', 'store_key'):
                body = before[1][name]
                # The pointer object is loaded before the selected member is written.
                start = body.index(' = global ')
                load = body.index(' = load ', start)
                assert ' = store ' in body[load:], body
            binary, ir = valid(changed)
            assert binary != before[0] and ir['store_value'] != before[1]['store_value'], options
            for name in ('store_key', 'retained'):
                assert ir[name] == before[1][name], (options, name)
            header.write_text(aligned)
            assert valid(provider)[0] != before[0], options
            header.write_text(original)
            check_error(world, source, incomplete, options, 'slot->value', 'slot', syntax_only=True)
            check_error(world, source, missing, options, 'external->missing', 'missing', syntax_only=True)
            check_error(world, source, readonly, options, 'view->value', 'value', syntax_only=True)
            valid(readonly.replace('const struct Entry *view', 'struct Entry *view'), ('bad',))
            assert valid(provider) == before, options
            world.same_daemon(f'C23 file literal stores in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_stores(world)
    finally:
        world.close()
    sys.exit(bool(failures))
