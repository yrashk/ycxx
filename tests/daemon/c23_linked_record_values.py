"""C23 linked record copies across header edits (#5035–5037).

N3096 §§6.2.2, 6.5.2.2, 6.5.16.1, 6.7.10p37 and 6.8.6.4.
"""

import os
from pathlib import Path
import sys

from c23_enum_definitions import observe, valid
from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, normalize_ir
from process import Env, failures


HEADER = """struct Pair { int k; int l; };
#ifdef __cplusplus
extern "C" {
#endif
extern struct Pair x;
extern struct Pair y;
struct Pair read_y(void);
int score(struct Pair p);
#ifdef __cplusplus
}
#endif
"""
PROVIDER = """#include "api.h"
struct Pair x = {7, 13};
struct Pair y = {3, 5};
struct Pair read_y(void) { return y; }
int score(struct Pair p) { return 2 * p.k + p.l; }
"""
CALLER = """#include "api.h"
struct Box { int mark; struct Pair t; };
int main(void) {
    struct Pair saved = x;
#ifdef __cplusplus
    struct Box box = {1, x};
    box.t.l = 41;
#else
    struct Box box = {1, .t = x, .t.l = 41};
#endif
    y = x;
    x.k = 23;
    struct Pair after = read_y();
    if (saved.k != after.k || saved.l != after.l) return 1;
    if (box.mark != 1 || box.t.l != 41) return 2;
    if (x.k != 23 || x.l != saved.l) return 3;
    return score(y) + box.t.k;
}
"""


def check(world, target, profile):
    flags = ['-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
    c = ['-std=c23', *flags]
    header = world.scope / 'api.h'
    provider = world.scope / 'provider.c'
    caller = world.scope / 'caller.c'
    control = world.scope / 'control.cpp'

    def run(layout, k, l):
        header.write_text(layout)
        body = check_valid(world, provider, PROVIDER, c, ('read_y', 'score'), {}, normalize_ir)
        output = valid(world, caller, CALLER, c)
        # #4934 and DR 413. GCC discards the copied sibling. The C++ control
        # patches an already initialized object, retaining both original fields.
        score = 2 * k + l
        observe(world, target, profile, [caller, provider], score + (0 if profile == 'gcc' else k))
        cpp = valid(world, control, CALLER, ['-std=c++26', *flags])
        observe(world, target, profile, [control, provider], score + k)
        return body, output, cpp

    # Legal C, but a volatile read must not use the ordinary aggregate copy.
    probe = Path(__file__).resolve().parents[1] / 'own/c23/linked-record-values/sources/volatile-source.h'
    check_error(world, world.scope / 'volatile.c', probe.read_text(), c, '= live;', 'live',
                'volatile C structure copy initialization is not supported', syntax_only=True)
    original = run(HEADER, 7, 13)
    pid = world.pid()
    swapped = HEADER.replace('int k; int l;', 'int l; int k;')
    changed = run(swapped, 13, 7)
    assert original[0][0] != changed[0][0] and original[1] != changed[1], flags
    header.write_text(swapped.replace('int l;', 'int missing;'))
    check_error(world, caller, CALLER, c, '.t.l = 41}', 'l')
    assert run(swapped, 13, 7) == changed, flags
    assert run(HEADER, 7, 13) == original, flags
    world.same_daemon(f'C23 linked record values {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Linked record checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                check(world, target, profile)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
