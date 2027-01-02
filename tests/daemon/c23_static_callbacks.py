"""C23 block-static callback addresses across same-path edits (#5059)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


# N3096 §§6.2.4, 6.6 and 6.7.10. The address initializes the slot once.
# The second call must observe the replacement made during the first.
SOURCE = """typedef int (*Poll)(void);
int first(void) { return 13; }
int second(void) { return 29; }
int replacement(void) { return 37; }
Poll choose(void) { return first; }

int poll(void)
{
    static Poll slot = &first;
    int value = slot();
    slot = replacement;
    return value;
}

int main(void)
{
    int initial = poll();
    if (poll() != 37) return 1;
    return initial;
}
"""
EDITED = SOURCE.replace('&first', '&second')
INVALID = EDITED.replace('&second', 'choose()')


def check(world, target, profile):
    flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    source = world.scope / 'poll.c'

    def run(text, expected):
        binary = valid(world, source, text, flags)
        observe(world, target, profile, [source], expected)
        return binary

    original = run(SOURCE, 13)
    pid = world.pid()
    edited = run(EDITED, 29)
    assert edited != original, flags
    check_error(world, source, INVALID, flags, 'slot = choose()', 'choose')
    assert run(EDITED, 29) == edited, flags
    assert run(SOURCE, 13) == original, flags
    world.same_daemon(f'C23 static callback {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Static callback checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.close()
    sys.exit(bool(failures))
