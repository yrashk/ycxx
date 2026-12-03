"""Guarded dynamic initialization of variables with vague linkage on arm64 Mach-O (#368).

The Darwin counterpart of linux_inline_dynamic_init.py, over the same fixture: each variable and
its `_ZGV` guard is a weak definition in both units, and the program checks one initialization and
one object for each, linked by ycxx's linker and the system linker in either object order, also
with the host compiler's objects for either unit. Two units defining `inline std::string text =
make();` initialize it once; Linux waits on #400 to destroy it.

    darwin_inline_dynamic_init.py YCXX HOST_CXX NM
"""

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from linux_inline_dynamic_init import SYMBOLS  # noqa: E402


def main():
    ycxx, host_cxx, nm = sys.argv[1:]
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
            bindings = {}
            for line in run(nm, '-m', obj).splitlines():
                m = re.match(r'^(?:[0-9a-f]+)?\s*\(([^)]*)\)\s+((?:weak )?(?:private )?(?:non-)?external)'
                             r'(?: \[[^]]*\])?\s+(\S+)', line)
                if m:
                    bindings[m[3]] = (m[2], m[1] != 'undefined')
            for name in SYMBOLS:
                assert bindings.get('_' + name) == ('weak external', True), (obj, name, bindings.get('_' + name))

        for unit in ('main', 'peer'):
            run(ycxx, 'cxx', '-std=c++26', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}.o')
            check_symbols(f'{unit}.o')
            run(host_cxx, '-std=c++26', '-O0', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}-host.o')

        for objects in (('main.o', 'peer.o'), ('main.o', 'peer-host.o'), ('main-host.o', 'peer.o')):
            for order in (objects, objects[::-1]):
                run(ycxx, 'cxx', *order, '-o', 'program')
                run('./program')
                run(host_cxx, *order, '-o', 'host-program')
                run('./host-program')

        for unit in ('string-a', 'string-b'):
            run(ycxx, 'cxx', '-std=c++26', '-c', fixture / f'{unit}.cpp', '-o', f'{unit}.o')
        for order in (('string-a.o', 'string-b.o'), ('string-b.o', 'string-a.o')):
            run(ycxx, 'cxx', *order, '-o', 'string-program')
            run('./string-program')


if __name__ == '__main__':
    main()
