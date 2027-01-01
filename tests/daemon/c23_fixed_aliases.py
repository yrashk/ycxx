"""C23 fixed enum typedefs, visible tags and initialized objects across edits."""

import os
import sys

from c23_enum_definitions import observe, valid
from c23_scalar_alignment import check_storage, parse_storage
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


FORWARD = 'enum q : short;\n'
DEFINITION = 'typedef enum q : short { s } R;\nstatic_assert(sizeof(R) == sizeof(short));\n'
ALIAS = 'typedef enum q T;\nstatic_assert(sizeof(T) == sizeof(short));\n'
OBJECT = """enum E : int;
enum E : int { m = 3 };
enum E x = m;
int main(void) { return x; }
"""


def accepted(world, path, text, flags):
    result, _ = compile_pair(world, path, text, flags, syntax_only=True)
    assert result == (0, '', None), (flags, text, result)


def definitions(world, target, profile, flags):
    source = world.scope / 'definition.c'
    accepted(world, source, DEFINITION, flags)
    accepted(world, source, FORWARD + DEFINITION, flags)
    pid = world.pid()
    wrong = FORWARD + DEFINITION.replace('q : short', 'q : int')
    check_error(world, source, wrong, flags, 'q : int', 'q', syntax_only=True)
    accepted(world, source, FORWARD + DEFINITION, flags)
    accepted(world, source, DEFINITION, flags)
    world.same_daemon(f'Fixed enum definition {target}/{profile}', pid)


def aliases(world, target, profile, flags):
    source = world.scope / 'alias.c'
    complete = 'enum q : short { s };\n' + ALIAS
    accepted(world, source, complete, flags)
    pid = world.pid()
    accepted(world, source, FORWARD + ALIAS, flags)
    # Removing the declaration also removes the only binding for q.
    check_error(world, source, ALIAS, flags, 'enum q T', 'q', syntax_only=True)
    accepted(world, source, FORWARD + ALIAS, flags)
    accepted(world, source, complete, flags)
    world.same_daemon(f'Fixed enum alias {target}/{profile}', pid)


def objects(world, target, profile, flags):
    source = world.scope / 'object.c'

    def run(value):
        text = OBJECT.replace('m = 3', f'm = {value}')
        binary = valid(world, source, text, flags)
        check_storage(parse_storage(binary, target), target, 'x', 4, 4, value)
        observe(world, target, profile, [source], value)
        return binary

    before = run(3)
    pid = world.pid()
    after = run(7)
    assert before != after, flags
    assert run(3) == before, flags
    world.same_daemon(f'Initialized enum object {target}/{profile}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('Fixed enum checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for target in TARGETS:
            for profile in C_PROFILES:
                flags = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
                for check in (definitions, aliases, objects):
                    check(world, target, profile, flags)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
