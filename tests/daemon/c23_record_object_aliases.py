"""Tag and typedef spellings share C23 file objects through header edits (#4877)."""

import os
import sys

from c23_scalar_alignment import check_storage, require_placement
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error
from process import Env, failures


def check_aliases(world):
    directory = FIXTURES / 'record-object-aliases'
    source = world.scope / 'records.c'
    header = world.scope / 'api.h'
    definitions = (directory / 'provider.h').read_text()
    tentative = (directory / 'tentative.accept.c').read_text()
    original = (directory / 'api.h').read_text()
    reordered = original.replace('int first; int second;', 'int second; int first;', 1)
    conflict = original.replace('extern Pair shared;',
                                'typedef struct Rival { int first; int second; } Rival;\nextern Rival shared;')
    assert len({original, reordered, conflict}) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def placed(declarations, reverse):
                header.write_text(declarations)
                source.write_text(definitions)
                binary, objects = require_placement(world, source, target, profile)
                assert 'absent' not in objects, options
                for name, (low, high) in (('shared', (13, 37)), ('reverse', reverse), ('pending', (0, 0)),
                                          ('deferred', (61, 83)), ('plain', (89, 97))):
                    check_storage(objects, target, name, 4, 8, low | (high << 32))
                return binary

            before = placed(original, (41, 59))
            if pid is None:
                pid = world.pid()
            # Only the designated initializer follows the names to their new offsets.
            assert placed(reordered, (59, 41)) != before, options
            header.write_text(conflict)
            check_error(world, source, definitions, options, 'struct Pair shared', 'shared')
            assert placed(original, (41, 59)) == before, options
            source.write_text(tentative)
            _, objects = require_placement(world, source, target, profile)
            check_storage(objects, target, 'staged', 4, 8, 17 | (29 << 32))
            world.same_daemon(f'C23 record object aliases in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_aliases(world)
    finally:
        world.close()
    sys.exit(bool(failures))
