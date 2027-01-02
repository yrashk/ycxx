"""C23 common initial sequence after local union layout edits (#5046–5048)."""

import os
import sys

from c23_enum_definitions import valid
from c23_native_activation import execute
from c23_procedural_edits import edit
from c23_procedural_peers import warmup
from c23_static_arrays import C_PROFILES, check_error
from c23_structures_peers import record_target
from process import Env, failures


# N3096 §§6.5.2.3p6 and p9 Example 3, 6.5.16.1 and 6.7.2.1.
# The complete union remains visible. Only the common int is inspected
# through view. The double is always accessed through the active member.
HEADER = """union {
    struct { int kind; int other; } view;
    struct { int tag; double payload; } data;
} item;
"""
PROGRAM = """int main(void)
{
#include "layout.h"
    item.data.tag = 37;
    item.data.payload = 3.25;
    if (item.view.kind != 37) return 1;
    if (item.data.payload != 3.25) return 2;
    return sizeof(item);
}
"""


def check(world):
    target = record_target()
    pid = warmup(world, target)
    source = world.scope / 'main.c'
    header = world.scope / 'layout.h'
    image = world.scope / 'observe'
    # Each native ABI aligns double to 8. Move it from byte 8 to byte 16.
    wider = HEADER.replace('double payload;', 'int a; int b; double payload;')
    missing = wider.replace('int kind; ', '')
    # PARITY: by design: Darwin supplies hosted startup.
    link = [] if target == 'arm64-apple-darwin' else ['-nostdlib']

    for profile in C_PROFILES:
        flags = [f'--target={target}', f'-fcompat={profile}', '-nostdinc']
        options = [*flags, '-std=c23', '-pedantic-errors']

        def run(layout, size):
            edit(header, layout)
            obj = valid(world, source, PROGRAM, options)
            images = []
            for env in (world.cold, world.daemon):
                image.unlink(missing_ok=True)
                args = [*flags, *link, 'main.o', '-o', image.name]
                result = world.cxx(args, world.scope, env, timeout=60)
                assert result == (0, b'', b''), (args, result)
                execute(image, size)
                images.append(image.read_bytes())
            assert images[0] == images[1], flags
            return obj, images[0]

        baseline = run(HEADER, 16)
        changed = run(wider, 24)
        assert changed[0] != baseline[0], flags
        edit(header, missing)
        check_error(world, source, PROGRAM, options, 'item.view.kind', 'kind')
        assert run(wider, 24) == changed, flags
        assert run(HEADER, 16) == baseline, flags
        world.same_daemon(f'C23 common initial sequence {profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Common initial sequence checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check(world)
    finally:
        world.close()
    sys.exit(bool(failures))
