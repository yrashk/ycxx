"""C23 tentative enum objects, mixed declarators and compatibility (#5000–5002)."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error
from process import Env, failures


HEADER = """enum Hue { Dark = -5, Light = 13 };
typedef enum Hue Shade;
enum Other { Low = -5, High = 13 };
int read_hue(enum Hue);
"""
SOURCE = """#include "hue.h"
extern int front;
enum Hue front, *cursor;
Shade *back, rear;
extern int rear;
int read_hue(Shade value) { return value; }
int main(void) {
    if (front != 0 || rear != 0) return 1;
    if (cursor != 0 || back != 0) return 2;
    cursor = &rear;
    back = &front;
    *cursor = Dark;
    if (front != 0) return 3;
    *back = Light;
    return 40 + read_hue(*cursor) + read_hue(front);
}
"""


def check_objects(world):
    header = world.scope / 'hue.h'
    source = world.scope / 'objects.c'
    changed = HEADER.replace('-5, Light', '-9, Light')
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            flags = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def run(expected):
                binary = valid(world, source, SOURCE, flags)
                storage = parse_storage(binary, target)
                for name, width in (('front', 4), ('rear', 4), ('cursor', 8), ('back', 8)):
                    check_storage(storage, target, name, width, width, 0)
                observe(world, target, profile, [source], expected)
                return binary

            header.write_text(HEADER)
            before = run(48)
            if pid is None:
                pid = world.pid()
            header.write_text(changed)
            after = run(44)
            assert before != after, flags

            header.write_text(changed.replace('read_hue(enum Hue)', 'read_hue(enum Other)'))
            check_error(world, source, SOURCE, flags, 'read_hue(Shade', 'read_hue')
            header.write_text(changed)
            conflict = SOURCE.replace('extern int rear;', 'extern enum Other *back;')
            check_error(world, source, conflict, flags, 'Other *back', 'back')
            # On these targets an ordinary enum without negative values uses unsigned int.
            header.write_text(changed.replace('-9', '9'))
            check_error(world, source, SOURCE, flags, 'Hue front', 'front')
            later = SOURCE.replace('extern int front;', '')
            check_error(world, source, later, flags, 'extern int rear', 'rear')
            header.write_text(changed)
            assert run(44) == after, flags
            header.write_text(HEADER)
            assert run(48) == before, flags
            world.same_daemon(f'C23 enum objects {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 enum object checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_objects(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
