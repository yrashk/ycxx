"""Native x86-64 C23 pipeline and driver acceptance with cold and resident parity (#3419)."""

import os
from pathlib import Path
import subprocess
import sys

from process import Env, failures


PURE = """#include "values.h"
#if !defined(__STDC_VERSION__) || __STDC_VERSION__ != 202311L
#error expected C23 preprocessing
#endif
int choose(int value) {
    int threshold = THRESHOLD;
    if (value >= threshold) return value * 6;
    return value + 1;
}
int main(void) { return choose(7); }
"""
# N3096 §§6.5.3.3, 6.5.5 and 6.5.10–14. With x == 3 both right operands
# containing x - 3 must be skipped. With x == 9 each yields 2 before logical conversion.
OPERATORS = """#include "values.h"
int evaluate(int x, int y) {
    if (-y / 5 != -2 || -y % 5 != -3 || (((~y & 15) ^ 17) | 2) != 19) return 99;
    return !0x100000000ULL + 2 * (0x100000000ULL && +y)
         + 4 * (x != 3 && 12 / (x - 3)) + 8 * (x == 3 || 14 % (x - 3));
}
int main(void) { return evaluate(THRESHOLD, 13); }
"""
# N3096 §§6.5.16, 6.8.5.1. Two parameter updates for a threshold of 3 and
# none for 9. Truncating the condition call to int would skip the first loop.
LOOP = """#include "values.h"
unsigned long long more(int count) { return 0x100000000ULL * (count > THRESHOLD); }
long long decrease(int count, int step) { return count - step; }
int count_down(int count) {
    int step = 2;
    if (count < 0) return 98;
    while (more(count)) count = decrease(count, step);
    if (count > THRESHOLD) return 99;
    return count + 40;
}
int main(void) { return count_down(7); }
"""
CALLER = """int inspect(const int *);
int bias(int value) { return value + 9; }
int main(void) { int stored = STORED; return inspect(&stored); }
"""
PROVIDER = """extern "C" int bias(int);
extern "C" int inspect(const int *value) { return bias(*value); }
"""
TARGET = '--target=x86_64-pc-linux-gnu'


def execute(path, status):
    outcome = subprocess.run([path], cwd=path.parent, capture_output=True, timeout=15)
    assert (outcome.returncode, outcome.stdout, outcome.stderr) == (status, b'', b''), outcome


def driver_image(world, work, profile, inputs, output):
    flags = [TARGET, f'-fcompat={profile}', '-nostdinc']
    args = [*flags, *inputs, '-o', output.name]
    for env in (world.cold, world.daemon):
        output.unlink(missing_ok=True)
        result = world.cxx(args, work, env)
        assert result == (0, b'', b''), (args, result)
        current = output.read_bytes()
        assert current.startswith(b'\x7fELF\x02\x01') and current[18:20] == b'\x3e\x00', args
        if env is world.cold:
            reference = current
        else:
            assert current == reference, args
    return reference


def check_pipeline(world, unit):
    work = world.scope / 'pipeline'
    work.mkdir()
    subprocess.run([unit, work], cwd=work, check=True, timeout=120)
    for name, status in (('initial', 42), ('edited', 47), ('restored', 42)):
        execute(work / name, status)

    source = work / 'pipeline-caller.c'
    source.write_text('#define STORED 33\n' + CALLER)
    (work / 'provider.cpp').write_text(PROVIDER)
    subprocess.run([unit, source, work / 'caller.o'], cwd=work, check=True, timeout=120)
    mixed = work / 'mixed'
    driver_image(world, work, 'spec', ['caller.o', 'provider.cpp'], mixed)
    execute(mixed, 42)


def check_header_root(world, pid):
    # N3096 §§6.4.1 and 6.5.15. Use one path and unchanged bytes when switching
    # language. The three C identifiers are C++ keywords or alternative tokens.
    source = Path(__file__).resolve().parents[1] / 'own/c23/first-native/cxx-keywords-as-identifiers.run.c'
    original = source.read_bytes()
    work = world.scope / 'header-root'
    work.mkdir()
    root = work / 'input.h'
    output = work / 'choice'
    inputs = ['-x', 'c', '-std=c23', root.name]
    root.write_bytes(original)
    for profile in ('spec', 'gcc', 'clang'):
        def reject(language, standard, location):
            args = [TARGET, '-nostdinc', f'-fcompat={profile}', '-x', language,
                    f'-std={standard}', root.name, '-o', output.name]
            output.unlink(missing_ok=True)
            cold, resident = (world.cxx(args, work, env) for env in (world.cold, world.daemon))
            assert cold == resident and cold[:2] == (1, b'') and location in cold[2], (args, cold, resident)
            assert not output.exists(), args

        first = driver_image(world, work, profile, inputs, output)
        execute(output, 0)
        reject('c++', 'c++26', b'input.h:1:')
        assert driver_image(world, work, profile, inputs, output) == first, profile
        root.write_bytes(original.replace(b'== 7', b'== 8'))
        assert driver_image(world, work, profile, inputs, output) != first, profile
        execute(output, 1)
        root.write_bytes(original.replace(b': 1;', b': missing;'))
        reject('c', 'c23', b'input.h:7:')
        root.write_bytes(original)
        assert driver_image(world, work, profile, inputs, output) == first, profile
        execute(output, 0)
        world.same_daemon(f'C23 header root in {profile}', pid)


def check_array_conditional(world, pid):
    # N3096 §§6.5.15, 6.7.3 (#4338). Only the Clang profile falls back to
    # plain void *. Changing the formal to void * distinguishes that result
    # from a pointer to a const row, even with the warning disabled.
    work = world.scope
    source = work / 'array-choice.c'
    output = work / 'array-choice'
    text = """static int take(const void *p, const void *expected) { return p != expected; }
static int check(int left) {
    int a[2] = {};
    const int b[2] = {};
    return take(left ? &a : &b, &a);
}
int main(void) { return check(1) || !check(0); }
"""
    call = text.splitlines()[4]
    question = call.index('?') + 1
    argument = call.index('left') + 1

    def compare(profile, severity, *flags, loss=False):
        args = [TARGET, '-nostdinc', '-std=c23', f'-fcompat={profile}', *flags, source.name]
        for link in (False, True):
            command = args + (['-o', output.name] if link else ['-fsyntax-only'])
            results = []
            for env in (world.cold, world.daemon):
                output.unlink(missing_ok=True)
                rc, out, err = world.cxx(command, work, env)
                assert rc == (severity == 'error') and not out, (command, rc, out, err)
                if link and not rc:
                    execute(output, 0)
                else:
                    assert not output.exists(), command
                results.append((err, output.read_bytes() if output.exists() else None))
            assert results[0] == results[1], (command, results[0][0], results[1][0])
            if severity is None:
                assert not err, (command, err)
                continue
            site = f'{source.name}:5:{argument if loss else question}: {severity}:'.encode()
            primary = [line for line in err.splitlines() if b': warning:' in line or b': error:' in line]
            assert len(primary) == 1 and site in primary[0], (command, err)
            if not loss:
                assert b'pointer type mismatch' in primary[0], (command, err)

    source.write_text(text)
    compare('spec', None)
    compare('clang', 'warning')
    compare('clang', 'error', '-pedantic-errors')
    compare('clang', 'error', '-Werror')
    compare('clang', None, '-Werror', '-Wno-pointer-type-mismatch')
    compare('clang', 'warning', '-pedantic-errors', '-Wno-error=pointer-type-mismatch')
    compare('gcc', None)
    compare('clang', 'warning')
    compare('spec', None)
    source.write_text(text.replace('take(const void *p', 'take(void *p'))
    compare('clang', None, '-Wno-pointer-type-mismatch')
    compare('spec', 'error', '-pedantic-errors', loss=True)
    compare('gcc', 'error', '-pedantic-errors', loss=True)
    compare('clang', 'warning')
    world.same_daemon('C23 array conditional', pid)


def check_driver(world, pid):
    for profile in ('spec', 'gcc', 'clang'):
        work = world.scope / profile
        work.mkdir()
        (work / 'main.c').write_text(PURE)
        (work / 'operators.c').write_text(OPERATORS)
        (work / 'loop.c').write_text(LOOP)
        (work / 'caller.c').write_text('#include "values.h"\n' + CALLER)
        (work / 'provider.cpp').write_text(PROVIDER)
        header = work / 'values.h'

        def edit(threshold, stored, broken=False):
            replacement = header.with_suffix('.incoming')
            replacement.write_text(f'#define THRESHOLD {threshold}\n#define STORED {stored}\n' +
                                   ('#error native C header edit\n' if broken else ''))
            replacement.replace(header)

        # The homogeneous C command uses an explicit standard. The mixed command
        # selects its standard per operand, including in the peer profiles.
        cases = ((['-std=c23', 'main.c'], work / 'pure', 42, 8),
                 (['-std=c23', 'operators.c'], work / 'operators', 10, 14),
                 (['-std=c23', 'loop.c'], work / 'loop', 43, 47),
                 (['caller.c', 'provider.cpp'], work / 'mixed', 42, 51))
        edit(3, 33)
        originals = []
        for inputs, output, initial, _ in cases:
            originals.append(driver_image(world, work, profile, inputs, output))
            execute(output, initial)

        edit(9, 42)
        changed = []
        for (inputs, output, _, updated), original in zip(cases, originals):
            image = driver_image(world, work, profile, inputs, output)
            assert image != original, (profile, output)
            changed.append(image)
            execute(output, updated)

        edit(9, 42, broken=True)
        for (inputs, output, _, updated), image in zip(cases, changed):
            args = [TARGET, f'-fcompat={profile}', '-nostdinc', *inputs, '-o', output.name]
            cold, resident = (world.cxx(args, work, env) for env in (world.cold, world.daemon))
            assert cold == resident and cold[:2] == (1, b'') and b'values.h:3:' in cold[2] and \
                b'native C header edit' in cold[2], (args, cold, resident)
            assert output.read_bytes() == image, args
            execute(output, updated)

        edit(3, 33)
        for (inputs, output, initial, _), original in zip(cases, originals):
            assert driver_image(world, work, profile, inputs, output) == original, (profile, output)
            execute(output, initial)
        world.same_daemon(f'C23 native activation in {profile}', pid)


if __name__ == '__main__':
    world = Env(os.path.abspath(sys.argv[1]))
    try:
        check_pipeline(world, os.path.abspath(sys.argv[2]))
        pid = world.pid()
        check_driver(world, pid)
        check_header_root(world, pid)
        check_array_conditional(world, pid)
    finally:
        world.close()
    sys.exit(bool(failures))
