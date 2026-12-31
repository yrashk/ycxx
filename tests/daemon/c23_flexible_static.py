"""Check fixed-prefix storage for file-scope flexible records and header edits (#4868)."""

import os
from struct import unpack_from
import sys

from c23_scalar_alignment import C_PROFILES, TARGETS, check_symbol, require_placement
from c23_static_arrays import FIXTURES, check_error
from process import Env, failures


EXPECTED = {
    'pending': (0, 0),
    'blank': (0, 0),
    'ordered': (37, 61),
    'named': (0, 79),
    'revised': (83, 97),
}


def check_static_prefixes(world):
    fixtures = FIXTURES / 'flexible-static'
    source = world.scope / 'definitions.c'
    header = world.scope / 'report.h'
    original = (fixtures / header.name).read_text()
    larger = (
        'struct Report { int id; int count; int extra; long long data[]; };\n'
        'static_assert(alignof(struct Report) == 8);\n'
        'static_assert(sizeof(struct Report) == 16);\n'
        'static_assert(__builtin_offsetof(struct Report, data) == 16);\n'
    )
    definitions = (fixtures / 'definitions.run.c').read_bytes()
    invalid = (fixtures / 'excess.reject.c').read_text()
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            def inspect(layout, alignment, size):
                header.write_text(layout)
                binary, storage = require_placement(world, source, target, profile)
                for name, prefix in EXPECTED.items():
                    symbol = check_symbol(storage, target, name, alignment, size)
                    # Check initialized fields, including omitted ones, but leave padding unspecified.
                    fields = prefix if layout == original else (*prefix, 0)
                    data = bytes(size) if symbol.contents is None else symbol.contents
                    assert unpack_from('<' + 'i' * len(fields), data) == fields, (name, symbol, fields)
                return binary

            source.write_bytes(definitions)
            before = inspect(original, 4, 8)
            if pid is None:
                pid = world.pid()
            assert inspect(larger, 8, 16) != before, (target, profile)
            header.write_text(original)
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
            check_error(world, source, invalid, options, '3, 5, 7', '7')
            source.write_bytes(definitions)
            assert inspect(original, 4, 8) == before, (target, profile)
            world.same_daemon(f'C23 flexible static storage in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_static_prefixes(world)
    finally:
        world.close()
    sys.exit(bool(failures))
