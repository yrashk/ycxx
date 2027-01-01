"""Nested anonymous C23 members and flexible array diagnostics after edits (#4968–4971)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


LAYOUT = """struct View {
    int prefix;
    union {
        struct { int i; int j; };
        struct { long k; long l; } w;
    };
    int tail;
};
"""
PROGRAM = """#include "view.h"
struct View v1;
int main(void) {
    v1.prefix = 11;
    v1.i = 13;
    if (v1.i != 13) return 1;
    v1.w.k = 17;
    if (v1.w.k != 17) return 2;
    return v1.prefix;
}
"""


def check_tails(world, source, options):
    # N3096 6.7.2.1p3. The same bracket needs a different explanation
    # depending on the owner and the surrounding members.
    for text, reason in (
        ('struct Row { int a[]; };', 'at least one'),
        ('union Row { int count; int a[]; };', 'union'),
        ('struct Row { int count; int a[]; int tail; };', 'final'),
    ):
        (rc, diagnostics, obj), _ = compile_pair(world, source, text + '\n', options, syntax_only=True)
        location = f"{source.name}:1:{text.index('[') + 1}: error: "
        assert rc == 1 and obj is None, (options, diagnostics)
        assert any(location in line and reason in line.split(location)[1]
                   for line in diagnostics.splitlines()), (options, diagnostics)
    # A promoted named member supplies the required predecessor.
    legal = 'struct Row { struct { int count; }; int a[]; };\n'
    (rc, diagnostics, obj), _ = compile_pair(world, source, legal, options, syntax_only=True)
    assert rc == 0 and not diagnostics and obj is None, (options, diagnostics)


def check_nested(world):
    header = world.scope / 'view.h'
    source = world.scope / 'members.c'
    wider = LAYOUT.replace('int prefix;', 'int prefix; long extra;')
    duplicate = LAYOUT.replace('int tail;', 'int i;')
    hidden = PROGRAM.replace('v1.w.k =', 'v1.k =')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(layout, offset):
                # Both union alternatives start together. Only i and j are promoted.
                checks = ''.join(f'static_assert(__builtin_offsetof(struct View, {field}) == {offset + delta});\n'
                                 for field, delta in (('i', 0), ('j', 4), ('w.k', 0), ('w.l', 8), ('tail', 16)))
                header.write_text(layout + checks)
                (rc, diagnostics, binary), _ = compile_pair(world, source, PROGRAM, options)
                assert rc == 0 and not diagnostics and binary, (options, diagnostics)
                check_storage(parse_storage(binary, target), target, 'v1', 8, offset + 24, 0)
                # PARITY: by design: execute the linked ELF on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, 11)
                return binary

            original = valid(LAYOUT, 8)
            if pid is None:
                pid = world.pid()
            changed = valid(wider, 16)
            assert original != changed, options
            check_error(world, source, duplicate, options, '    int i;', 'i;', syntax_only=True)
            for text in (hidden, '\n' + hidden.replace('v1.k =', '   v1.k =')):
                check_error(world, source, text, options, 'v1.k =', 'k')
            header.write_text(wider + 'extern int v1;\n')
            check_error(world, source, PROGRAM, options, 'struct View v1;', 'v1', syntax_only=True)
            header.write_text(wider.replace('} w;', '} other;'))
            check_error(world, source, PROGRAM, options, 'v1.w.k =', 'w')
            check_tails(world, source, options)
            assert valid(wider, 16) == changed, options
            assert valid(LAYOUT, 8) == original, options
            world.same_daemon(f'C23 nested anonymous fields {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 nested member checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_nested(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
