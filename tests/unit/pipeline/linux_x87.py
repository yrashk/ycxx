"""Exchange x87 long double values with native System V AMD64 objects (#645)."""

import os
from pathlib import Path
import shutil
import sys
import tempfile

from linux_compile import run


def main():
    ycxx, host_cxx = sys.argv[1:]
    sources = Path(__file__).resolve().parent / 'linux_x87'
    target = '--target=x86_64-pc-linux-gnu'
    with tempfile.TemporaryDirectory(prefix='ycxx-x87-') as temp, \
            tempfile.TemporaryDirectory(prefix='yd-') as runtime:
        scope = Path(temp)
        (scope / '.ycxx').touch()
        for source in sources.iterdir():
            shutil.copyfile(source, scope / source.name)
        base = {k: v for k, v in os.environ.items() if k not in ('YCXX_NO_DAEMON', 'YCXX_DAEMON', 'YCXX_ROOT')}
        base.update(LC_ALL='C', YCXX_RUNTIME_DIR=runtime, YCXX_THREADS='2')
        cold = dict(base, YCXX_NO_DAEMON='1')
        daemon = dict(base, YCXX_DAEMON='require')
        try:
            for i, opt in enumerate(('-O0', '-fycxx-optimize=heuristic', '-fycxx-optimize=solver')):
                run([ycxx, 'cxx', target, opt, '-c', 'provider.cpp', '-o', f'provider{i}.o'], scope, cold)
                run([ycxx, 'cxx', target, opt, '-c', 'provider.cpp', '-o', f'warm{i}.o'], scope, daemon)
                assert (scope / f'warm{i}.o').read_bytes() == (scope / f'provider{i}.o').read_bytes()
                for host_opt in ('-O0', '-O2'):
                    run([host_cxx, '-std=c++26', host_opt, '-fno-lto', 'consumer.cpp', f'provider{i}.o',
                         '-o', 'mixed'], scope, cold)
                    run(['./mixed'], scope, cold)
        finally:
            run([ycxx, 'ctl', 'shutdown'], scope, base)

        # A long double through an ellipsis (#1909), and a class holding one (#196), still diagnose.
        cases = (
            ('extern "C" int printf(const char*, ...);\nint f(long double x) { return printf("%Lf", x); }',
             'x87 long double ellipsis arguments are unsupported'),
            ('extern "C" int printf(const char*, ...);\nstruct S { long double x; };\n'
             'int f(S s) { return printf("", s); }',
             'only double, 32- and 64-bit integer, and pointer ellipsis arguments are supported'),
        )
        for source, error in cases:
            (scope / 'unsupported.cpp').write_text(source + '\n')
            run([ycxx, 'cxx', target, '-fsyntax-only', 'unsupported.cpp'], scope, cold)
            run([ycxx, 'cxx', target, '-c', 'unsupported.cpp'], scope, cold, error=error)
            assert not (scope / 'unsupported.o').exists()


if __name__ == '__main__':
    main()
