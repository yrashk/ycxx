"""C23 automatic records with a flexible tail after layout edits (#4867)."""

import os
import sys

from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


def check_local_records(world):
    source = world.scope / 'consume.c'
    header = world.scope / 'packet.h'
    original = (FIXTURES / 'flexible-local/packet.h').read_text()
    wider = original.replace('int id;', 'int id; int extra;')
    tail = original.replace('int count; int data[];', 'int count[];')
    text = '''#include "packet.h"
int consume(const struct Packet *src)
{
    struct Packet direct = *src;
    struct Packet local = direct;
    struct Packet offset = {.count = 7};
    return local.count + offset.count;
}
'''
    marks = marker_positions(text, ('return local.count',))
    header.write_text(original)
    source.write_text(text)
    status, _, stderr = world.cxx(['-std=c23', '-fsyntax-only', source.name], world.scope, world.daemon)
    assert status == 0, stderr
    pid = world.pid()
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', f'--target={target}', f'-fcompat={profile}']

            def valid(layout):
                header.write_text(layout)
                return check_valid(world, source, text, options, ('consume',), marks, normalize_ir)

            before = valid(original)
            raised = valid(wider)
            assert before[0] != raised[0], options
            # Only the header changes. The same designator now names the flexible member.
            header.write_text(tail)
            check_error(world, source, text, options, '.count = 7', 'count')
            assert valid(wider) == raised and valid(original) == before, options
            world.same_daemon(f'C23 flexible local in {profile}/{target}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_local_records(world)
    finally:
        world.close()
    sys.exit(bool(failures))
