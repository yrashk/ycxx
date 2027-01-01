"""Selected file-scope C23 union members and constant image edits (#4887)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_designators(world):
    directory = FIXTURES / 'file-union-designators'
    source = world.scope / 'selected.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    wider = original.replace('unsigned char byte', 'unsigned short byte')
    larger = original.replace('int full', 'long long full')
    provider = (directory / 'provider.h').read_text()
    same_type = provider.replace('.right = 61', '.left = 61')
    changed = provider.replace('.right = 61', '.right = 107')
    assert len({original, wider, larger}) == 3 and len({provider, same_type, changed}) == 3
    nonconstant = (directory / 'nonconstant.reject.c').read_text()
    overridden = (directory / 'overridden.reject.c').read_text()
    unknown = (directory / 'unknown.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(layout, text):
                header.write_text(layout)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                width = 8 if layout == larger else 4
                active = 2 if layout == wider else 1
                symbol = check_symbol(objects, target, 'narrowed', width, width)
                # Only the selected member's bytes have specified values.
                expected = (-3).to_bytes(active, 'little', signed=True)
                assert symbol.contents and symbol.contents[:active] == expected, symbol
                check_storage(objects, target, 'restored', width, width, 2053)
                check_storage(objects, target, 'widened', 4, 4, 4099)
                check_storage(objects, target, 'first', 4, 4, 61)
                check_storage(objects, target, 'second', 4, 4, 107 if text == changed else 61)
                check_storage(objects, target, 'revised', 4, 4, 71)
                return binary

            before = inspect(original, provider)
            if pid is None:
                pid = world.pid()
            # Switching equal-valued int members need not change the emitted bytes.
            inspect(original, same_type)
            assert inspect(original, changed) != before, options
            inspect(wider, provider)
            assert inspect(larger, provider) != before, options
            header.write_text(original)
            check_error(world, source, unknown, options, '.missing', 'missing')
            check_error(world, source, nonconstant, options, '.right = source', 'source')
            check_error(world, source, overridden, options, '.right = source', 'source')
            assert inspect(original, provider) == before, options
            world.same_daemon(f'C23 file union designators in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_designators(world)
    finally:
        world.close()
    sys.exit(bool(failures))
