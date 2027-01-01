"""Signed C enum definitions, composite calls and ordered ABI edits (#4946–4949)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_static_arrays import C_PROFILES, TARGETS, check_error, compile_pair
from process import Env, failures


ORDINARY = 'enum Step { Back = -3, Ahead = 11 };\n'
FIXED = 'enum Step : int { Back = -3, Ahead = 11 };\n'
DIRECT = """#include "step.h"
int read_step(enum Step);
int read_step(const enum Step n) { return n; }
int main(void) { return 40 + read_step(Back); }
"""
# Each slot is changed separately before combining both changes. The calls in
# early() and main() reach opposite sides of the definition in source order.
MIXED = """#include "step.h"
int take(int);
int pass(enum Step);
int value(int);
enum Step result(int);
int echo(int);
enum Step relay(enum Step);
int early(void) {
    return take(Back) + pass(Back) + value(Back) + result(Back);
}
int take(enum Step n) { return n; }
int pass(int n) { return n; }
enum Step value(int n) { return n; }
int result(int n) { return n; }
enum Step echo(enum Step n) { return n; }
int relay(int n) { return n; }
int main(void) {
    return 80 + early() + take(Back) + result(Back) + echo(Back) + relay(Back);
}
"""
LATE = """#include "step.h"
int take(enum Step n) { return n; }
enum Step give(int n) { return n; }
int before(void) { return take(Back) + give(Back); }
int take(int);
int give(int);
int main(void) { return 80 + before() + take(Back) + give(Back); }
"""
CONFLICTS = (
    ('int', 'enum Step', 'int', 'int'),
    ('int', 'int', 'int', 'enum Step'),
    ('enum Step', 'int', 'int', 'int'),
    ('int', 'int', 'enum Step', 'int'),
)


def valid(world, path, text, flags):
    (status, diagnostics, binary), _ = compile_pair(world, path, text, flags)
    assert status == 0 and not diagnostics and binary, (flags, text, diagnostics)
    return binary


def observe(world, target, profile, sources, expected):
    # PARITY: by design: the test linker emits a Linux x86-64 ELF executable.
    if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
        image = world.scope / 'observe'
        objects = [source.with_suffix('.o').name for source in sources]
        driver_image(world, world.scope, profile, ['-nostdlib', *objects], image)
        execute(image, expected)


def definitions(world, target, profile, flags):
    header = world.scope / 'step.h'
    source = world.scope / 'single.c'

    def run(text, expected):
        binary = valid(world, source, text, flags)
        observe(world, target, profile, [source], expected)
        return binary

    header.write_text(ORDINARY)
    first = run(DIRECT, 37)
    pid = world.pid()
    wrong = 'struct Step { int n; };\nint read_step(enum Step);\n'
    check_error(world, source, wrong, flags, 'enum Step', 'Step', syntax_only=True)
    const = DIRECT.replace('return n;', 'n = Ahead; return n;')
    check_error(world, source, const, flags, 'n = Ahead', 'n', syntax_only=True)
    assert run(DIRECT, 37) == first, flags
    for declaration in (ORDINARY, FIXED):
        header.write_text(declaration)
        run(DIRECT, 37)
        run(LATE, 68)
        before = run(MIXED, 56)
        header.write_text(declaration.replace('-3', '-7'))
        changed = run(MIXED, 24)
        assert changed != before, flags
        # Removing negative enumerators changes the ordinary compatible
        # integer on these targets. A fixed enum needs an explicit type edit.
        positive = declaration.replace('-3', '3')
        if declaration == FIXED:
            header.write_text(positive)
            run(MIXED, 104)
            positive = positive.replace(': int', ': unsigned int')
        header.write_text(positive)
        for result, param, defined, formal in CONFLICTS:
            body = (f'#include "step.h"\n{result} vary({param});\n'
                    f'{defined} vary({formal} n) {{ return n; }}\n')
            for text in (body, '\n' + body.replace(f'{defined} vary({formal} n)', f'{defined}    vary({formal} n)')):
                check_error(world, source, text, flags, f'vary({formal} n)', 'vary', syntax_only=True)
        header.write_text(declaration.replace('-3', '-7'))
        assert run(MIXED, 24) == changed, flags
        header.write_text(declaration)
        assert run(MIXED, 56) == before, flags
    world.same_daemon(f'C23 enum definitions {profile}/{target}', pid)


def ordered(world, target, profile, flags):
    # Follow #3448: compile main.c and provider.c separately, then link
    # in that order. Only one TU has a tag, so no incompatible pair is run.
    main = world.scope / 'main.c'
    provider = world.scope / 'provider.c'
    sources = [main, provider]
    pid = None
    for declaration in (ORDINARY, FIXED):
        for enum_provider in (False, True):
            consumer_type, provider_type = ('int', 'enum Step') if enum_provider else ('enum Step', 'int')
            caller = (('' if enum_provider else declaration) +
                      f'{consumer_type} cross({consumer_type});\n'
                      'int main(void) { return 64 + cross(-3); }\n')
            definition = ((declaration if enum_provider else '') +
                          f'{provider_type} cross({provider_type} n) {{ return n; }}\n')

            def pair(use, body, expected):
                images = (valid(world, main, use, flags), valid(world, provider, body, flags))
                observe(world, target, profile, sources, expected)
                return images

            initial = pair(caller, definition, 61)
            if pid is None:
                pid = world.pid()
            argument = caller.replace('cross(-3)', 'cross(-7)')
            updated = pair(argument, definition, 57)
            assert updated[0] != initial[0] and updated[1] == initial[1], flags
            body = definition.replace('return n;', 'return 11;')
            replaced = pair(argument, body, 75)
            assert replaced[0] == updated[0] and replaced[1] != updated[1], flags
            broken = body.replace('return 11;', 'return Missing;')
            check_error(world, provider, broken, flags, 'return Missing', 'Missing')
            assert pair(argument, body, 75) == replaced, flags
            assert pair(argument, definition, 57) == updated, flags
            assert pair(caller, definition, 61) == initial, flags
    world.same_daemon(f'ordered C23 enum ABI {profile}/{target}', pid)


def check(world):
    for target in TARGETS:
        for profile in C_PROFILES:
            flags = ['-std=c23', '-pedantic-errors', '-nostdinc', f'--target={target}', f'-fcompat={profile}']
            definitions(world, target, profile, flags)
            ordered(world, target, profile, flags)


if __name__ == '__main__':
    if not __debug__:
        sys.exit('C23 enum checks require Python assertions')
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
