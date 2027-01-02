"""Linked and shadowing automatic callback assignments across C23 edits (#5049, #5050)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


HEADER = """typedef int (*Poll)(void);
extern Poll slot;
"""
SOURCE = """#include "poll.h"
int (*slot)();
int first(void) { return 13; }
int second(void) { return 29; }
int main(void)
{
    slot = first;
    {
        Poll slot;
        slot = &second;
        if (slot() != 29) return 1;
    }
    return slot();
}
"""
EXPLICIT = SOURCE.replace('(*slot)();', '(*slot)(void);').replace('Poll slot;', 'int (*slot)();')
REDIRECT = EXPLICIT.replace('slot = first;', 'slot = second;')
INCOMPATIBLE = HEADER.replace('(*Poll)(void)', '(*Poll)(int)')


def check(world, target, profile):
    flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    source = world.scope / 'poll.c'
    header = world.scope / 'poll.h'

    def run(text, expected):
        binary = valid(world, source, text, flags)
        observe(world, target, profile, [source], expected)
        return binary

    header.write_text(HEADER)
    original = run(SOURCE, 13)
    pid = world.pid()
    explicit = run(EXPLICIT, 13)
    redirected = run(REDIRECT, 29)
    assert redirected != explicit, flags
    header.write_text(INCOMPATIBLE)
    check_error(world, source, REDIRECT, flags, '(*slot)(void)', 'slot')
    header.write_text(HEADER)
    assert run(REDIRECT, 29) == redirected, flags
    assert run(EXPLICIT, 13) == explicit, flags
    assert run(SOURCE, 13) == original, flags
    world.same_daemon(f'C23 zero-parameter callback assignments {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Callback checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.close()
    sys.exit(bool(failures))
