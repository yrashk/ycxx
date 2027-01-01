"""C23 double element addresses and stores across layout and qualifier edits (#4979–4981)."""

import os
import re
import sys

from c23_static_arrays import ARRAY_READ_IR, C_PROFILES, TARGETS, check_error, check_valid, normalize_ir
from process import Env, failures


HEADER = """struct s { int n; double d[]; };
struct Fixed { int n; double d[2]; };
void *allocate(unsigned long);
void release(void *);
"""
SOURCE = """#include "elements.h"
int locate(const struct s *p, int i) {
    const double *view = &(p->d[i++]);
    return i;
}

int readback(const struct s *p, int i) {
    return p->d[i] != 42.;
}

int update(struct s *p, int i) {
    double *dp;
    dp = &p->d[i++];
    *dp = 42;
    return i;
}

int control(struct Fixed *p) {
    double *dp = &p->d[1];
    *dp = 42;
    return p->d[1] != 42.;
}

int unequal(void) {
    struct s *first = allocate(sizeof(*first) + 10);
    if (!first) return 1;
    struct s *second = allocate(sizeof(*second) + 6);
    if (!second) { release(first); return 2; }
    double *dp = &first->d[0];
    *dp = 42;
    dp = &(second->d[0]);
    int bad = first->d[0] != 42.;
    release(second);
    release(first);
    return bad;
}
"""


def reads_element(ir):
    # Ignore loads of the pointer and index themselves. Only the readback
    # control should load from the result of the subscript calculation.
    ops = ARRAY_READ_IR.findall(ir)
    [address] = [value for value, _, op, _ in ops if op == 'ptr_add']
    return any(re.findall(r'%\d+', args)[-1] == address for _, _, op, args in ops if op == 'load')


def check_addresses(world):
    source = world.scope / 'addresses.c'
    header = world.scope / 'elements.h'
    wider = HEADER.replace('int n; double d[];', 'int n; int x; int y; double d[];')
    locked = wider.replace('double d[];', 'const double d[];')
    edited = SOURCE.replace('*dp = 42;', '*dp = 17;', 1)
    frozen = edited.replace('double *dp;', 'const double *dp;')
    functions = ('locate', 'readback', 'update', 'control', 'unequal')
    assert len({HEADER, wider, locked}) == 3 and len({SOURCE, edited, frozen}) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text):
                binary, ir = check_valid(world, source, text, options, functions, {}, normalize_ir)
                assert reads_element(ir['readback']), ir['readback']
                assert not reads_element(ir['locate']), ir['locate']
                return binary, ir

            header.write_text(HEADER)
            before = valid(SOURCE)
            if pid is None:
                pid = world.pid()
            changed = valid(edited)
            assert changed[0] != before[0] and changed[1]['unequal'] == before[1]['unequal'], options
            # N3096 6.7.2.1p27. The flexible tail moves from 8 to 16.
            # Only the first allocation ever has room for a double.
            header.write_text(wider)
            shifted = valid(edited)
            assert shifted[0] != changed[0] and shifted[1]['control'] == changed[1]['control'], options
            for text in (frozen, '\n' + frozen):
                check_error(world, source, text, options, '*dp = 17;', '=')
            header.write_text(locked)
            check_error(world, source, edited, options, 'dp = &p->d[i++]', '&')
            header.write_text(wider)
            assert valid(edited) == shifted, options
            header.write_text(HEADER)
            assert valid(edited) == changed, options
            assert valid(SOURCE) == before, options
            world.same_daemon(f'C23 double element addresses in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 double address checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_addresses(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
