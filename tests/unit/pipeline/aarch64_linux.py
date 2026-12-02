"""AArch64 Linux executables (#1991): build programs with `--target=aarch64-unknown-linux-gnu`,
check the image, and run them, natively on an arm64 Linux host or under an emulator. Freestanding
static ones (`-nostdlib`) always; hosted ones, dynamically linked against glibc and libycxx's
runtime, when ycxx has that runtime beside it and the target's glibc is the host's or a sysroot's.
With a GCC for the target, exchange calls with its objects and link both ways: ycxx links GCC's
objects, and GCC links ycxx's (DECISIONS §5.4).

    aarch64_linux.py YCXX SOURCES [--emulator EXE] [--peer CXX] [--sysroot DIR]
"""

import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

TARGET = '--target=aarch64-unknown-linux-gnu'
# Each program's exit status when it passes; any other names the failed check.
PROGRAMS = {'exit42': 42, 'calls': 0, 'data': 0, 'arguments': 0, 'variadic': 0, 'initializers': 0, 'floating': 0,
            'destructors': 0}


def run(args, cwd, env, status=0, error=None):
    result = subprocess.run([str(a) for a in args], cwd=cwd, env=env, capture_output=True, text=True, timeout=120)
    if result.returncode != status or (error is not None and error not in result.stderr):
        raise AssertionError(f'{args} exited {result.returncode}, expected {status}'
                             f'{"" if error is None else f" with {error!r}"}\n{result.stdout}{result.stderr}')
    return result


def check_image(path):
    """An ET_EXEC for EM_AARCH64 whose load segments are aligned to 64 KiB pages and do not share
    one, so that it loads on 4, 16 and 64 KiB page kernels."""
    data = path.read_bytes()
    assert data[:6] == b'\x7fELF\x02\x01', f'{path}: not a little-endian ELF64 file'
    kind, machine = struct.unpack_from('<HH', data, 16)
    assert (kind, machine) == (2, 183), f'{path}: e_type {kind}, e_machine {machine}'
    phoff, = struct.unpack_from('<Q', data, 32)
    phentsize, phnum = struct.unpack_from('<HH', data, 54)
    previous_end = 0
    for i in range(phnum):
        p_type, _, offset, vaddr, _, filesz, memsz, align = struct.unpack_from('<IIQQQQQQ', data, phoff + i * phentsize)
        if p_type != 1:
            continue
        assert align == 0x10000 and offset % align == vaddr % align, f'{path}: segment {i} alignment'
        assert vaddr // align > previous_end // align or previous_end == 0, f'{path}: segment {i} shares a 64 KiB page'
        assert filesz <= memsz and offset + filesz <= len(data), f'{path}: segment {i} size'
        previous_end = vaddr + memsz - 1


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('ycxx')
    parser.add_argument('sources', type=Path)
    parser.add_argument('--emulator', default='')
    parser.add_argument('--peer', default='')
    parser.add_argument('--sysroot', default='')
    options = parser.parse_args()
    emulator = [options.emulator] if options.emulator else []
    # A hosted program's loader and C library are the sysroot's.
    hosted_emulator = [*emulator, '-L', options.sysroot] if emulator and options.sysroot else emulator
    runtime = Path(options.ycxx).resolve().parent.parent / 'lib/ycxx/aarch64-unknown-linux-gnu'
    hosted = runtime.is_dir() and (not emulator or options.sysroot)
    env = {key: value for key, value in os.environ.items() if key not in ('YCXX_DAEMON', 'YCXX_ROOT')}
    env.update(LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='2')

    with tempfile.TemporaryDirectory(prefix='ycxx-aarch64-linux-') as temporary:
        scope = Path(temporary)
        for source in options.sources.iterdir():
            (scope / source.name).write_bytes(source.read_bytes())
        ycxx = [options.ycxx, 'cxx', TARGET, '-std=c++26']

        def execute(program, status, stdout=None, through=emulator):
            result = subprocess.run([*through, f'./{program}'], cwd=scope, env=env, capture_output=True, timeout=60)
            assert result.returncode == status, f'{program} exited {result.returncode}, expected {status}'
            assert stdout is None or result.stdout == stdout, f'{program} printed {result.stdout!r}, expected {stdout!r}'

        if hosted:
            print('Checking hosted executables', flush=True)
            sysroot = [f'--sysroot={options.sysroot}'] if options.sysroot else []
            run([*ycxx, *sysroot, 'hosted.cpp', '-o', 'hosted'], scope, env)
            execute('hosted', 0, b'hello 5\ngoodbye\n', hosted_emulator)
            # libycxx's iostreams and printf with a binary128 long double.
            run([*ycxx, *sysroot, 'print.cpp', '-o', 'print'], scope, env)
            execute('print', 0, b'hello 42 2.5\n7.5000 0.0025\n', hosted_emulator)
        else:
            print('No libycxx runtime for aarch64-unknown-linux-gnu beside ycxx, or no sysroot for the emulator: '
                  'the hosted checks are skipped', flush=True)

        for program, status in PROGRAMS.items():
            run([*ycxx, '-nostdlib', f'{program}.cpp', '-o', program], scope, env)
            check_image(scope / program)
            execute(program, status)
            # Through a relocatable ELF object, which the linker reads back.
            run([*ycxx, '-c', f'{program}.cpp', '-o', f'{program}.o'], scope, env)
            run([*ycxx, '-nostdlib', f'{program}.o', '-o', f'{program}-from-object'], scope, env)
            execute(f'{program}-from-object', status)

        # The initializer table can end exactly where the next segment's file bytes start: its end
        # symbol is in the read-only segment, whatever the data segment's address. A string literal
        # of each length here moves the end through every 8-byte step around a 4 KiB boundary.
        for length in range(4056, 4120):
            (scope / 'boundary.cpp').write_text(
                'int calls;\nint compute() { return ++calls; }\nint initialized = compute();\n'
                'int mutable_global = 5;\n'
                f'int main() {{ const char* text = "{"a" * length}"; return initialized - 1 + (text[0] != 97); }}\n')
            run([*ycxx, '-nostdlib', 'boundary.cpp', '-o', 'boundary'], scope, env)
            execute('boundary', 0)

        # A checked link: the policy checks read this target's semantic world and ELF objects.
        run([*ycxx, '-nostdlib', '-fcheck-policies', 'exit42.cpp', '-o', 'checked'], scope, env)
        execute('checked', 42)
        run([*ycxx, '-fcheck-policies', '-c', 'exit42.cpp', '-o', 'checked.o'], scope, env)
        run([*ycxx, '-nostdlib', '-fcheck-policies', 'checked.o', '-o', 'checked-from-object'], scope, env)
        execute('checked-from-object', 42)

        # What this slice does not do is refused, not miscompiled.
        run([*ycxx, '-nostdlib', '-shared', '-fPIC', 'exit42.cpp', '-o', 'shared.so'], scope, env, status=1,
            error="'-shared' requires")
        run([*ycxx, '-nostdlib', 'refused.cpp', '-o', 'refused'], scope, env, status=1,
            error='namespace-scope destruction is not supported on AArch64 Linux')

        if not options.peer:
            print('No GCC for aarch64-linux-gnu: the mixed-object checks are skipped', flush=True)
            return
        peer = [options.peer, '-std=c++20', '-fno-exceptions', '-fno-rtti', '-ffreestanding']
        run([*ycxx, '-c', 'mixed.cpp', '-o', 'mixed.o'], scope, env)
        for level in ('-O0', '-O2'):
            for unwind in ('-fno-asynchronous-unwind-tables', '-fasynchronous-unwind-tables'):
                print(f'Checking mixed objects with {options.peer} {level} {unwind}', flush=True)
                run([*peer, level, unwind, '-c', 'peer.cpp', '-o', 'peer.o'], scope, env)
                run([*ycxx, '-nostdlib', 'mixed.o', 'peer.o', '-o', 'mixed-ycxx'], scope, env)
                execute('mixed-ycxx', 0)
                run([options.peer, '-static', 'mixed.o', 'peer.o', '-o', 'mixed-gcc'], scope, env)
                execute('mixed-gcc', 0)
        # GCC's -O2 puts main and initializers in .text.startup.
        run([options.peer, '-std=c++20', '-fno-exceptions', '-fno-rtti', '-fno-asynchronous-unwind-tables', '-O2', '-c',
             'peer_main.cpp', '-o', 'peer_main.o'], scope, env)
        run([*ycxx, '-c', 'value.cpp', '-o', 'value.o'], scope, env)
        run([*ycxx, '-nostdlib', 'value.o', 'peer_main.o', '-o', 'peer-main'], scope, env)
        execute('peer-main', 0)
        if hosted:
            # A hosted link with a GCC object that calls the C library.
            run([options.peer, '-std=c++20', '-O2', '-c', 'hosted_peer.cpp', '-o', 'hosted_peer.o'], scope, env)
            run([*ycxx, *sysroot, 'hosted_mixed.cpp', 'hosted_peer.o', '-o', 'hosted-mixed'], scope, env)
            execute('hosted-mixed', 0, b'peer 3\n', hosted_emulator)
            # binary128 long double: its runtime routines, and calls with GCC's code both ways,
            # linked by ycxx and by GCC.
            for level in ('-O0', '-O2'):
                run([options.peer, '-std=c++20', level, '-c', 'binary128_peer.cpp', '-o', 'binary128_peer.o'], scope, env)
                run([*ycxx, *sysroot, 'binary128.cpp', 'binary128_peer.o', '-o', 'binary128'], scope, env)
                execute('binary128', 0, through=hosted_emulator)
            # The C library's data from GCC's position-dependent and position-independent code:
            # COPY relocations, and its addresses in writable and read-only data.
            for model in ('-fno-pie', '-fPIE'):
                run([options.peer, '-std=c++20', '-O2', model, '-c', 'data_peer.cpp', '-o', 'data_peer.o'], scope, env)
                run([*ycxx, *sysroot, 'data_hosted.cpp', 'data_peer.o', '-o', 'data-hosted'], scope, env)
                execute('data-hosted', 0, b'data ok\n', hosted_emulator)
            # GCC's thread-locals with 32- and 64-byte alignment: the offsets ycxx's link gives them are
            # those GCC's link of the same objects gives.
            run([options.peer, '-std=c++20', '-O2', '-fno-pie', '-c', 'tls_peer.cpp', '-o', 'tls_peer.o'], scope, env)
            run([*ycxx, *sysroot, '-c', 'tls.cpp', '-o', 'tls.o'], scope, env)
            run([*ycxx, *sysroot, 'tls.o', 'tls_peer.o', '-o', 'tls'], scope, env)
            run([options.peer, *sysroot, 'tls.o', 'tls_peer.o', '-o', 'tls-gcc'], scope, env)
            offsets = subprocess.run([*hosted_emulator, './tls-gcc'], cwd=scope, env=env, capture_output=True, timeout=60)
            assert offsets.returncode == 0 and offsets.stdout.startswith(b'0 '), f'GCC printed {offsets.stdout!r}'
            execute('tls', 0, offsets.stdout, hosted_emulator)
            # A 12-bit TLS offset that does not fit is refused, as GCC's linker refuses it.
            run([options.peer, '-std=c++20', '-fno-pie', '-c', 'tls_range_peer_big.cpp', '-o', 'tls_big.o'], scope, env)
            run([options.peer, '-std=c++20', '-fno-pie', '-mtls-size=12', '-c', 'tls_range_peer_after.cpp',
                 '-o', 'tls_after.o'], scope, env)
            run([*ycxx, *sysroot, 'tls_range.cpp', 'tls_big.o', 'tls_after.o', '-o', 'tls-range'], scope, env,
                status=1, error='does not fit its field')
            run([*ycxx, *sysroot, '-c', 'binary128.cpp', '-o', 'binary128.o'], scope, env)
            run([options.peer, '-static', 'binary128.o', 'binary128_peer.o', '-o', 'binary128-gcc'], scope, env)
            execute('binary128-gcc', 0)
        # GCC's linker applies the relocations of ycxx's objects too.
        for program, status in PROGRAMS.items():
            run([options.peer, '-static', f'{program}.o', '-o', f'{program}-gcc'], scope, env)
            execute(f'{program}-gcc', status)


if __name__ == '__main__':
    main()
