"""Definitions with vague linkage across Linux ELF objects (Itanium C++ ABI §5.2, #1928, #2051, #422).

Inline functions and variables, implicit instantiations, a keyless class's table, closures in
inline functions and an inline function's static locals are defined in both units of the
vague-linkage fixture: weak, ELF data each in a COMDAT group of its own, as GCC and Clang emit
them. The program checks one address and one initialization for each, linked by ycxx and by the
host linker in both object orders, and with GCC's objects for either unit. Two units including
<string>, <compare> and <vector> link too. AArch64 objects get the same symbols and groups.

    linux_vague_linkage.py YCXX HOST_CXX READELF
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

# What each unit defines with vague linkage: name → whether it is data, in a group of its own.
VAGUE = {
    '_ZN8Ordering4lessE': True, 'global_less': True, 'shared_counter': True,
    '_ZZ7countedvE1n': True, '_ZGVZ7countedvE1n': True, '_ZZ5plainvE1k': True,
    '_Z4zeroIiE': True, '_ZN3BoxIlE5countE': True, '_ZN3BoxIlE4madeE': True,
    '_Z7countedv': False, '_Z5plainv': False, '_Z7closurev': False, '_ZZ7closurevENKUlvE_clEv': False,
    '_Z4callIZ7closurevEUlvE_EiT_': False, '_Z5twiceIiET_S0_': False, '_Z7squaredi': False,
    '_ZNK7Keyless5valueEv': False,
}


# A freestanding pair for ycxx's static linker (-nostdlib), which selects the groups itself.
FREESTANDING = """struct Ordering { int v; static const Ordering less; };
inline constexpr Ordering Ordering::less{-1};
template <class T> T twice(T x) { return x + x; }
template <class F> int call(F f) { return f(); }
inline int closure() { return call([] { return 4; }); }
"""
UNITS = {
    'free-main.cpp': FREESTANDING + ('const void* peer_address();\nint peer();\n'
                                     'int main() { return peer_address() == &Ordering::less && '
                                     'peer() == twice(3) + closure() + Ordering::less.v ? 0 : 1; }\n'),
    'free-peer.cpp': FREESTANDING + ('const void* peer_address() { return &Ordering::less; }\n'
                                     'int peer() { return twice(3) + closure() + Ordering::less.v; }\n'),
}


def main():
    ycxx, host_cxx, readelf = sys.argv[1:]
    fixture = Path(__file__).resolve().parent / 'vague-linkage'
    env = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    with tempfile.TemporaryDirectory(prefix='ycxx-vague-', dir='.') as temp:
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
            for name, data in VAGUE.items():
                entry = symbols.get(name)
                assert entry and entry[4] == 'WEAK' and entry[6] != 'UND', (obj, name, entry)
                assert (f'[{name}]' in groups) == data, (obj, name, 'COMDAT group' if data else 'no group')
                if data:
                    assert entry[3] == 'OBJECT' and int(entry[2]) > 0, (obj, name, entry)

        for target, suffix in (('x86_64-pc-linux-gnu', ''), ('aarch64-unknown-linux-gnu', '-aarch64')):
            for unit in ('main', 'peer'):
                obj = f'{unit}{suffix}.o'
                run(ycxx, 'cxx', f'--target={target}', '-std=c++26', '-c', fixture / f'{unit}.cpp', '-o', obj)
                check_symbols(obj)

        def link_and_run(*objects):
            for order in (objects, objects[::-1]):
                run(ycxx, 'cxx', *order, '-o', 'program')
                run('./program')
                run(host_cxx, '-no-pie', *order, '-o', 'host-program')
                run('./host-program')

        link_and_run('main.o', 'peer.o')
        for unit in ('main', 'peer'):
            run(host_cxx, '-std=c++26', '-O0', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}-gcc.o')
        for objects in (('main.o', 'peer-gcc.o'), ('main-gcc.o', 'peer.o')):
            link_and_run(*objects)

        for name, text in UNITS.items():
            (Path(temp) / name).write_text(text)
        for target, suffix in (('x86_64-pc-linux-gnu', ''), ('aarch64-unknown-linux-gnu', '-aarch64')):
            for order in (('free-main.cpp', 'free-peer.cpp'), ('free-peer.cpp', 'free-main.cpp')):
                run(ycxx, 'cxx', f'--target={target}', '-std=c++26', '-nostdlib', *order, '-o', f'free{suffix}')
                if not suffix:
                    run('./free')

        for unit in ('std-a', 'std-b'):
            run(ycxx, 'cxx', '-std=c++26', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}.o')
        for order in (('std-a.o', 'std-b.o'), ('std-b.o', 'std-a.o')):
            run(ycxx, 'cxx', *order, '-o', 'std-program')
            run('./std-program')


if __name__ == '__main__':
    main()
