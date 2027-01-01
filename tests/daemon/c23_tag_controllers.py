"""C23 generic selections through visible and shadowed record tags (#4990–4993)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, normalize_ir
from process import Env, failures


HEADER = """struct s2 { int outside; };
typedef struct s2 Outer;
struct Other { int outside; };
struct s1 { struct s2 *s2p; };
struct Box { struct s2 *choice; };
"""
SOURCE = """#include "tags.h"
static_assert(_Generic(((struct s1 *)0)->s2p, struct s2 *: 1, default: 0));

int selected(void) {
    return _Generic(((struct Box *)0)->choice, Outer *: 11, struct Other *: 19, default: 0);
}

int local(void) {
    struct s2;
    struct s1 { struct s2 *s2p; };
    static_assert(_Generic(((struct s1 *)0)->s2p, struct s2 *: 1, default: 0));
    struct s2 { struct s1 *s1p; };
    _Static_assert(_Generic(((struct s2 *)0)->s1p, struct s1 *: 1, default: 0), "back link");
    return _Generic(((struct s1 *)0)->s2p, Outer *: 3, struct s2 *: 5, default: 0);
}

int main(void) { return selected() + local(); }
"""


def check_tags(world):
    header = world.scope / 'tags.h'
    source = world.scope / 'tags.c'
    changed = HEADER.replace('struct s2 *choice', 'struct Other *choice')
    visible = SOURCE.replace('    struct s2;\n', '')
    duplicate = SOURCE.replace('struct s2 *: 5', 'Outer *: 5')
    failed = SOURCE.replace('    static_assert(_Generic(((struct s1 *)0)->s2p, struct s2 *: 1, default: 0));',
                            '    static_assert(0, "wrong tag");')
    assert changed != HEADER and len({SOURCE, visible, duplicate, failed}) == 4
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, expected):
                binary, ir = check_valid(world, source, text, options, ('selected', 'local'), {}, normalize_ir)
                for body in ir.values():
                    assert ' = load ' not in body and ' = ptr_member ' not in body, body
                # PARITY: by design: execute the linked ELF only on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, expected)
                return binary, ir

            header.write_text(HEADER)
            original, first = valid(SOURCE, 16)
            if pid is None:
                pid = world.pid()
            # Same layout, different referent. Only the file-scope choice changes.
            header.write_text(changed)
            revised, second = valid(SOURCE, 24)
            assert original != revised and first['local'] == second['local'], options
            # N3096 6.7.2.3 example 4. Without the forward, s2p binds to
            # Outer before the later definition introduces the local s2.
            outer, third = valid(visible, 22)
            assert outer != revised and second['selected'] == third['selected'], options
            check_error(world, source, duplicate, options, 'Outer *: 5', 'Outer', syntax_only=True)
            for text in (failed, '\n' + failed):
                check_error(world, source, text, options, 'static_assert(0', '0',
                            'static assertion failed: wrong tag', syntax_only=True)
            assert valid(SOURCE, 24) == (revised, second), options
            header.write_text(HEADER)
            assert valid(SOURCE, 16) == (original, first), options
            world.same_daemon(f'C23 generic tag controllers in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 tag controller checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_tags(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
