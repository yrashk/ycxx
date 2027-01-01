"""C23 double element stores and comparisons after literal and layout edits (#4976–4978)."""

import os
import sys

from c23_static_arrays import C_PROFILES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


HEADER = """struct s { int n; double d[]; };
struct Fixed { int n; double d[2]; };
extern struct s *current;
"""
SOURCE = """#include "elements.h"
int put(struct s *p, int i) {
    p->d[i++] = 4.2;
    return i;
}

int inspect(const struct s *p) {
    return p->d[0] != 4.2;
}

int update(void) {
    current->d[0] = 42;
    current->d[4] = 8.;
    return current->d[0] != 42. || current->d[4] != 8.;
}

int control(struct Fixed *p) {
    p->d[1] = 5.;
    return p->d[1] != 5.;
}
"""


def check_elements(world):
    header = world.scope / 'elements.h'
    source = world.scope / 'elements.c'
    wider = HEADER.replace('int n; double d[];', 'int n; int x; int y; double d[];')
    locked = wider.replace('double d[];', 'const double d[];')
    edited = SOURCE.replace('p->d[i++] = 4.2;', 'p->d[i++] = 8.;')
    functions = ('put', 'inspect', 'update', 'control')
    marks = marker_positions(SOURCE, ('p->d[i++]', 'return p->d[0]', 'return p->d[1]'), line_start=True)
    assert len({HEADER, wider, locked}) == 3 and edited != SOURCE and len(marks) == 3
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def layout(fields, offset):
                header.write_text(fields + f'static_assert(__builtin_offsetof(struct s, d) == {offset});\n'
                                  'static_assert(__builtin_offsetof(struct Fixed, d) == 8);\n')

            def valid(text):
                return check_valid(world, source, text, options, functions, marks, normalize_ir)

            layout(HEADER, 8)
            before = valid(SOURCE)
            if pid is None:
                pid = world.pid()
            changed = valid(edited)
            assert changed[0] != before[0], options
            for name in functions[1:]:
                assert changed[1][name] == before[1][name], (name, options)
            # On all three targets the flexible tail moves from byte 8 to
            # byte 16. The fixed array in the control stays at byte 8.
            layout(wider, 16)
            shifted = valid(edited)
            assert shifted[0] != changed[0] and shifted[1]['control'] == changed[1]['control'], options
            layout(locked, 16)
            for text in (edited, '\n' + edited):
                check_error(world, source, text, options, 'p->d[i++] = 8.;', '=')
            layout(wider, 16)
            assert valid(edited) == shifted, options
            layout(HEADER, 8)
            assert valid(edited) == changed, options
            assert valid(SOURCE) == before, options
            world.same_daemon(f'C23 double array elements in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 double element checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_elements(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
