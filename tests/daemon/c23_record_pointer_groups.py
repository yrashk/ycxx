"""C23 record and pointer declarators sharing one specifier across edits (#4988–4989)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


HEADER = """#define FIELDS int value;
struct Tree { FIELDS struct Tree *next; };
typedef struct Tree TNODE;
struct Pending;
"""
SOURCE = """#include "tree.h"
struct Tree root, *cursor;
TNODE left, *right;
struct Cell { FIELDS struct Cell *next; } *head, node, *tail;
struct Pending *front, *back;
extern struct Tree *right;
extern struct Cell *tail;

int main(void) {
    if (cursor != 0 || right != 0) return 1;
    if (head != 0 || tail != 0) return 2;
    if (front != 0 || back != 0) return 3;
    if (root.value != 0 || node.value != 0) return 4;
    left.value = 7;
    if (root.value != 0) return 5;
    return left.value + sizeof(struct Tree);
}
"""


def check_groups(world):
    source = world.scope / 'groups.c'
    header = world.scope / 'tree.h'
    wider = HEADER.replace('int value;', 'int value; long extra;')
    # Keep the identifiers in place and move only the star in the declaration.
    reversed_group = SOURCE.replace('TNODE left, *right;', 'TNODE *left, right;')
    reversed_group = reversed_group.replace('Tree *right;', 'Tree *left;').replace('right !=', 'left !=')
    reversed_group = reversed_group.replace('left.value', 'right.value')
    assert wider != HEADER and reversed_group != SOURCE
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, size, record, pointer):
                (rc, diagnostics, binary), _ = compile_pair(world, source, text, options)
                assert rc == 0 and not diagnostics and binary, (options, diagnostics)
                objects = parse_storage(binary, target)
                for name in ('root', 'node', record):
                    check_storage(objects, target, name, 8, size, 0)
                for name in ('cursor', pointer, 'head', 'tail', 'front', 'back'):
                    check_storage(objects, target, name, 8, 8, 0)
                # PARITY: by design: execute the linked ELF on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, 7 + size)
                return binary

            header.write_text(HEADER)
            before = valid(SOURCE, 16, 'left', 'right')
            if pid is None:
                pid = world.pid()
            changed = valid(reversed_group, 16, 'right', 'left')
            header.write_text(wider)
            larger = valid(reversed_group, 24, 'right', 'left')
            assert len({before, changed, larger}) == 3, options
            # Distinct tags stay incompatible despite their identical layouts.
            conflict = reversed_group.replace('extern struct Tree *left;', 'extern struct Cell *left;')
            check_error(world, source, conflict, options, 'Cell *left', 'left')
            wrong = reversed_group.replace('extern struct Cell *tail;', 'extern struct Cell tail;')
            check_error(world, source, wrong, options, 'Cell tail', 'tail')
            assert valid(reversed_group, 24, 'right', 'left') == larger, options
            header.write_text(HEADER)
            assert valid(reversed_group, 16, 'right', 'left') == changed, options
            assert valid(SOURCE, 16, 'left', 'right') == before, options
            world.same_daemon(f'C23 record pointer groups in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 record checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_groups(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
