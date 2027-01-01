"""C23 automatic and persistent local unions reached by tag and typedef (#4888)."""

import os
import sys

from c23_scalar_alignment import require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_storage(world):
    directory = FIXTURES / 'local-union-storage'
    source = world.scope / 'storage.c'
    header = world.scope / 'api.h'
    original = (directory / 'api.h').read_text()
    wider = original.replace('unsigned int flags', 'unsigned long flags')
    provider = (directory / 'provider.h').read_text()
    edited = provider.replace('.flags = -7', '.flags = -17')
    automatic = provider.replace('.flags = n', '.flags = n + 1')
    assert original != wider and len({provider, edited, automatic}) == 3
    excess = (directory / 'excess.reject.c').read_text()
    nonconstant = (directory / 'nonconstant.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(layout, text):
                header.write_text(layout)
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                width = 8 if layout == wider else 4
                mask = (1 << (8 * width)) - (17 if text == edited else 7)
                # Match the active bytes only. The private symbol names are implementation details.
                for data in (bytes((13, 0, 0, 0)), mask.to_bytes(width, 'little')):
                    matches = [obj for obj in objects.values() if obj.contents and obj.contents.startswith(data)]
                    assert len(matches) == 1, (options, data, objects)
                    obj = matches[0]
                    assert not obj.external and obj.alignment >= width and obj.offset % width == 0, obj
                    # PARITY: by design: Mach-O reports the extent to the next symbol, including padding.
                    if target == 'arm64-apple-darwin':
                        assert obj.size >= width, obj
                    else:
                        assert obj.size == width, obj
                return binary

            before = inspect(original, provider)
            if pid is None:
                pid = world.pid()
            assert inspect(original, edited) != before, options
            assert inspect(original, automatic) != before, options
            assert inspect(wider, provider) != before, options
            header.write_text(original)
            check_error(world, source, excess, options, '43, 47', '47')
            check_error(world, source, nonconstant, options, '.flags = n', 'n')
            assert inspect(original, provider) == before, options
            world.same_daemon(f'C23 local union storage in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_storage(world)
    finally:
        world.close()
    sys.exit(bool(failures))
