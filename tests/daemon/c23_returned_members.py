"""C23 members of value and pointer call results across ABI edits (#5004–5007)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


HEADER = """struct Pair { int y; int x; };
union Choice { int x; int y; };
struct Pair make(void);
union Choice pick(void);
struct Pair *get(void);
"""
SOURCE = """#include "member.h"
struct Pair slot;
int calls;

int main(void) {
    if (make().x != 17 || calls != 1) return 1;
    if (pick().x != -23 || calls != 2) return 2;
    get()->x = 31;
    if (slot.x != 31 || calls != 3) return 3;
    get()->x += 6;
    if (slot.x != 37 || calls != 4) return 4;
    int *p = &get()->x;
    if (*p != 37 || calls != 5) return 5;
    *p = 41;
    if (get()->x != 41 || calls != 6) return 6;
    return sizeof(struct Pair) + slot.x;
}

struct Pair make(void) {
    struct Pair a = { .y = 7, .x = 17 };
    calls = calls + 1;
    return a;
}
union Choice pick(void) {
    union Choice b = { -23 };
    calls = calls + 1;
    return b;
}
struct Pair *get(void) {
    calls = calls + 1;
    return &slot;
}
"""


def check_members(world):
    header = world.scope / 'member.h'
    source = world.scope / 'member.c'
    # Move x and grow the eight-byte register result to a 20-byte indirect result.
    pad = 'struct Pad { int a; int b; int c; };\n'
    large = pad + HEADER.replace('int y; int x;', 'int y; struct Pad pad; int x;')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            flags = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def run(layout, expected):
                header.write_text(layout)
                binary = valid(world, source, SOURCE, flags)
                observe(world, target, profile, [source], expected)
                return binary

            before = run(HEADER, 49)
            if pid is None:
                pid = world.pid()
            after = run(large, 61)
            assert before != after, flags
            for function in ('make', 'pick'):
                member = function + '().x'
                for statement, token in ((member + ' = 1;', '='), (member + '    += 2;', '+='),
                                         ('int *address = &' + member + ';', function)):
                    gap = '\n' if function == 'make' else '\n\n'
                    text = '#include "member.h"' + gap + 'void bad(void) { ' + statement + ' }\n'
                    check_error(world, source, text, flags, statement, token)
            assert run(large, 61) == after, flags
            assert run(HEADER, 49) == before, flags
            world.same_daemon(f'C23 returned members {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 returned member checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_members(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
