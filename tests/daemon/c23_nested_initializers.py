"""C23 nested aggregate initialization across edits, errors and restoration (#4929–4933)."""

import os
import platform
from struct import pack
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import parse_storage
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, marker_positions, normalize_ir
from process import Env, failures


# Keep the observer unchanged. Its first failed comparison identifies the edited leaf.
CASES = (
    ('row-copy', '{11, 13}', '{11, 37}', 2, 'distinct', '{source, 17', 'source'),
    ('union-copy', '.code = 1031', '.code = 2055', 1, 'distinct', '{source, 17', 'source'),
    ('row-replace', '.y = 29', '.y = 37', 2, 'outside', '.rows[2]', '2'),
    ('union-elision', '13, 17, 19', '13, 37, 19', 3, 'excess', '19, 23', '23'),
    ('union-reselect', '.pair.y = 19', '.pair.y = 37', 1, 'unknown', '.pair.code', 'code'),
)


def matches_static(binary, target, expected):
    # Each fixture defines just one private object (frame or slot). Select
    # its symbol without relying on either its assembler spelling or its bytes.
    objects = parse_storage(binary, target)
    [obj] = [item for item in objects.values() if not item.external]
    assert obj.alignment >= 4 and obj.offset % 4 == 0 and obj.contents is not None, obj
    width = len(expected)
    # PARITY: by design: Mach-O records the available section extent, not the object size.
    if target == 'arm64-apple-darwin':
        assert obj.size >= width, obj
    else:
        assert obj.size == width, obj
    return obj.contents[:width] == expected


def check_case(world, name, old, new, changed_exit, negative, written, token):
    directory = FIXTURES / f'nested-{name}'
    source = world.scope / f'{name}.c'
    original = (directory / f'{name}.run.c').read_text()
    header = directory / f'{name}.h'
    if header.is_file():
        # Keep the shared C/C++ body in the edited source for trace positions.
        original = original.replace(f'#include "{header.name}"', header.read_text())
    assert original.count(old) == 1, name
    edited = original.replace(old, new)
    rejected = (directory / f'{negative}.reject.c').read_text()
    assert rejected.count(written) == 1, name
    moved = '\n' + rejected.replace(written, '   ' + written)
    images = {
        'union-elision': (pack('<4i', 11, 13, 17, 19), pack('<4i', 11, 13, 37, 19)),
        'union-reselect': (pack('<2i', 0, 19), pack('<2i', 0, 37)),
    }
    pid = None
    for target in TARGETS:
        for profile in C_PROFILES:
            options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']

            def valid(text, status):
                marks = marker_positions(text, ('return ',), line_start=True)
                assert len(marks) == 1, name
                binary, ir = check_valid(world, source, text, options, ('main',), marks, normalize_ir)
                if name in images:
                    initial, replacement = images[name]
                    expected = replacement if status else initial
                    assert matches_static(binary, target, expected), (name, options, expected)
                # PARITY: by design: run the linked ELF only on its matching native host.
                if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
                    image = world.scope / name
                    driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
                    execute(image, status)
                return binary, ir

            before = valid(original, 0)
            if pid is None:
                pid = world.pid()
            changed = valid(edited, changed_exit)
            assert before[0] != changed[0], (name, options)
            if name in images:
                # An extra copy outside the symbol must not hide an incorrect initializer.
                initial, _ = images[name]
                assert not matches_static(changed[0] + initial, target, initial), (name, options)
            for text in (rejected, moved):
                check_error(world, source, text, options, written, token)
            assert valid(edited, changed_exit) == changed, (name, options)
            assert valid(original, 0) == before, (name, options)
            world.same_daemon(f'C23 nested {name} in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        for case in CASES:
            check_case(world, *case)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
