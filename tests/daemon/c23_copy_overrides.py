"""C23 copied subaggregates and later field designators across modes (#4934)."""

import os
import platform
import sys

from c23_native_activation import driver_image, execute
from c23_scalar_alignment import compile_object
from c23_static_arrays import C_PROFILES, FIXTURES, TARGETS, check_error, check_valid, normalize_ir
from process import Env, failures


DIRECTORY = FIXTURES / 'copy-overrides'
# Change only the last patched value, leaving every earlier check of siblings
# and producer counts intact. Each expected exit identifies its observer.
CASES = (
    ('direct', '.first.x = 29', '.first.x = 37', 12),
    ('full', '.first.y = 29', '.first.y = 37', 4),
    ('continuation', '.first.y = 5', '.first.y = 37', 3),
)


def run_native(world, source, target, profile, expected):
    # PARITY: by design: this helper links a native Linux x86-64 ELF.
    if target == 'x86_64-unknown-linux-gnu' and sys.platform == 'linux' and platform.machine() == 'x86_64':
        image = world.scope / 'observe'
        driver_image(world, world.scope, profile, ['-nostdlib', source.with_suffix('.o').name], image)
        execute(image, expected)


def check_modes(world, source, target, name):
    # Use the retaining observer unchanged. For full, the *only* semantic
    # difference visible to this observer is the number of calls to produce.
    source.write_bytes((DIRECTORY / f'{name}-spec.run.c').read_bytes())
    images = {}
    for profile in ('spec', 'gcc', 'clang', 'gcc', 'spec'):
        status, stderr, binary = compile_object(world, source, target, profile)
        assert status == 0 and binary, (target, name, profile, status, stderr)
        assert images.setdefault(profile, binary) == binary, (target, name, profile)
        discard = profile == 'gcc' and name != 'continuation'
        run_native(world, source, target, profile, int(discard))
    if name != 'continuation':
        assert images['gcc'] != images['spec'] and images['gcc'] != images['clang'], (name, target)


def check_overrides(world):
    source = world.scope / 'overrides.c'
    (world.scope / 'pair.h').write_bytes((DIRECTORY / 'pair.h').read_bytes())
    pid = None
    for target in TARGETS:
        for name, old, new, changed_exit in CASES:
            header = world.scope / f'{name}.h'
            original = (DIRECTORY / header.name).read_text()
            assert original.count(old) == 1, name
            edited = original.replace(old, new)
            functions = ('main',) if name == 'continuation' else ('produce', 'main')
            header.write_text(original)
            check_modes(world, source, target, name)
            if pid is None:
                pid = world.pid()
            for profile in C_PROFILES:
                options = ['-std=c23', '-pedantic-errors', f'--target={target}', f'-fcompat={profile}']
                observer = (DIRECTORY / f'{name}-{profile}.run.c').read_text()
                if name != 'continuation':
                    assert f'#define EXPECT_CALLS {int(profile != "gcc")}' in observer, observer

                def valid(status):
                    result = check_valid(world, source, observer, options, functions, {}, normalize_ir)
                    run_native(world, source, target, profile, status)
                    return result

                before = valid(0)
                header.write_text(edited)
                changed = valid(changed_exit)
                assert before[0] != changed[0], (target, profile, name)
                if 'produce' in functions:
                    assert before[1]['produce'] == changed[1]['produce'], (target, profile, name)
                if name != 'continuation':
                    case, written, token = (('outside', '[2].y', '2') if name == 'direct' else
                                            ('unknown', '.first.second', 'second'))
                    invalid = (DIRECTORY / f'{case}.reject.c').read_text()
                    assert invalid.count(written) == 1, case
                    moved = '\n' + invalid.replace(written, '   ' + written)
                    for text in (invalid, moved):
                        check_error(world, source, text, options, written, token)
                    assert valid(changed_exit) == changed, (target, profile, name)
                header.write_text(original)
                assert valid(0) == before, (target, profile, name)
                world.same_daemon(f'C23 copy overrides {name} in {profile}/{target}', pid)


if __name__ == '__main__':
    if not __debug__:
        sys.exit("C23 record checks require Python assertions")
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_overrides(world)
    finally:
        world.pids.clear()  # close queries the current daemon before shutdown
        world.close()
    sys.exit(bool(failures))
