"""Compile and run the GNU atomic witnesses on Linux x86-64: a 32-bit one called from a separate
unit, and the own run tests for each width (#1293), which the own suite runs only on Darwin until
#646."""

import os
from pathlib import Path
import sys
import tempfile

from linux_compile import run


def main():
    ycxx, *run_tests = sys.argv[1:]
    fixture = Path(__file__).resolve().with_suffix('') / 'atomic32-status.cpp'
    compiler = [ycxx, 'cxx', '--no-daemon', '--target=x86_64-pc-linux-gnu',
                '-std=c++26', '-fcompat=spec']
    env = dict(os.environ, LC_ALL='C')
    with tempfile.TemporaryDirectory(prefix='ycxx-gnu-atomics-') as temp:
        scope = Path(temp)
        (scope / 'main.cpp').write_text(
            'extern "C" int atomic32_status();\n'
            'int main() { return atomic32_status(); }\n')
        run([*compiler, '-nostdlib', fixture, 'main.cpp', '-o', 'program'], scope, env)
        run(['./program'], scope, env)
        for source in run_tests:
            program = Path(source).name.removesuffix('.run.cpp')
            run([*compiler, '-nostdlib', source, '-o', program], scope, env)
            run([f'./{program}'], scope, env)


if __name__ == '__main__':
    main()
