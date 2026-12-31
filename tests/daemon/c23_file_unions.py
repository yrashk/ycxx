"""File-scope C23 union definitions retain the full layout and active value (#4885)."""

import os
import sys

from c23_scalar_alignment import check_storage, check_symbol, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_unions(world):
    directory = FIXTURES / 'file-unions'
    source = world.scope / 'unions.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    larger = original.replace('int spare', 'long long spare')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('.value = 29', '.value = 31')
    assert original != larger and edited != provider
    excess = (directory / 'excess.reject.c').read_text()
    mismatch = (directory / 'mismatch.reject.c').read_text()
    nonconstant = (directory / 'nonconstant.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(layout, text):
                header.write_text(layout)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                check_storage(objects, target, 'cleared', 4, 4, 0)
                check_storage(objects, target, 'signed_count', 4, 4, (1 << 32) - 37)
                check_storage(objects, target, 'selected', 4, 4, 19)
                check_storage(objects, target, 'revised', 4, 4, 31 if text == edited else 29)
                # The second member sets the layout. Only the first byte holds the active value.
                width = 8 if layout == larger else 4
                symbol = check_symbol(objects, target, 'compact', width, width)
                assert symbol.contents and symbol.contents[0] == 254, symbol
                return binary

            before = inspect(original, provider)
            if pid is None:
                pid = world.pid()
            assert inspect(original, edited) != before, options
            assert inspect(larger, provider) != before, options
            header.write_text(original)
            check_error(world, source, excess, options, '43, 47', '47')
            check_error(world, source, mismatch, options, 'union Entry', 'Entry')
            check_error(world, source, nonconstant, options, '.value = source', 'source')
            assert inspect(original, provider) == before, options
            world.same_daemon(f'C23 file unions in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_unions(world)
    finally:
        world.close()
    sys.exit(bool(failures))
