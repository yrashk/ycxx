"""C23 same-scope enum definitions across header edits and recovery (#4982–4985)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


HEADER = """#define VALUE 5
enum R { A = 3, B, Alias = B, C = 7 };
enum Flag : int;
enum Flag : signed int { Low = VALUE, High = 9 };
typedef enum R Reading;
typedef enum Flag Saved;
int read_value(Reading);
Saved echo_flag(Saved);
"""
# N3096 6.7.2.3. C on the right denotes the prior enumerator. Reordering
# the names preserves the implicit value of B and its equality with Alias.
# The earlier typedefs must still name the tags in the later definitions.
SOURCE = """#include "values.h"
int before(void) { return C + Low; }
enum R { C = C, Alias = 4, A = 3, B };
enum Flag : signed int;
enum Flag : int { High = 9, Low = VALUE };
int read_value(enum R value) { return value; }
enum Flag echo_flag(enum Flag value) { return value; }
int main(void) { return before() + read_value(C) + echo_flag(Low) + Alias + B + High; }
"""


def check_redefinitions(world):
    source = world.scope / 'values.c'
    header = world.scope / 'values.h'
    ordinary = HEADER.replace('C = 7', 'C = 13')
    fixed = ordinary.replace('VALUE 5', 'VALUE 17')
    wrong_base = SOURCE.replace('Flag : int {', 'Flag : unsigned int {')
    duplicate = SOURCE.replace('A = 3, B', 'A = 3, B, A = 3')
    assert len({HEADER, ordinary, fixed}) == 3 and len({SOURCE, wrong_base, duplicate}) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(declarations, expected):
                header.write_text(declarations)
                (rc, diagnostics, binary), _ = compile_pair(world, source, SOURCE, options)
                assert rc == 0 and not diagnostics and binary, (options, diagnostics)
                # PARITY: by design: execute the linked ELF on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / 'observe'
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, expected)
                return binary

            original = valid(HEADER, 41)
            if pid is None:
                pid = world.pid()
            one = valid(ordinary, 53)
            both = valid(fixed, 77)
            assert len({original, one, both}) == 3, options
            check_error(world, source, wrong_base, options, 'Flag : unsigned int', 'Flag', syntax_only=True)
            check_error(world, source, duplicate, options, 'B, A = 3', 'A', syntax_only=True)
            collision = '#include "values.h"\ntypedef enum Flag Reading;\n'
            check_error(world, source, collision, options, 'Flag Reading', 'Reading', syntax_only=True)
            # Change only the first definition. The unchanged second definition
            # now has a different value, a missing name or an extra name.
            for conflict in (fixed.replace('Alias = B', 'Alias = 8'),
                             fixed.replace('C = 13', 'C = 13, Extra = 2'),
                             fixed.replace('Alias = B, ', '')):
                header.write_text(conflict)
                check_error(world, source, SOURCE, options, 'enum R {', 'R', syntax_only=True)
            assert valid(fixed, 77) == both, options
            assert valid(HEADER, 41) == original, options
            world.same_daemon(f'C23 repeated enum definitions in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 enum checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_redefinitions(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
