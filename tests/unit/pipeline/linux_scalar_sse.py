"""Exchange scalar SSE calls with native System V AMD64 objects."""

import os
from pathlib import Path
import shutil
import sys
import tempfile

from linux_compile import run


def main():
    ycxx, host_cxx, libycxx_source = sys.argv[1:]
    libycxx = Path(libycxx_source)
    sources = Path(__file__).resolve().parent / 'linux_scalar_sse'
    target = '--target=x86_64-pc-linux-gnu'
    with tempfile.TemporaryDirectory(prefix='ycxx-sse-') as temp, \
            tempfile.TemporaryDirectory(prefix='yd-') as runtime:
        scope = Path(temp)
        (scope / '.ycxx').touch()
        for source in sources.iterdir():
            shutil.copyfile(source, scope / source.name)
        base = {k: v for k, v in os.environ.items() if k not in ('YCXX_NO_DAEMON', 'YCXX_DAEMON', 'YCXX_ROOT')}
        base.update(LC_ALL='C', YCXX_RUNTIME_DIR=runtime, YCXX_THREADS='2')
        cold = dict(base, YCXX_NO_DAEMON='1')
        daemon = dict(base, YCXX_DAEMON='require')

        def compile(*args, env=cold, error=None):
            return run([ycxx, 'cxx', target, *args], scope, env, error)

        try:
            for fixture in ('scalar-sse', 'record-sse'):
                for role in ('caller', 'provider'):
                    source = f'{fixture}-{role}.cpp'
                    compile('-c', source, '-o', f'ycxx-{role}.o')
                    compile('-c', source, '-o', f'warm-{role}.o', env=daemon)
                    assert (scope / f'warm-{role}.o').read_bytes() == (scope / f'ycxx-{role}.o').read_bytes()
                for opt in ('-O0', '-O2'):
                    for role in ('host', 'caller', 'provider'):
                        run([host_cxx, '-std=c++26', '-pedantic-errors', opt, '-fno-lto', '-c',
                             f'{fixture}-{role}.cpp', '-o', f'native-{role}.o'], scope, cold)
                    for caller, provider in (('ycxx', 'native'), ('native', 'ycxx'), ('warm', 'warm')):
                        run([host_cxx, 'native-host.o', f'{caller}-caller.o', f'{provider}-provider.o',
                             '-o', 'mixed'], scope, cold)
                        run(['./mixed'], scope, cold)

            for fixture in ('arithmetic', 'comparisons', 'mixed-comparisons', 'conversions', 'indirect'):
                source = f'{fixture}-provider.cpp'
                compile('-c', source, '-o', f'{fixture}.o')
                compile('-c', source, '-o', f'{fixture}-warm.o', env=daemon)
                assert (scope / f'{fixture}-warm.o').read_bytes() == (scope / f'{fixture}.o').read_bytes()
            for opt in ('-O0', '-O2'):
                host = [host_cxx, '-std=c++26', '-pedantic-errors', opt, '-fno-fast-math', '-fno-lto']
                run([*host, 'arithmetic-consumer.cpp', 'arithmetic.o', '-o', 'mixed-arithmetic'], scope, cold)
                run(['./mixed-arithmetic'], scope, cold)
                run([*host, '-Dmain=fp_same_width_main', '-c', 'comparisons-consumer.cpp',
                     '-o', 'comparisons-consumer.o'], scope, cold)
                run([*host, 'mixed-comparisons-consumer.cpp', 'comparisons-consumer.o',
                     'comparisons.o', 'mixed-comparisons.o', '-o', 'mixed-comparisons'], scope, cold)
                run(['./mixed-comparisons'], scope, cold)
                # The consumer converts under each MXCSR rounding direction.
                run([*host, '-frounding-math', 'conversions-consumer.cpp', 'conversions.o', '-o', 'mixed-conversions'],
                    scope, cold)
                run(['./mixed-conversions'], scope, cold)
                run([*host, 'indirect-consumer.cpp', 'indirect.o', '-o', 'mixed-indirect'], scope, cold)
                run(['./mixed-indirect'], scope, cold)

            for fixture in ('variadic-caller', 'variadic-al-caller'):
                compile('-c', f'{fixture}.cpp', '-o', f'{fixture}.o')
                compile('-c', f'{fixture}.cpp', '-o', f'{fixture}-warm.o', env=daemon)
                assert (scope / f'{fixture}.o').read_bytes() == (scope / f'{fixture}-warm.o').read_bytes()
            for opt in ('-O0', '-O2'):
                run([host_cxx, '-std=c++26', '-pedantic-errors', opt, '-fno-lto',
                     'variadic-consumer.cpp', 'variadic-caller.o', '-o', 'mixed-variadic'], scope, cold)
                run(['./mixed-variadic'], scope, cold)
            run([host_cxx, 'variadic-al-observer.S', 'variadic-al-caller.o', '-o', 'observe-al'], scope, cold)
            run(['./observe-al'], scope, cold)
            run(['./observe-al', 'argument'], scope, cold)

            (scope / 'printf.cpp').write_text('extern "C" int printf(const char*, ...);\n'
                                              'int main() { float f = 1.5f; printf("%f\\n", f); }\n')
            compile('-c', 'printf.cpp')
            run([host_cxx, 'printf.o', '-o', 'printf-float'], scope, cold)
            assert run(['./printf-float'], scope, cold) == '1.500000\n'

            includes = ('-isystem', libycxx / 'include')
            compile(*includes, '-c', libycxx / 'src/runtime/linkage/static.cpp', '-o', 'linkage.o')
            for mode, env in (('cold', cold), ('warm', daemon)):
                compile(*includes, '-nostdlib', 'freestanding.cpp', 'linkage.o', '-o', mode, env=env)
                run([f'./{mode}'], scope, cold)
            assert (scope / 'warm').read_bytes() == (scope / 'cold').read_bytes()
        finally:
            run([ycxx, 'ctl', 'shutdown'], scope, base)

        # A trivial copy ([class.copy.ctor]/11), in a nested record: one INTEGER eightbyte (#642).
        nested_record = ('struct Leaf { volatile int value; };\n'
                         'struct Wrapper { Leaf leaf; Wrapper(const Wrapper&) = default; };\n')
        for source in (nested_record + 'double f(Wrapper, double value) { return value; }',
                       nested_record + 'Wrapper f(double) { for (;;) {} }'):
            (scope / 'nested.cpp').write_text(source + '\n')
            compile('-c', 'nested.cpp')
            assert (scope / 'nested.o').exists()
            (scope / 'nested.o').unlink()
        # A record holding an x87 value stays unclassified (#1910).
        (scope / 'unsupported.cpp').write_text('struct X { long double v; };\ndouble f(X, double d) { return d; }\n')
        compile('-fsyntax-only', 'unsupported.cpp')
        compile('-c', 'unsupported.cpp', error='unsupported aggregate parameter layout')
        assert not (scope / 'unsupported.o').exists()


if __name__ == '__main__':
    main()
