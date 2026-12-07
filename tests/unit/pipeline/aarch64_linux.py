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
import signal
import struct
import subprocess
import tempfile

TARGET = '--target=aarch64-unknown-linux-gnu'
# Each program's exit status when it passes; any other names the failed check.
PROGRAMS = {'exit42': 42, 'calls': 0, 'data': 0, 'arguments': 0, 'variadic': 0, 'initializers': 0, 'floating': 0,
            'destructors': 0, 'exit_order': -signal.SIGTRAP, 'exit_guard': 0}
# unit.linux_exit_runtime's programs (#400, #655), run here through the AArch64 startup's
# `__cxa_atexit` and guard functions: exit_order's last destructor traps (BRK) once all ran in order.
SHARED = {'exit_order': 'order.cpp', 'exit_guard': 'guard.cpp'}
# A static link without the C++ runtime has no unwinder for landing pads to resume, so a program
# whose code has them builds without exceptions, as freestanding code does with GCC: a guarded
# static's initializer that may throw has one, which calls `__cxa_guard_abort` (#1932).
WITHOUT_EXCEPTIONS = {'destructors', 'exit_order', 'exit_guard'}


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


def elf_sections(data):
    """A relocatable ELF64 file's sections: (name, type, offset, size, link, info)."""
    shoff, = struct.unpack_from('<Q', data, 40)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 58)
    headers = [struct.unpack_from('<IIQQQQIIQQ', data, shoff + i * shentsize) for i in range(shnum)]
    names = headers[shstrndx]
    name = lambda offset: data[names[4] + offset:data.index(b'\0', names[4] + offset)].decode()
    return [(name(h[0]), h[1], h[4], h[5], h[6], h[7]) for h in headers]


def uleb(data, at):
    value = shift = 0
    while True:
        byte = data[at]
        at += 1
        value |= (byte & 0x7f) << shift
        shift += 7
        if byte < 0x80:
            return value, at


def check_frames(path, undescribed=()):
    """The frames of a ycxx object (#1991): each named symbol in `.text` is an FDE's initial location,
    reached through its PREL32 relocation, except the functions `undescribed` names, which must have
    none (as a predicate, it says which may have none). Where an FDE's LSDA has call-site rows, they cover every BL and BLR in its range: a
    call without a row would terminate an exception the frame should let through."""
    data = path.read_bytes()
    sections = elf_sections(data)
    index = {s[0]: i for i, s in enumerate(sections)}
    text = index['.text']
    code = data[sections[text][2]:sections[text][2] + sections[text][3]]
    symtab = next(s for s in sections if s[1] == 2)
    strtab = sections[symtab[4]]
    symbols = []
    for at in range(symtab[2], symtab[2] + symtab[3], 24):
        name, _, _, shndx, value, _ = struct.unpack_from('<IBBHQQ', data, at)
        symbols.append((data[strtab[2] + name:data.index(b'\0', strtab[2] + name)].decode(), shndx, value))
    functions = {name: value for name, shndx, value in symbols if name and shndx == text}
    starts = set()
    if '.eh_frame' in index:
        frames = index['.eh_frame']
        rela = next(s for s in sections if s[1] == 4 and s[5] == frames)
        relocations = {}
        for at in range(rela[2], rela[2] + rela[3], 24):
            offset, info, addend = struct.unpack_from('<QQq', data, at)
            assert info & 0xffffffff == 261, f'{path}: .eh_frame relocation type {info & 0xffffffff}'  # PREL32
            relocations[offset] = (symbols[info >> 32], addend)
        tables = index.get('.gcc_except_table')
        lsdas = data[sections[tables][2]:sections[tables][2] + sections[tables][3]] if tables else b''
        contents = data[sections[frames][2]:sections[frames][2] + sections[frames][3]]
        handlers = set()  # the CIEs with an LSDA augmentation
        at = 0
        while at < len(contents):
            length, cie = struct.unpack_from('<II', contents, at)
            if cie == 0:
                if contents[at + 9:at + 14] == b'zPLR\0':
                    handlers.add(at)
            else:
                (_, shndx, value), addend = relocations[at + 8]
                assert shndx == text, f'{path}: an FDE outside .text'
                begin = value + addend
                size, = struct.unpack_from('<I', contents, at + 12)
                starts.add(begin)
                if at + 4 - cie in handlers:
                    (_, lsda_section, lsda_value), lsda_addend = relocations[at + 17]
                    assert lsda_section == tables, f'{path}: an LSDA outside .gcc_except_table'
                    lsda = lsda_value + lsda_addend
                    assert lsdas[lsda] == 0xff, f'{path}: LPStart is not omitted'
                    cursor = lsda + 2
                    if lsdas[lsda + 1] != 0xff:
                        _, cursor = uleb(lsdas, cursor)
                    assert lsdas[cursor] == 0x01, f'{path}: call sites are not ULEB128'
                    length_of_sites, cursor = uleb(lsdas, cursor + 1)
                    rows, stop = [], cursor + length_of_sites
                    while cursor < stop:
                        row = []
                        for _ in range(4):
                            field, cursor = uleb(lsdas, cursor)
                            row.append(field)
                        rows.append(row)
                    calls = [offset - begin for offset in range(begin, begin + size, 4)
                             if (code[offset + 3] & 0xfc) == 0x94 or
                             (struct.unpack_from('<I', code, offset)[0] & 0xfffffc1f) == 0xd63f0000]
                    uncovered = [c for c in calls if not any(r[0] <= c < r[0] + r[1] for r in rows)]
                    assert not rows or not uncovered, f'{path}: calls at {uncovered} past {begin:#x} have no call site'
            at += 4 + length
    missing = {name for name, value in functions.items() if value not in starts}
    expected = {name for name in missing if undescribed(name)} if callable(undescribed) else set(undescribed)
    assert functions and missing == expected, f'{path}: functions without an FDE: {sorted(missing)}'


def visibilities(path):
    """A relocatable ELF64 file's named symbols: {name: (st_other's visibility, defined)}."""
    data = path.read_bytes()
    sections = elf_sections(data)
    symtab = next(s for s in sections if s[1] == 2)
    strtab = sections[symtab[4]]
    out = {}
    for at in range(symtab[2], symtab[2] + symtab[3], 24):
        name, _, other, shndx, _, _ = struct.unpack_from('<IBBHQQ', data, at)
        if name:
            out[data[strtab[2] + name:data.index(b'\0', strtab[2] + name)].decode()] = (other & 3, shndx != 0)
    return out


def check_eh_frame_hdr(path):
    """A hosted executable's PT_GNU_EH_FRAME: the LSB `.eh_frame_hdr` with a sorted search table."""
    data = path.read_bytes()
    phoff, = struct.unpack_from('<Q', data, 32)
    phentsize, phnum = struct.unpack_from('<HH', data, 54)
    for i in range(phnum):
        p_type, _, offset, vaddr, _, filesz, _, _ = struct.unpack_from('<IIQQQQQQ', data, phoff + i * phentsize)
        if p_type != 0x6474e550:
            continue
        version, frame, count_encoding, table_encoding = data[offset:offset + 4]
        assert (version, frame, count_encoding, table_encoding) == (1, 0x1b, 0x03, 0x3b), f'{path}: .eh_frame_hdr encodings'
        count, = struct.unpack_from('<I', data, offset + 8)
        table = [struct.unpack_from('<ii', data, offset + 12 + 8 * k) for k in range(count)]
        assert count > 0 and 12 + 8 * count <= filesz and table == sorted(table), f'{path}: .eh_frame_hdr table'
        return
    raise AssertionError(f'{path}: no PT_GNU_EH_FRAME')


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
        shared = Path(__file__).resolve().parent / 'linux_exit_runtime'
        for program, name in SHARED.items():
            (scope / f'{program}.cpp').write_bytes((shared / name).read_bytes())
        # unit.linux_local_unwind's exceptional obligations (#1932), throws (#2162) and class
        # exception objects (#2050), run here with GCC's peer.
        local_unwind = Path(__file__).resolve().parent / 'linux_local_unwind'
        for name in ('obligations.cpp', 'obligations_peer.cpp', 'throws.cpp', 'throws_peer.cpp', 'arrays.cpp',
                     'arrays_peer.cpp', 'class_throws.hpp', 'class_throws.cpp', 'class_throws_peer.cpp'):
            (scope / name).write_bytes((local_unwind / name).read_bytes())
        ycxx = [options.ycxx, 'cxx', TARGET, '-std=c++26']

        def execute(program, status, stdout=None, through=emulator, arguments=(), stderr=None):
            result = subprocess.run([*through, f'./{program}', *arguments], cwd=scope, env=env, capture_output=True,
                                    timeout=60)
            assert result.returncode == status, f'{program} exited {result.returncode}, expected {status}'
            assert stdout is None or result.stdout == stdout, f'{program} printed {result.stdout!r}, expected {stdout!r}'
            assert stderr is None or stderr in result.stderr, f'{program} wrote {result.stderr!r}, expected {stderr!r}'

        # A project build selects the target as for x86-64 Linux: a freestanding static executable.
        project = scope / 'project'
        project.mkdir()
        (project / 'build.ycxx').write_text('cpp.executable "app" {\n    sources = ["main.cc"]\n}\n')
        (project / 'main.cc').write_text('int main() { return 42; }\n')
        try:
            run([options.ycxx, 'build', 'app', TARGET], project, env)
        finally:
            run([options.ycxx, 'ctl', 'shutdown'], project, env)  # the project's resident daemon
        app = project / '.ycxx/targets/aarch64-unknown-linux-gnu/out/app'
        assert struct.unpack_from('<HH', app.read_bytes(), 16) == (2, 183), 'expected an AArch64 ET_EXEC'
        result = subprocess.run([*emulator, str(app)], cwd=project, env=env, timeout=60)
        assert result.returncode == 42, f'the project build exited {result.returncode}'

        if hosted:
            print('Checking hosted executables', flush=True)
            sysroot = [f'--sysroot={options.sysroot}'] if options.sysroot else []
            run([*ycxx, *sysroot, 'hosted.cpp', '-o', 'hosted'], scope, env)
            execute('hosted', 0, b'hello 5\ngoodbye\n', hosted_emulator)
            # libycxx's iostreams and printf with a binary128 long double.
            run([*ycxx, *sysroot, 'print.cpp', '-o', 'print'], scope, env)
            execute('print', 0, b'hello 42 2.5\n7.5000 0.0025\n', hosted_emulator)
            # Exceptions (#1991): ycxx's throws, landing pads and handlers, unwound by libgcc's unwinder
            # with libycxx's personality through the frames every function describes.
            for name in ('unwind_thrower', 'unwind_frames', 'unwind_local', 'unwind_uncaught'):
                run([*ycxx, *sysroot, '-c', f'{name}.cpp', '-o', f'{name}.o'], scope, env)
                check_frames(scope / f'{name}.o')
            run([*ycxx, *sysroot, 'unwind_thrower.o', 'unwind_frames.o', 'unwind_local.o', '-o', 'unwind-local'], scope, env)
            check_eh_frame_hdr(scope / 'unwind-local')
            execute('unwind-local', 0, b'', hosted_emulator)
            run([*ycxx, *sysroot, 'unwind_thrower.cpp', 'unwind_frames.cpp', 'unwind_local.cpp', '-o', 'unwind-sources'],
                scope, env)
            execute('unwind-sources', 0, b'', hosted_emulator)
            # From an archive, whose members ycxx reads back with their exception tables.
            run([options.ycxx, 'archive', '-o', 'libunwind.a', 'unwind_thrower.o', 'unwind_frames.o'], scope, env)
            run([*ycxx, *sysroot, 'unwind_local.o', 'libunwind.a', '-o', 'unwind-archive'], scope, env)
            execute('unwind-archive', 0, b'', hosted_emulator)
            # An exception no handler takes calls std::terminate ([except.terminate]), which aborts.
            run([*ycxx, *sysroot, 'unwind_thrower.o', 'unwind_uncaught.o', '-o', 'unwind-uncaught'], scope, env)
            execute('unwind-uncaught', -signal.SIGABRT, through=hosted_emulator, stderr=b'terminate called')
            # Vague linkage across objects (#1928, #2051, linux_vague_linkage.py) and its guarded
            # dynamic initialization (#368, linux_inline_dynamic_init.py): one address and one
            # initialization of each entity both units define, in both orders, also with GCC's.
            for fixture, extra in (('vague-linkage', ('std-a', 'std-b')), ('inline-dynamic-init', ())):
                vague = scope / fixture
                vague.mkdir()
                for source in (options.sources.parent / fixture).iterdir():
                    (vague / source.name).write_bytes(source.read_bytes())
                for unit in ('main', 'peer', *extra):
                    run([*ycxx, *sysroot, '-c', f'{unit}.cpp', '-o', f'{unit}.o'], vague, env)
                pairs = [('main.o', 'peer.o'), *([tuple(f'{unit}.o' for unit in extra)] if extra else [])]
                if options.peer:
                    for unit in ('main', 'peer'):
                        run([options.peer, '-std=c++26', '-c', f'{unit}.cpp', '-o', f'{unit}-gcc.o'], vague, env)
                    pairs += [('main.o', 'peer-gcc.o'), ('main-gcc.o', 'peer.o')]
                for pair in pairs:
                    for order in (pair, pair[::-1]):
                        run([*ycxx, *sysroot, *order, '-o', 'program'], vague, env)
                        execute(f'{fixture}/program', 0, through=hosted_emulator)
        else:
            print('No libycxx runtime for aarch64-unknown-linux-gnu beside ycxx, or no sysroot for the emulator: '
                  'the hosted checks are skipped', flush=True)

        for program, status in PROGRAMS.items():
            flags = ['-fno-exceptions'] if program in WITHOUT_EXCEPTIONS else []
            run([*ycxx, *flags, '-nostdlib', f'{program}.cpp', '-o', program], scope, env)
            check_image(scope / program)
            execute(program, status)
            # Through a relocatable ELF object, which the linker reads back.
            run([*ycxx, *flags, '-c', f'{program}.cpp', '-o', f'{program}.o'], scope, env)
            check_frames(scope / f'{program}.o')
            run([*ycxx, '-nostdlib', f'{program}.o', '-o', f'{program}-from-object'], scope, env)
            execute(f'{program}-from-object', status)
        # With exceptions, its landing pads need `_Unwind_Resume`, which such a link does not have.
        run([*ycxx, '-nostdlib', 'destructors.cpp', '-o', 'destructors-with-exceptions'], scope, env, status=1,
            error="undefined symbol '_Unwind_Resume'")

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

        # A namespace-scope `.hidden` directive changes only the named symbols' visibility (STV_HIDDEN 2).
        run([*ycxx, '-c', 'hidden_asm.cpp', '-o', 'hidden_asm.o'], scope, env)
        seen = visibilities(scope / 'hidden_asm.o')
        assert (seen['hidden_value'], seen['visible_value'], seen['imported_value']) == ((2, True), (0, True), (2, False)), seen

        # A checked link: the policy checks read this target's semantic world and ELF objects.
        run([*ycxx, '-nostdlib', '-fcheck-policies', 'exit42.cpp', '-o', 'checked'], scope, env)
        execute('checked', 42)
        run([*ycxx, '-fcheck-policies', '-c', 'exit42.cpp', '-o', 'checked.o'], scope, env)
        run([*ycxx, '-nostdlib', '-fcheck-policies', 'checked.o', '-o', 'checked-from-object'], scope, env)
        execute('checked-from-object', 42)

        # A constructor's landing pads destroy its local and its initialized member (#1932).
        run([*ycxx, '-c', 'unwind_constructor.cpp', '-o', 'unwind_constructor.o'], scope, env)
        check_frames(scope / 'unwind_constructor.o')
        # What this slice does not do is refused, not miscompiled. Shared objects are
        # unit.aarch64_linux_shared's. A call whose exception would need a cleanup no landing pad
        # expresses (#1991, as on x86-64):
        run([*ycxx, '-c', 'unwind_refused_destructor.cpp', '-o', 'unwind_refused_destructor.o'], scope, env, status=1,
            error='this operation may throw while a local object still needs cleanup that YCXX cannot generate')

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
            # Exceptions between ycxx's and GCC's code (#1991): each throws through the other's frames
            # to the other's handlers, linked by ycxx and, with GCC's own runtime, by GCC, whose
            # linker reads ycxx's frames for its .eh_frame_hdr.
            for name in ('unwind_over_peer', 'unwind_main', 'unwind_guarded', 'unwind_std', 'unwind_union',
                         'unwind_thread', 'obligations', 'throws', 'arrays', 'class_throws'):
                run([*ycxx, *sysroot, '-c', f'{name}.cpp', '-o', f'{name}.o'], scope, env)
                check_frames(scope / f'{name}.o')
            frames = ['unwind_thrower.o', 'unwind_frames.o', 'unwind_over_peer.o', 'unwind_peer.o']
            for level in ('-O0', '-O2'):
                print(f'Checking exceptions with {options.peer} {level}', flush=True)
                run([options.peer, '-std=c++20', level, '-c', 'unwind_peer.cpp', '-o', 'unwind_peer.o'], scope, env)
                run([*ycxx, *sysroot, *frames, 'unwind_main.o', '-o', 'unwind-mixed'], scope, env)
                execute('unwind-mixed', 0, b'', hosted_emulator)
                linked = run([options.peer, '-static', *frames, 'unwind_main.o', '-o', 'unwind-mixed-gcc'], scope, env)
                assert '.eh_frame' not in linked.stderr, linked.stderr
                execute('unwind-mixed-gcc', 0)
                # A noexcept ycxx frame terminates an exception that GCC's handler further out would take.
                run([*ycxx, *sysroot, *frames, 'unwind_guarded.o', '-o', 'unwind-guarded'], scope, env)
                execute('unwind-guarded', -signal.SIGABRT, through=hosted_emulator, stderr=b'terminate called')
                run([options.peer, '-static', *frames, 'unwind_guarded.o', '-o', 'unwind-guarded-gcc'], scope, env)
                execute('unwind-guarded-gcc', -signal.SIGABRT, stderr=b'terminate called')
                # GCC's default link (position-independent, with its shared runtime).
                run([options.peer, *frames, 'unwind_main.o', '-o', 'unwind-mixed-pie'], scope, env)
                execute('unwind-mixed-pie', 0, b'', hosted_emulator)
                # libycxx's std::runtime_error and std::out_of_range, from its runtime, through a ycxx
                # frame, caught by reference as themselves and as std::exception in GCC's code.
                run([options.peer, '-std=c++20', level, '-c', 'unwind_std_peer.cpp', '-o', 'unwind_std_peer.o'], scope, env)
                run([*ycxx, *sysroot, 'unwind_std.o', 'unwind_std_peer.o', '-o', 'unwind-std'], scope, env)
                execute('unwind-std', 0, b'', hosted_emulator)
                # A union constructor's cleanup of its active member (#738).
                run([options.peer, '-std=c++20', level, '-c', 'unwind_union_peer.cpp', '-o', 'unwind_union_peer.o'],
                    scope, env)
                run([*ycxx, *sysroot, 'unwind_union.o', 'unwind_union_peer.o', '-o', 'unwind-union'], scope, env)
                execute('unwind-union', 0, b'', hosted_emulator)
                run([options.peer, 'unwind_union.o', 'unwind_union_peer.o', '-o', 'unwind-union-gcc'], scope, env)
                execute('unwind-union-gcc', 0, b'', hosted_emulator)
                # pthread_exit's forced unwind ends the thread through a constructor's frame, linked
                # by ycxx and by GCC, and runs the landing pads of a partly built aggregate's and a
                # local's frames in GCC's link (libycxx's personality does not take a forced unwind
                # through a cleanup yet: yrashk/libycxx#174).
                run([options.peer, '-std=c++20', level, '-c', 'unwind_thread_peer.cpp', '-o', 'unwind_thread_peer.o'],
                    scope, env)
                run([*ycxx, *sysroot, 'unwind_thread.o', 'unwind_thread_peer.o', '-o', 'unwind-thread'], scope, env)
                run([options.peer, 'unwind_thread.o', 'unwind_thread_peer.o', '-o', 'unwind-thread-gcc'], scope, env)
                execute('unwind-thread', 0, b'ctor 1 0\n', hosted_emulator, ['ctor'])
                for which, destroyed in (('ctor', 0), ('aggregate', 1), ('cleanup', 3)):
                    execute('unwind-thread-gcc', 0, f'{which} 1 {destroyed}\n'.encode(), hosted_emulator, [which])
                # The exceptional obligations of objects under construction or destruction (#1932),
                # throw-expressions with objects to destroy, partly built class arrays (#2162) and
                # class exception objects (#2050): ycxx's build of the scenarios and GCC's own, with
                # GCC's thrower and catcher.
                for part in ('obligations', 'throws', 'arrays', 'class_throws'):
                    run([options.peer, '-std=c++26', level, '-c', f'{part}_peer.cpp', '-o', f'{part}_peer.o'],
                        scope, env)
                    run([options.peer, '-std=c++26', level, '-c', f'{part}.cpp', '-o', f'{part}-gcc.o'], scope, env)
                    for build in (f'{part}.o', f'{part}-gcc.o'):
                        run([options.peer, build, f'{part}_peer.o', '-o', part], scope, env)
                        execute(part, 0, b'', hosted_emulator)
        # GCC's linker applies the relocations of ycxx's objects too.
        for program, status in PROGRAMS.items():
            run([options.peer, '-static', f'{program}.o', '-o', f'{program}-gcc'], scope, env)
            execute(f'{program}-gcc', status)


if __name__ == '__main__':
    main()
