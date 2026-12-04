"""Guarded dynamic initialization of variables with vague linkage on Linux ELF (#368).

Both units of the inline-dynamic-init fixture define inline variables, an inline static data
member, a variable template's specialization and a class template's static data member, all
initialized by code ([basic.start.dynamic]). Each is weak in a COMDAT group of its own, with a weak
`_ZGV` guard in another, as GCC emits them; Clang's objects, which group a variable with its guard
and initializer, mix with them too. The program checks five initializations in all, in declaration
order among the inline variables, and one object each: linked by ycxx (also freestanding) and by
the host linker in both object orders, in every compatibility mode, and with GCC's and Clang's
objects for either unit. Two units defining `inline std::string text = make();` initialize it
once and destroy it once.

    linux_inline_dynamic_init.py YCXX HOST_CXX READELF
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from linux_peer_derived_default_construction import native_compilers  # noqa: E402

# Each variable and its guard: weak data, each in a COMDAT group keyed by its own name.
GUARDED = ('scalar', 'object', '_ZN6Holder6memberE', 'later', '_Z8per_typeIlE', '_ZN3BoxIiE5countE')
SYMBOLS = GUARDED + tuple('_ZGV' + (name[2:] if name.startswith('_Z') else f'{len(name)}{name}') for name in GUARDED)


def main():
    ycxx, host_cxx, readelf = sys.argv[1:]
    fixture = Path(__file__).resolve().parent / 'inline-dynamic-init'
    env = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    with tempfile.TemporaryDirectory(prefix='ycxx-inline-dynamic-', dir='.') as temp:
        def run(*args, status=0):
            result = subprocess.run([str(a) for a in args], cwd=temp, env=env, capture_output=True, text=True,
                                    timeout=120)
            if result.returncode != status:
                raise AssertionError(f'{args} exited {result.returncode}, expected {status}\n'
                                     f'{result.stdout}{result.stderr}')
            return result.stdout

        def check_symbols(obj):
            symbols = {row[-1]: row for line in run(readelf, '-Ws', obj).splitlines()
                       if len(row := line.split()) == 8 and row[0].endswith(':')}
            groups = run(readelf, '-Wg', obj)
            for name in SYMBOLS:
                entry = symbols.get(name)
                assert entry and entry[4] == 'WEAK' and entry[3] == 'OBJECT' and entry[6] != 'UND', (obj, name, entry)
                assert f'[{name}]' in groups, (obj, name, 'COMDAT group')
                if name.startswith('_ZGV'):
                    assert int(entry[2]) == 8, (obj, name, entry)

        def link_and_run(*objects):
            for order in (objects, objects[::-1]):
                run(ycxx, 'cxx', *order, '-o', 'program')
                run('./program')
                run(host_cxx, '-no-pie', *order, '-o', 'host-program')
                run('./host-program')

        for target, suffix in (('x86_64-pc-linux-gnu', ''), ('aarch64-unknown-linux-gnu', '-aarch64')):
            for mode in ('spec', 'gcc', 'clang'):
                for unit in ('main', 'peer'):
                    obj = f'{unit}-{mode}{suffix}.o'
                    run(ycxx, 'cxx', f'--target={target}', f'-fcompat={mode}', '-std=c++26', '-c',
                        fixture / f'{unit}.cpp', '-o', obj)
                    check_symbols(obj)
        for mode in ('spec', 'gcc', 'clang'):
            link_and_run(f'main-{mode}.o', f'peer-{mode}.o')
            # ycxx's static linker selects the groups itself.
            for order in ((f'main-{mode}.o', f'peer-{mode}.o'), (f'peer-{mode}.o', f'main-{mode}.o')):
                run(ycxx, 'cxx', '-nostdlib', *order, '-o', 'free')
                run('./free')

        for n, compiler in enumerate(native_compilers(host_cxx, Path(temp), env)):
            for unit in ('main', 'peer'):
                run(compiler, '-std=c++20', '-O0', '-fno-pie', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}-native{n}.o')
            mode = 'clang' if 'clang' in Path(compiler).name else 'gcc'
            for objects in ((f'main-{mode}.o', f'peer-native{n}.o'), (f'main-native{n}.o', f'peer-{mode}.o')):
                link_and_run(*objects)

        # Two units defining `inline std::string text = make();` (libycxx's string): one object,
        # initialized once and destroyed once at exit (#400), in either object order.
        for mode in ('spec', 'gcc', 'clang'):
            for unit in ('string-a', 'string-b'):
                run(ycxx, 'cxx', f'-fcompat={mode}', '-std=c++26', '-c', fixture / f'{unit}.cpp', '-o',
                    f'{unit}-{mode}.o')
            for order in ((f'string-a-{mode}.o', f'string-b-{mode}.o'), (f'string-b-{mode}.o', f'string-a-{mode}.o')):
                run(ycxx, 'cxx', *order, '-o', 'string-program')
                run('./string-program')


if __name__ == '__main__':
    main()
