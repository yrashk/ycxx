"""AArch64 Linux shared objects and dynamic links (#1991, #2022): `-shared` output and its image,
interposition of default-visible definitions but not of hidden ones, data across the boundary
through the GOT and through COPY relocations, `dlopen`, `dlsym` and `dlclose`, a GOT and PLT
larger than a page, an explicit `--dynamic-linker` link, the GOT relaxed to direct addresses in
executables, a library's imports defined by the executable's archives, and exceptions through a
ycxx shared object. With a GCC for the target, its shared objects and executables take ycxx's
place on either side, and its objects bring what ycxx's front end does not write: weak and
hidden references, destructors registered with __cxa_atexit, STB_GNU_UNIQUE, protected data,
a GOT relocation with an addend and symbol versions. Programs run natively on an arm64 Linux host or under an
emulator with the target's root.

    aarch64_linux_shared.py YCXX SOURCES READELF [--emulator EXE] [--peer CXX] [--sysroot DIR]
"""

import argparse
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

TARGET = '--target=aarch64-unknown-linux-gnu'
LOADER = '/lib/ld-linux-aarch64.so.1'


def run(args, cwd, env, status=0, error=None):
    result = subprocess.run([str(a) for a in args], cwd=cwd, env=env, capture_output=True, text=True, timeout=120)
    if result.returncode != status or (error is not None and error not in result.stderr):
        raise AssertionError(f'{args} exited {result.returncode}, expected {status}'
                             f'{"" if error is None else f" with {error!r}"}\n{result.stdout}{result.stderr}')
    return result


def check_loads(path):
    """Load segments aligned to 64 KiB pages, congruent with their file offsets, none sharing a page,
    so that the object loads on 4, 16 and 64 KiB page kernels."""
    data = path.read_bytes()
    phoff, = struct.unpack_from('<Q', data, 32)
    phentsize, phnum = struct.unpack_from('<HH', data, 54)
    previous_end = None
    for i in range(phnum):
        p_type, _, offset, vaddr, _, filesz, memsz, align = struct.unpack_from('<IIQQQQQQ', data, phoff + i * phentsize)
        if p_type != 1:
            continue
        assert align == 0x10000 and offset % align == vaddr % align, f'{path}: segment {i} alignment'
        assert previous_end is None or vaddr // align > previous_end // align, f'{path}: segment {i} shares a page'
        assert filesz <= memsz and offset + filesz <= len(data), f'{path}: segment {i} size'
        previous_end = vaddr + memsz - 1


def dynamic_symbols(details):
    """readelf --dyn-syms lines as {name: (type, bind, visibility, section)}."""
    symbols = {}
    for line in details.splitlines():
        fields = line.split()
        if len(fields) == 8 and fields[0].endswith(':') and fields[0][:-1].isdigit():
            symbols[fields[7].split('@')[0]] = tuple(fields[3:7])
    return symbols


def relocations(details):
    """readelf -r lines as a set of (type, symbol)."""
    found = set()
    for line in details.splitlines():
        match = re.match(r'\s*[0-9a-f]{16}\s+[0-9a-f]{16}\s+(R_AARCH64_\w+)\s*(?:[0-9a-f]{16}\s+([^\s@+]+))?', line)
        if match:
            found.add((match.group(1), match.group(2) or ''))
    return found


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('ycxx')
    parser.add_argument('sources', type=Path)
    parser.add_argument('readelf')
    parser.add_argument('--emulator', default='')
    parser.add_argument('--peer', default='')
    parser.add_argument('--sysroot', default='')
    options = parser.parse_args()
    emulator = [options.emulator] if options.emulator else []
    # Dynamically linked programs need the target's loader: the host's, or the sysroot's.
    dynamic_runs = not emulator or bool(options.sysroot)
    through = [*emulator, '-L', options.sysroot] if emulator and options.sysroot else emulator
    runtime = Path(options.ycxx).resolve().parent.parent / 'lib/ycxx/aarch64-unknown-linux-gnu'
    hosted = runtime.is_dir() and dynamic_runs
    sysroot = [f'--sysroot={options.sysroot}'] if options.sysroot else []

    with tempfile.TemporaryDirectory(prefix='ycxx-aarch64-shared-') as temporary:
        scope = Path(temporary)
        for source in options.sources.iterdir():
            (scope / source.name).write_bytes(source.read_bytes())
        for directory in ('staging', 'installed', 'peer'):
            (scope / directory).mkdir()
        env = {key: value for key, value in os.environ.items()
               if key not in ('YCXX_DAEMON', 'YCXX_ROOT', 'LD_LIBRARY_PATH', 'LD_PRELOAD')}
        env.update(LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='2')
        loading = dict(env, LD_LIBRARY_PATH=f'{scope}:{scope / "installed"}:{scope / "peer"}')
        ycxx = [options.ycxx, 'cxx', TARGET, '-std=c++26']
        shared = [*ycxx, '-shared', '-nostdlib', '-fPIC']

        def execute(program, status=0, arguments=(), output=None):
            result = subprocess.run([*through, f'./{program}', *arguments], cwd=scope, env=loading,
                                    capture_output=True, timeout=60)
            assert result.returncode == status, \
                f'{program} exited {result.returncode}, expected {status}\n{result.stdout}{result.stderr}'
            assert output is None or result.stdout == output, f'{program} printed {result.stdout!r}, expected {output!r}'

        def readelf(*arguments):
            return run([options.readelf, '-W', *arguments], scope, env).stdout

        # The shared object: position independent, no interpreter, no text relocations, its SONAME,
        # default-visible definitions exported and hidden ones not, and the dynamic relocations of
        # what its code and data use.
        run([*shared, 'provider.cpp', '-o', 'libprovider.so'], scope, env)
        check_loads(scope / 'libprovider.so')
        details = readelf('-h', '-l', '-d', 'libprovider.so')
        assert 'DYN (Shared object file)' in details and 'AArch64' in details, details
        assert 'INTERP' not in details and 'TEXTREL' not in details and '(NEEDED)' not in details, details
        assert 'GNU_EH_FRAME' in details and re.search(r'\(SONAME\).*\[libprovider\.so\]', details), details
        assert re.search(r'\(FLAGS\)\s+BIND_NOW', details), details
        exports = dynamic_symbols(readelf('--dyn-syms', 'libprovider.so'))
        for name in ('_Z3apiv', '_Z5whichv', '_Z10api_hiddenv', '_Z4bumpv', '_Z12read_counterv', '_Z11via_pointerv',
                     '_Z9call_hostv', '_Z11read_hiddenv'):
            assert exports.get(name, ())[:3] == ('FUNC', 'GLOBAL', 'DEFAULT') and exports[name][3] != 'UND', \
                f'{name}: {exports.get(name)}'
        for name in ('counter', 'pointer', 'local_pointer'):
            assert exports.get(name, ())[:3] == ('OBJECT', 'GLOBAL', 'DEFAULT'), f'{name}: {exports.get(name)}'
        assert exports.get('_Z10host_valuev', ())[3:] == ('UND',), exports
        assert not {'_Z12hidden_whichv', 'hidden_data', '_ZL11local_value'} & exports.keys(), exports
        relocated = relocations(readelf('-r', 'libprovider.so'))
        # which() is interposable: called through the PLT, and its address in `pointer` is the
        # loader's; counter is reached through the GOT; local_pointer holds a RELATIVE address.
        for expected in (('R_AARCH64_JUMP_SLOT', '_Z5whichv'), ('R_AARCH64_ABS64', '_Z5whichv'),
                         ('R_AARCH64_GLOB_DAT', 'counter'), ('R_AARCH64_JUMP_SLOT', '_Z10host_valuev'),
                         ('R_AARCH64_RELATIVE', '')):
            assert expected in relocated, f'{expected} not in {relocated}'
        assert not any('hidden' in symbol for _, symbol in relocated), relocated

        # A program that defines everything it addresses: its object goes through the GOT (#2022)
        # and the linker relaxes each access to ADRP and ADD, as the program checks of its own code.
        run([*ycxx, '-c', 'direct.cpp', '-o', 'direct.o'], scope, env)
        assert ('R_AARCH64_ADR_GOT_PAGE', 'value') in relocations(readelf('-r', 'direct.o'))
        run([*ycxx, '-nostdlib', 'direct.o', '-o', 'direct-static'], scope, env)
        subprocess.run([*emulator, './direct-static'], cwd=scope, env=env, timeout=60, check=True)

        # An explicit dynamic link of ycxx's startup against a ycxx shared object, which the
        # loader finds by its SONAME, not the path the link used.
        run([*shared, '-Wl,-soname,libscore.so.1', 'score.cpp', '-o', 'staging/libscore.so'], scope, env)
        assert re.search(r'\(SONAME\).*\[libscore\.so\.1\]', readelf('-d', 'staging/libscore.so'))
        run([*ycxx, '-nostdlib', f'--dynamic-linker={LOADER}', 'native.cpp', 'staging/libscore.so', '-o', 'native'],
            scope, env)
        native = readelf('-l', '--use-dynamic', '-r', 'native')  # the executable has no section headers
        assert f'[Requesting program interpreter: {LOADER}]' in native and 'R_AARCH64_GLOB_DAT' in native, native
        (scope / 'staging/libscore.so').rename(scope / 'installed/libscore.so.1')
        if dynamic_runs:
            execute('native', 42)

        # What is refused, as on x86-64 Linux.
        def reject(arguments, error):
            run([*arguments, '-o', 'rejected.so'], scope, env, status=1, error=error)
            assert not (scope / 'rejected.so').exists()

        # An explicit dynamic link exports nothing, so a library that calls back into the program
        # is refused rather than left for the loader to fail on.
        run([*shared, 'callback.cpp', '-o', 'libcallback.so'], scope, env)
        reject([*ycxx, '-nostdlib', f'--dynamic-linker={LOADER}', 'callback_main.cpp', 'libcallback.so'],
               "libcallback.so: undefined symbol 'host' is defined by the executable")

        # A library whose PLT and GOT each span more than a page: 600 default-visible functions it
        # calls through its PLT and 600 data definitions it reads through its GOT.
        count = 600
        (scope / 'big.cpp').write_text(
            ''.join(f'int f{i}() {{ return {i}; }}\nint d{i} = {i};\n' for i in range(count)) +
            'int call_all() { return ' + ' + '.join(f'f{i}()' for i in range(count)) + '; }\n' +
            'int read_all() { return ' + ' + '.join(f'd{i}' for i in range(count)) + '; }\n')
        (scope / 'big_main.cpp').write_text(
            'int call_all();\nint read_all();\n'
            f'int main() {{ return call_all() == {sum(range(count))} && read_all() == {sum(range(count))} ? 0 : 1; }}\n')
        run([*shared, 'big.cpp', '-o', 'libbig.so'], scope, env)
        sections = readelf('-S', 'libbig.so')
        for name in ('.plt', '.got'):
            size = re.search(rf'\s{re.escape(name)}\s+\S+\s+[0-9a-f]+\s+[0-9a-f]+\s+([0-9a-f]+)', sections)
            assert size and int(size.group(1), 16) > 4096, f'{name}: {sections}'

        reject([*ycxx, '-shared', '-nostdlib', 'provider.cpp'], "requires '-fPIC' or '-fpic'")
        reject([*shared, '-Wl,-soname,dir/libprovider.so', 'provider.cpp'], 'SONAME')
        reject([*ycxx, '-shared', '-fPIC', 'provider.cpp'], "'-shared' requires '-nostdlib'")
        reject([*shared, 'tls.cpp'], "'thread_local' is not supported yet")
        # An explicit dynamic link imports functions only.
        run([*ycxx, '-nostdlib', f'--dynamic-linker={LOADER}', 'consumer.cpp', 'libprovider.so', '-o', 'rejected'],
            scope, env, status=1, error="unsupported ELF import 'counter'")

        if hosted:
            print('Checking hosted executables with shared objects', flush=True)
            # Interposition, data and calls both ways, linked by ycxx, and the GOT relaxed in the
            # executable: its own data has no dynamic relocation, the library's takes GLOB_DAT.
            run([*ycxx, *sysroot, 'consumer.cpp', 'libprovider.so', '-o', 'consumer'], scope, env)
            execute('consumer', 0, ['inspect'])
            relocated = relocations(readelf('-r', 'consumer'))
            assert ('R_AARCH64_GLOB_DAT', 'counter') in relocated, relocated
            assert not any(symbol in ('own_data', '_Z11own_addressv') for _, symbol in relocated), relocated
            assert 'own_data' not in dynamic_symbols(readelf('--dyn-syms', 'consumer'))
            run([*ycxx, *sysroot, 'direct.o', '-o', 'direct-hosted'], scope, env)
            execute('direct-hosted')
            assert not any(symbol == 'value' for _, symbol in relocations(readelf('-r', 'direct-hosted')))
            # dlopen and dlsym of a ycxx shared object whose own call goes through its PLT.
            run([*shared, 'plugin.cpp', '-o', 'libplugin.so'], scope, env)
            run([*ycxx, *sysroot, 'loader.cpp', '-o', 'loader'], scope, env)
            execute('loader', 0, [str(scope / 'libplugin.so')])
            run([*ycxx, *sysroot, 'big_main.cpp', 'libbig.so', '-o', 'big'], scope, env)
            execute('big')
            # Every name a library exports is found, after it is closed and opened again too.
            run([*ycxx, *sysroot, 'symbols.cpp', '-o', 'symbols'], scope, env)
            big = [name for name, details in dynamic_symbols(readelf('--dyn-syms', 'libbig.so')).items()
                   if details[3] != 'UND']
            assert len(big) == 2 * count + 2, big
            execute('symbols', 0, [str(scope / 'libbig.so'), *big])
            # A library's import is a reference: an archive member defines it, and the executable
            # exports the definition. With no definition, the link fails, not the loader.
            run([*shared, 'importer.cpp', '-o', 'libimporter.so'], scope, env)
            run([*ycxx, '-c', 'imported.cpp', '-o', 'imported.o'], scope, env)
            run([options.ycxx, 'archive', '-o', 'libimported.a', 'imported.o'], scope, env)
            run([*ycxx, *sysroot, 'importer_main.cpp', 'libimporter.so', 'libimported.a', '-o', 'importer'], scope, env)
            assert dynamic_symbols(readelf('--dyn-syms', 'importer')).get('imported_value', ())[3:] != ('UND',)
            execute('importer')
            reject([*ycxx, *sysroot, 'importer_main.cpp', 'libimporter.so'],
                   "undefined symbol 'imported_value' (referenced from libimporter.so)")
            # libycxx's runtime is hidden in the executable (#2057): a library that needs it, for a
            # cleanup or a vtable's type information, is refused at link time.
            run([*shared, 'unwind_library.cpp', '-o', 'libunwind_library.so'], scope, env)
            reject([*ycxx, *sysroot, 'through_main.cpp', 'libunwind_library.so'],
                   "hidden symbol '__gxx_personality_v0'")
        else:
            print('No libycxx runtime for aarch64-unknown-linux-gnu beside ycxx, or no sysroot for the emulator: '
                  'the hosted checks are skipped', flush=True)

        if not options.peer:
            print('No GCC for aarch64-linux-gnu: the mixed checks are skipped', flush=True)
            return
        peer = [options.peer, '-std=c++20']
        # GCC's thread-local and position-dependent code are refused in a shared object.
        run([*peer, '-fPIC', '-c', 'tls_peer.cpp', '-o', 'tls_peer.o'], scope, env)
        reject([*ycxx, '-shared', '-nostdlib', 'tls_peer.o'], 'thread-local storage')
        run([*ycxx, '-fPIC', '-c', 'provider.cpp', '-o', 'provider.o'], scope, env)
        run([*peer, '-fno-pie', '-c', 'absolute.cpp', '-o', 'absolute.o'], scope, env)
        reject([*ycxx, '-shared', '-nostdlib', 'provider.o', 'absolute.o'], "default-visible symbol 'counter'")
        # A shared object from GCC's position-independent object, as from ycxx's own.
        run([*peer, '-fPIC', '-O2', '-c', 'provider.cpp', '-o', 'provider-gcc.o'], scope, env)
        run([*ycxx, '-shared', '-nostdlib', 'provider-gcc.o', '-o', 'peer/libmixed.so'], scope, env)
        # The explicit dynamic link reads no symbol versions, so it refuses a library that has them.
        run([*peer, '-fPIC', '-shared', '-nostdlib', '-Wl,--version-script,hidden.map', '-Wl,-soname,libexplicit.so',
             'hidden.cpp', '-o', 'peer/libexplicit.so'], scope, env)
        reject([*ycxx, '-nostdlib', f'--dynamic-linker={LOADER}', 'native.cpp', 'peer/libexplicit.so'],
               'versioned ELF shared object symbols are unsupported')
        if not dynamic_runs:
            return
        print(f'Checking shared objects with {options.peer}', flush=True)
        # The code model is named for compiling and linking both: a GCC built without
        # --enable-default-pie (the gcc:16 image's) compiles position-dependent code by default,
        # which a -pie link refuses.
        for model, flags in (('-no-pie', ['-fno-pie', '-no-pie']), ('-pie', ['-fPIE', '-pie'])):
            # GCC's executable with ycxx's shared object, and with the one ycxx linked from GCC's object.
            run([*peer, *flags, 'consumer.cpp', 'libprovider.so', '-o', f'gcc-consumer{model}'], scope, env)
            execute(f'gcc-consumer{model}')
            run([*peer, *flags, 'consumer.cpp', 'peer/libmixed.so', '-o', f'gcc-mixed{model}'], scope, env)
            execute(f'gcc-mixed{model}')
        # Exceptions from GCC's code through the library's frames, and from the library's code, to
        # GCC's handlers; the library's destructors run.
        run([*shared, 'unwind_library.cpp', '-o', 'libunwind_library.so'], scope, env)
        run([*peer, 'unwind_library_main.cpp', 'libunwind_library.so', '-o', 'unwind-library'], scope, env)
        execute('unwind-library')
        if not hosted:
            return
        # ycxx's executable with GCC's shared object.
        run([*peer, '-fPIC', '-shared', '-Wl,-soname,libgprovider.so', 'provider.cpp', '-o', 'peer/libgprovider.so'],
            scope, env)
        run([*ycxx, *sysroot, 'consumer.cpp', 'peer/libgprovider.so', '-o', 'consumer-gcc-library'], scope, env)
        execute('consumer-gcc-library', 0, ['inspect'])
        # GCC's position-dependent code addresses the library's counter directly: the executable
        # holds a copy, which the library's code reaches through its GOT.
        run([*peer, '-fno-pie', '-O2', '-c', 'copy_user.cpp', '-o', 'copy_user.o'], scope, env)
        run([*ycxx, *sysroot, 'copy_main.cpp', 'copy_user.o', 'libprovider.so', '-o', 'copy'], scope, env)
        assert ('R_AARCH64_COPY', 'counter') in relocations(readelf('-r', 'copy'))
        execute('copy')
        # ... but not of protected data, which the library's own code reads in place.
        run([*peer, '-fPIC', '-shared', '-Wl,-soname,libprotected.so', 'protected_library.cpp', '-o',
             'peer/libprotected.so'], scope, env)
        run([*peer, '-fno-pie', '-c', 'protected_user.cpp', '-o', 'protected_user.o'], scope, env)
        reject([*ycxx, *sysroot, 'protected_user.o', 'peer/libprotected.so'],
               "copy relocation against non-copyable protected symbol 'protected_value'")

        # Symbol versions. A library that needs glibc's versions and defines none has DT_VERSYM and
        # DT_VERNEED but no DT_VERDEF.
        run([*peer, '-fPIC', '-shared', '-Wl,-soname,libneeds.so', 'needs.cpp', '-o', 'peer/libneeds.so'], scope, env)
        details = readelf('-d', 'peer/libneeds.so')
        assert '(VERSYM)' in details and '(VERNEED)' in details and '(VERDEF)' not in details, details
        run([*ycxx, *sysroot, 'needs_main.cpp', 'peer/libneeds.so', '-o', 'needs'], scope, env)
        execute('needs', 42, output=b'needs\n')
        # A library that defines versions: `get` binds to the default VERS_2, not the hidden VERS_1,
        # with either hash table, and the executable needs VERS_2. A name with only a hidden version
        # is not there to link to.
        for style in ('gnu', 'sysv'):
            run([*peer, '-fPIC', '-shared', f'-Wl,--hash-style={style}', '-Wl,--version-script,versioned.map',
                 '-Wl,-soname,libversioned.so', 'versioned.cpp', '-o', 'peer/libversioned.so'], scope, env)
            assert '(VERDEF)' in readelf('-d', 'peer/libversioned.so')
            run([*ycxx, *sysroot, 'versioned_main.cpp', 'peer/libversioned.so', '-o', f'versioned-{style}'], scope, env)
            execute(f'versioned-{style}', 0, output=b'v2\n')
            needed = readelf('-V', f'versioned-{style}')
            assert 'libversioned.so' in needed and 'VERS_2' in needed and 'VERS_1' not in needed, needed
        run([*peer, '-fPIC', '-shared', '-Wl,--version-script,hidden.map', '-Wl,-soname,libhidden.so', 'hidden.cpp',
             '-o', 'peer/libhidden.so'], scope, env)
        reject([*ycxx, *sysroot, 'versioned_main.cpp', 'peer/libhidden.so'], "undefined symbol 'get'")

        # Weak references in a shared object: a hidden name nothing defines is null, in code and in
        # data, with no dynamic symbol; a default-visible one is the loader's to bind.
        run([*peer, '-fPIC', '-O2', '-c', 'weak_hooks.cpp', '-o', 'weak_hooks.o'], scope, env)
        run([*ycxx, '-shared', '-nostdlib', 'weak_hooks.o', '-o', 'libweak.so'], scope, env)
        weak = dynamic_symbols(readelf('--dyn-syms', 'libweak.so'))
        assert not {'hidden_hook', 'hidden_hook_data'} & weak.keys(), weak
        for name in ('default_hook', 'default_hook_data'):
            assert weak.get(name, ())[1:] == ('WEAK', 'DEFAULT', 'UND'), f'{name}: {weak.get(name)}'
        relocated = relocations(readelf('-r', 'libweak.so'))
        assert ('R_AARCH64_ABS64', 'default_hook') in relocated and ('R_AARCH64_ABS64', 'default_hook_data') in relocated
        assert not any('hidden_hook' in symbol for _, symbol in relocated), relocated
        run([*ycxx, *sysroot, 'weak_main.cpp', 'libweak.so', '-o', 'weak'], scope, env)
        execute('weak')
        run([*ycxx, *sysroot, 'weak_absent.cpp', 'libweak.so', '-o', 'weak-absent'], scope, env)
        execute('weak-absent')

        # Destructors registered with __cxa_atexit run when dlclose unloads the library: it calls
        # __cxa_finalize for its own __dso_handle, weakly, from its .fini_array.
        run([*peer, '-fPIC', '-fno-exceptions', '-O2', '-c', 'atexit_library.cpp', '-o', 'atexit_library.o'], scope, env)
        run([*ycxx, '-shared', '-nostdlib', 'atexit_library.o', '-o', 'libatexit.so'], scope, env)
        assert re.search(r'\(FINI_ARRAY\)', readelf('-d', 'libatexit.so'))
        assert dynamic_symbols(readelf('--dyn-syms', 'libatexit.so')).get('__cxa_finalize', ())[1:] == \
            ('WEAK', 'DEFAULT', 'UND')
        run([*ycxx, *sysroot, 'reload.cpp', '-o', 'reload'], scope, env)
        execute('reload', 0, [str(scope / 'libatexit.so')], output=b'ctor\ndtor\nclosed\n' * 2)

        # One definition of each C++ inline variable and static local for the process: the library
        # exports GCC's STB_GNU_UNIQUE definitions as such, and GCC's executable binds to them.
        run([*peer, '-fPIC', '-O2', '-c', 'unique_library.cpp', '-o', 'unique_library.o'], scope, env)
        run([*ycxx, '-shared', '-nostdlib', 'unique_library.o', '-o', 'peer/libunique.so'], scope, env)
        assert 'UNIX - GNU' in readelf('-h', 'peer/libunique.so')
        unique = dynamic_symbols(readelf('--dyn-syms', 'peer/libunique.so'))
        for name in ('_ZZ14unique_countervE5count', 'unique_inline', '_ZN6UniqueIiE5valueE'):
            assert unique.get(name, ())[1] == 'UNIQUE', f'{name}: {unique.get(name)}'
        run([*peer, 'unique_main.cpp', 'peer/libunique.so', '-o', 'unique'], scope, env)
        execute('unique')

        # A GOT relocation with an addend, relaxed to the element's address, in a static and a
        # hosted executable.
        run([*peer, '-c', 'addend.s', '-o', 'addend.o'], scope, env)
        run([*ycxx, '-nostdlib', 'addend_main.cpp', 'addend.o', '-o', 'addend-static'], scope, env)
        subprocess.run([*emulator, './addend-static'], cwd=scope, env=env, timeout=60, check=True)
        run([*ycxx, *sysroot, 'addend_main.cpp', 'addend.o', '-o', 'addend'], scope, env)
        execute('addend')

        # The explicit link's exit callback runs the library's .fini_array: the loader's
        # finalization, which ycxx's startup calls after main returns.
        run([*peer, '-fPIC', '-O2', '-c', 'farewell.cpp', '-o', 'farewell.o'], scope, env)
        run([*ycxx, '-shared', '-nostdlib', '-Wl,-soname,libfarewell.so', 'farewell.o', '-o', 'libfarewell.so'],
            scope, env)
        run([*ycxx, '-nostdlib', f'--dynamic-linker={LOADER}', 'farewell_main.cpp', 'libfarewell.so', '-o', 'farewell'],
            scope, env)
        execute('farewell', 7, output=b'farewell\n')


if __name__ == '__main__':
    main()
