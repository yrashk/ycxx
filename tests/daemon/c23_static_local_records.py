"""C23 block-static structures with independent storage under the same spelling (#4880)."""

import os
from struct import pack
import sys

from c23_scalar_alignment import require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_local_records(world):
    directory = FIXTURES / 'static-local-records'
    source = world.scope / 'local.c'
    (world.scope / 'api.h').write_text((directory / 'api.h').read_text())
    original = (directory / 'provider.h').read_text()
    member = (directory / 'member.reject.c').read_text()
    nonconstant = (directory / 'nonconstant.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def inspect(text, initial, replacement):
                source.write_text(text)
                binary, objects = require_placement(world, source, target, profile)
                # Block-scope objects have no prescribed assembler spelling.
                expected = [pack('<ii', 0, initial), pack('<ii', replacement, -17)]
                for data in expected:
                    matches = [obj for obj in objects.values() if obj.contents and obj.contents[:8] == data]
                    assert len(matches) == 1, (options, data, objects)
                    obj = matches[0]
                    assert not obj.external and obj.alignment >= 4 and obj.offset % 4 == 0, obj
                    # PARITY: by design: Mach-O symbols lack an independent size field.
                    if target != 'arm64-apple-darwin':
                        assert obj.size == 8, obj
                return binary

            before = inspect(original, 3, 13)
            if pid is None:
                pid = world.pid()
            assert inspect(original.replace('Initial = 3', 'Initial = 23'), 23, 13) != before
            assert inspect(original.replace('.a = 13', '.a = 29'), 3, 29) != before
            check_error(world, source, member, options, '.other = 3', 'other')
            check_error(world, source, nonconstant, options, '.b = n', 'n')
            assert inspect(original, 3, 13) == before, options
            world.same_daemon(f'C23 local static records in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_local_records(world)
    finally:
        world.close()
    sys.exit(bool(failures))
