"""Namespace-scope destruction and block-scope static guards in x86-64 Linux executables (#400,
#655).

ycxx always registers a destructor with `__cxa_atexit(destructor, object, &__dso_handle)`, as GCC
and Clang do. A hosted link takes them from glibc and its own `__dso_handle`. A freestanding one
(`-nostdlib`) gets them from the startup ycxx generates, which also defines the Itanium guard
functions and runs the registrations, the last first, once main returns. The startup defines
only the names the objects reference and do not define themselves. GCC's and Clang's objects link
freestanding the same way. The AArch64 startup runs the same program in unit.aarch64_linux.
A freestanding link has no unwinder, so its code builds without exceptions, as GCC's and Clang's
does: with them, a static's initializer that may throw has a landing pad, which calls
`__cxa_guard_abort` and resumes with `_Unwind_Resume` (#1932).

    linux_exit_runtime.py YCXX HOST_CXX
"""

import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from linux_peer_derived_default_construction import native_compilers  # noqa: E402

TARGET = '--target=x86_64-pc-linux-gnu'
# Each program's exit status: order.cpp's last destructor traps once all ran in order.
PROGRAMS = {'order': -signal.SIGILL, 'guard': 0}


def main():
    ycxx, host_cxx = sys.argv[1:]
    fixture = Path(__file__).resolve().with_suffix('')
    env = {key: value for key, value in os.environ.items() if key not in ('YCXX_DAEMON', 'YCXX_ROOT')}
    env.update(LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='2')
    with tempfile.TemporaryDirectory(prefix='ycxx-exit-runtime-') as temp:
        def run(*args, status=0):
            result = subprocess.run([str(a) for a in args], cwd=temp, env=env, capture_output=True, text=True,
                                    timeout=120)
            if result.returncode != status:
                raise AssertionError(f'{args} exited {result.returncode}, expected {status}\n'
                                     f'{result.stdout}{result.stderr}')
            return result.stdout

        for program, status in PROGRAMS.items():
            source = fixture / f'{program}.cpp'
            run(ycxx, 'cxx', TARGET, '-fno-exceptions', '-nostdlib', source, '-o', f'{program}-free')
            run(f'./{program}-free', status=status)
            run(ycxx, 'cxx', TARGET, '-fno-exceptions', '-c', source, '-o', f'{program}-free.o')
            run(ycxx, 'cxx', TARGET, '-nostdlib', f'{program}-free.o', '-o', f'{program}-free-object')
            run(f'./{program}-free-object', status=status)
            run(ycxx, 'cxx', TARGET, '-c', source, '-o', f'{program}.o')
            # Hosted: glibc registers and runs the destructors, libycxx guards.
            run(ycxx, 'cxx', TARGET, source, '-o', f'{program}-hosted')
            run(f'./{program}-hosted', status=status)
            run(host_cxx, '-no-pie', f'{program}.o', '-o', f'{program}-host-linked')
            run(f'./{program}-host-linked', status=status)
            # GCC's and Clang's objects reference the same names, and link freestanding. The flags
            # leave out what ycxx's static linker does not read: CET properties, unwind tables of
            # COMDAT code, absolute 32-bit relocations and Clang's address-significance table.
            for n, compiler in enumerate(native_compilers(host_cxx, Path(temp), env)):
                native = f'{program}-native{n}'
                is_clang = 'clang' in Path(compiler).name
                if is_clang and int(run(compiler, '-dumpversion').split('.')[0]) < 23:
                    print(f'{compiler}: older than the Clang 23 oracle, whose objects ycxx reads; skipped')
                    continue  # Clang 18's objects carry an empty `.linker-options` (#489)
                clang = ['-fno-addrsig'] if is_clang else []
                run(compiler, '-std=c++20', '-O0', '-fpie', '-fno-exceptions', '-fno-asynchronous-unwind-tables',
                    '-fno-stack-protector', '-fcf-protection=none', *clang, '-c', source, '-o', f'{native}.o')
                run(ycxx, 'cxx', TARGET, '-nostdlib', f'{native}.o', '-o', native)
                run(f'./{native}', status=status)

        # A program's own `__cxa_atexit` stays; the startup adds `__dso_handle` alone.
        run(ycxx, 'cxx', TARGET, '-nostdlib', fixture / 'own_atexit.cpp', '-o', 'own-atexit')
        run('./own-atexit', status=7)


if __name__ == '__main__':
    main()
