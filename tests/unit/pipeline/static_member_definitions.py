"""Static data members of class templates defined outside the class, across objects (#256).

A specialization's member, and a specialization of its static data member template, have vague
linkage ([temp.static], Itanium C++ ABI §5.2.4): every unit that uses one defines it, weak, under
the oracle's name. Two ycxx units, and a ycxx unit with the oracle's, link to one object in either
order. Darwin reads `nm -m`; Linux x86-64 reads `nm`, whose `W` or `V` is a weak definition.
"""

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HEADER = '''template <class T> struct X { static int n; static const int c; };
template <class T> int X<T>::n = 5;
template <class T> const int X<T>::c = sizeof(T);
struct id { int n = 7; };
template <class C, class O> struct NP { static id i; };
template <class C, class O> id NP<C, O>::i;
template <class C> struct S { template <class T> static int m; };
template <class C> template <class T> int S<C>::m = sizeof(T) + sizeof(C);
'''
UNIT_A = '''#include "h.h"
int bump() { ++X<int>::n; ++NP<char, int>::i.n; ++S<int>::m<char>; return *&X<char>::c; }
'''
UNIT_B = '''#include "h.h"
int bump();
int main() {
  if (bump() != 1) return 1;
  return X<int>::n == 6 && NP<char, int>::i.n == 8 && S<int>::m<char> == 6 && *&X<char>::c == 1 ? 0 : 2;
}
'''
# Clang's and GCC's names for the objects both units define (§5.1.2).
NAMES = ('_ZN1XIiE1nE', '_ZN2NPIciE1iE', '_ZN1SIiE1mIcEE', '_ZN1XIcE1cE')


def main():
    ycxx, host_cxx, nm, os_name = sys.argv[1:]
    linux = os_name == 'linux'
    env = {key: value for key, value in os.environ.items() if key not in ('YCXX_DAEMON', 'YCXX_ROOT')}
    env.update(LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    if linux:
        env['SDKROOT'] = ''
    target = ['--target=x86_64-pc-linux-gnu'] if linux else []
    prefix = '' if linux else '_'

    with tempfile.TemporaryDirectory(prefix='ycxx-static-members-') as temp:
        scope = Path(temp)

        def run(*args):
            result = subprocess.run(args, cwd=scope, env=env, capture_output=True, text=True, timeout=60)
            if result.returncode != 0:
                raise AssertionError(f'{args} exited {result.returncode}\n{result.stdout}{result.stderr}')
            return result.stdout

        def definitions(obj):
            """The symbols `obj` defines, and whether each is weak."""
            found = {}
            if linux:
                for line in run(nm, obj).splitlines():
                    fields = line.split()
                    if len(fields) == 3:
                        found[fields[2]] = fields[1] in 'WV'
            else:
                for line in run(nm, '-m', obj).splitlines():
                    m = re.match(r'^[0-9a-f]+\s+\(([^)]*)\)\s+(weak )?(?:private )?external\s+(\S+)', line)
                    if m and m[1] != 'undefined':
                        found[m[3]] = m[2] is not None
            return found

        (scope / '.ycxx').touch()
        (scope / 'h.h').write_text(HEADER)
        (scope / 'a.cpp').write_text(UNIT_A)
        (scope / 'b.cpp').write_text(UNIT_B)
        for unit in ('a', 'b'):
            run(ycxx, 'cxx', *target, '-std=c++26', '-c', f'{unit}.cpp', '-o', f'{unit}.o')
            table = definitions(f'{unit}.o')
            for name in NAMES:
                assert table.get(prefix + name) is True, (unit, name, table)
            run(host_cxx, '-std=c++20', '-O0', '-c', f'{unit}.cpp', '-o', f'host-{unit}.o')
        # The oracle defines the objects it uses under the same names (it may fold the constant).
        host = definitions('host-a.o')
        for name in NAMES[:3]:
            assert prefix + name in host, (name, host)

        def links(*objects):
            for order in (objects, objects[::-1]):
                if linux:
                    run(host_cxx, '-fno-lto', *order, '-o', 'program')
                else:
                    run(ycxx, 'cxx', *order, '-o', 'program')
                    run('./program')
                    run(host_cxx, *order, '-o', 'program')
                run('./program')

        links('a.o', 'b.o')
        links('a.o', 'host-b.o')
        links('host-a.o', 'b.o')


if __name__ == '__main__':
    main()
