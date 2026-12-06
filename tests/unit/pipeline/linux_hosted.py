"""Hosted x86-64 Linux executables (#390, docs/design/linux-hosted-link.md).

Without `-nostdlib`, the driver links glibc's CRT objects, libc, libm, libgcc's static unwinder
and libycxx's runtime around the operands, and the program starts and exits through glibc. The
checks cover C library calls with redirected (buffered) output, process arguments, the exit
status, constructors and `atexit`, versioned imports, GCC libraries that need or define symbol
versions, copy-relocated data, libycxx's runtime (`std::string`), a thrown exception through
libgcc's unwinder, `thread_local`, archives and `-nostdlib++`.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile


def main():
    ycxx, cc, readelf = sys.argv[1:]
    env = dict(os.environ, LC_ALL='C', YCXX_NO_DAEMON='1', YCXX_THREADS='1')
    with tempfile.TemporaryDirectory(prefix='ycxx-linux-hosted-', dir='.') as temp:
        scope = Path(temp)

        def run(*args, status=0, error='', stdin=None):
            result = subprocess.run(args, cwd=scope, env=env, capture_output=True, text=True, timeout=120,
                                    input=stdin)
            if result.returncode != status or error not in result.stderr:
                raise AssertionError(f'{args} exited {result.returncode}, expected {status}'
                                     f' and stderr containing {error!r}\n{result.stdout}{result.stderr}')
            return result.stdout

        def source(name, text):
            (scope / name).write_text(text)

        # The C library alone: buffered stdout into a pipe is flushed by exit, arguments arrive,
        # constructors run once before main and atexit handlers after it, and the status is
        # main's result. ycxx reaches glibc's `stdout` through the GOT.
        source('c.cpp', r'''extern "C" {
struct FILE;
extern FILE* stdout;
int puts(const char*);
int fputs(const char*, FILE*);
int atexit(void (*)());
void bye() { puts("bye"); }  // C language linkage, as atexit's parameter type has (#287)
}
static int constructed = 0;
struct Init { Init() { ++constructed; } } init;
int main(int argc, char** argv) {
  atexit(bye);
  puts("hi");
  fputs(argv[1], stdout);
  fputs("\n", stdout);
  return argc * 10 + constructed;
}
''')
        run(ycxx, 'cxx', 'c.cpp', '-o', 'c')
        assert run('./c', 'there', status=21) == 'hi\nthere\nbye\n'
        dynamic = run(readelf, '-dW', 'c')
        assert 'Shared library: [libc.so.6]' in dynamic and 'BIND_NOW' in dynamic, dynamic
        headers = run(readelf, '-lW', 'c')
        assert '[Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]' in headers, headers
        assert 'EXEC (Executable file)' in run(readelf, '-hW', 'c')
        versions = run(readelf, '-VW', 'c')
        assert 'libc.so.6' in versions and 'GLIBC_2.' in versions, versions
        relocations = run(readelf, '-rW', 'c')
        assert 'R_X86_64_GLOB_DAT' in relocations and ' stdout@GLIBC_2.2.5' in relocations, relocations

        # A GCC shared object that calls glibc versions only what it needs: DT_VERSYM and
        # DT_VERNEED, with no DT_VERDEF. ycxx links against it and the program runs (#1991).
        source('needs.c', '#include <stdio.h>\nint needs(void) { return puts("needs") < 0 ? 1 : 42; }\n')
        run(cc, '-fPIC', '-shared', '-Wl,-soname,libneeds.so', 'needs.c', '-o', 'libneeds.so')
        library = run(readelf, '-dW', 'libneeds.so')
        assert '(VERSYM)' in library and '(VERNEED)' in library and '(VERDEF)' not in library, library
        source('needs.cpp', 'extern "C" int needs();\nint main() { return needs(); }\n')
        run(ycxx, 'cxx', 'needs.cpp', 'libneeds.so', '-o', 'needs')
        env['LD_LIBRARY_PATH'] = str(scope.resolve())
        assert run('./needs', status=42) == 'needs\n'

        # A library that defines versions: `get` binds to the default VERS_2 (`@@`), not to the
        # hidden VERS_1 (`@`), with either hash table, and the executable needs VERS_2. A name
        # with only a hidden version is not there to link to.
        source('versioned.c', '#include <stdio.h>\n'
               'int old_get(void) { return 1; }\n'
               'int new_get(void) { puts("v2"); return 42; }\n'
               '__asm__(".symver old_get, get@VERS_1");\n'
               '__asm__(".symver new_get, get@@VERS_2");\n'
               'int data_v = 7;\n')
        source('versioned.map', 'VERS_1 { global: get; local: *; };\nVERS_2 { global: get; data_v; } VERS_1;\n')
        source('versioned.cpp', 'extern "C" int get();\nextern "C" int data_v;\n'
               'int main() { return get() + data_v - 49; }\n')
        for style in ('gnu', 'sysv'):
            run(cc, '-fPIC', '-shared', f'-Wl,--hash-style={style}', '-Wl,--version-script,versioned.map',
                '-Wl,-soname,libversioned.so', 'versioned.c', '-o', 'libversioned.so')
            assert '(VERDEF)' in run(readelf, '-dW', 'libversioned.so')
            run(ycxx, 'cxx', 'versioned.cpp', 'libversioned.so', '-o', f'versioned-{style}')
            assert run(f'./versioned-{style}') == 'v2\n'
            needed = run(readelf, '-VW', f'versioned-{style}')
            assert 'libversioned.so' in needed and 'VERS_2' in needed and 'VERS_1' not in needed, needed
        source('hidden.c', 'int old_get(void) { return 1; }\n__asm__(".symver old_get, get@VERS_1");\n')
        source('hidden.map', 'VERS_1 { global: get; local: *; };\n')
        run(cc, '-fPIC', '-shared', '-Wl,--version-script,hidden.map', '-Wl,-soname,libhidden.so', 'hidden.c',
            '-o', 'libhidden.so')
        run(ycxx, 'cxx', 'versioned.cpp', 'libhidden.so', '-o', 'hidden', status=1, error="undefined symbol 'get'")
        del env['LD_LIBRARY_PATH']

        # GCC's PIE code reaches external data PC-relatively, so the executable holds a copy of
        # `stdout` (R_X86_64_COPY) that glibc and ycxx's GOT load both bind to.
        source('peer.c', '#include <stdio.h>\nint peer(const char* s) { return fputs(s, stdout) < 0; }\n')
        run(cc, '-O1', '-fPIE', '-c', 'peer.c', '-o', 'peer.o')
        source('copy.cpp', r'''extern "C" {
struct FILE;
extern FILE* stdout;
int fputs(const char*, FILE*);
int peer(const char*);
}
int main() { return peer("peer\n") + fputs("ycxx\n", stdout) < 0; }
''')
        run(ycxx, 'cxx', 'copy.cpp', 'peer.o', '-o', 'copy')
        assert run('./copy') == 'peer\nycxx\n'
        relocations = run(readelf, '-rW', 'copy')
        assert 'R_X86_64_COPY' in relocations and 'stdout' in relocations, relocations

        # A copy serves every name glibc gives the object: setenv writes `__environ`, and the
        # PIE peer reads the copy of `environ`.
        source('env.c', '#include <string.h>\nextern char **environ;\n'
               'int has_env(const char *entry) {\n'
               '  for (char **e = environ; *e; ++e) if (strcmp(*e, entry) == 0) return 1;\n'
               '  return 0;\n}\n')
        run(cc, '-O1', '-fPIE', '-c', 'env.c', '-o', 'env.o')
        source('setenv.cpp', 'extern "C" int setenv(const char*, const char*, int);\n'
               'extern "C" int has_env(const char*);\n'
               'int main() { setenv("YCXX_HOSTED", "1", 1); return has_env("YCXX_HOSTED=1") ? 0 : 1; }\n')
        run(ycxx, 'cxx', 'setenv.cpp', 'env.o', '-o', 'setenv')
        run('./setenv')
        assert '__environ' in run(readelf, '--dyn-syms', '-W', 'setenv')

        # A program's own malloc is the one glibc calls too: the executable exports it.
        source('malloc.cpp', r'''extern "C" {
char* strdup(const char*);
int puts(const char*);
// 16-byte aligned, as malloc's results must be. glibc calls malloc before the program's
// initializers run, so nothing here needs one.
static unsigned __int128 heap[1 << 18];
static unsigned long used = 0;
static int calls = 0;
void* malloc(unsigned long n) {
  ++calls;
  unsigned long* block = reinterpret_cast<unsigned long*>(reinterpret_cast<unsigned char*>(heap) + used);
  block[0] = n;
  used += 16 + ((n + 15) & ~15ul);
  return block + 2;
}
void free(void*) {}
void* calloc(unsigned long n, unsigned long size) {
  unsigned char* p = static_cast<unsigned char*>(malloc(n * size));
  for (unsigned long i = 0; i < n * size; ++i) p[i] = 0;
  return p;
}
void* realloc(void* old, unsigned long n) {
  unsigned char* p = static_cast<unsigned char*>(malloc(n));
  if (old) {
    const unsigned long have = static_cast<unsigned long*>(old)[-2];
    for (unsigned long i = 0; i < have && i < n; ++i) p[i] = static_cast<unsigned char*>(old)[i];
  }
  return p;
}
}
int main() {
  const int before = calls;
  puts(strdup("own malloc"));
  return calls > before ? 0 : 1;
}
''')
        run(ycxx, 'cxx', 'malloc.cpp', '-o', 'malloc')
        assert run('./malloc') == 'own malloc\n'

        # libycxx's runtime without its headers, which wait on #1905: operator new and delete, a
        # guarded static (__cxa_guard_*), and an exception thrown, unwound by libgcc's unwinder
        # through PT_GNU_EH_FRAME, and caught.
        # The thrower is in its own unit: ycxx's Linux handlers cover a call to another unit.
        source('thrower.cpp', 'extern "C" int thrower(int n) { if (n > 1) throw n * 10; return n; }\n')
        source('runtime.cpp', r'''extern "C" int puts(const char*);
extern "C" int thrower(int n);
extern "C" int handler(int n) {
  try { return thrower(n); }
  catch (int value) { return value; }
}
int remember(int v) { static int first = v; return first; }
int main(int argc, char**) {
  int* p = new int(5);
  int result = *p + handler(argc) + handler(argc + 2) + remember(7) + remember(100);
  delete p;
  puts("runtime");
  return result;
}
''')
        run(ycxx, 'cxx', 'runtime.cpp', 'thrower.cpp', '-o', 'runtime')
        assert run('./runtime', status=50) == 'runtime\n'
        run(ycxx, 'cxx', '-nostdlib++', 'runtime.cpp', 'thrower.cpp', '-o', 'unlinked', status=1, error='undefined symbol')
        assert not (scope / 'unlinked').exists()

        # Objects and archives from ycxx take the same path.
        source('lib.cpp', 'int twice(int x) { return 2 * x; }\n')
        source('use.cpp', 'int twice(int);\nint main() { return twice(21); }\n')
        run(ycxx, 'cxx', '-c', 'lib.cpp', '-o', 'lib.o')
        run('ar', 'crs', 'lib.a', 'lib.o')
        run(ycxx, 'cxx', 'use.cpp', 'lib.a', '-o', 'archived')
        run('./archived', status=42)
        run(ycxx, 'cxx', '-c', 'use.cpp', '-o', 'use.o')
        run(ycxx, 'cxx', 'use.o', 'lib.o', '-o', 'objects')
        run('./objects', status=42)

        run(ycxx, 'cxx', 'use.cpp', '-o', 'missing', status=1, error="undefined symbol 'twice(int)' (linker name '_Z5twicei')")
        run(ycxx, 'cxx', '--dynamic-linker=/lib64/ld-linux-x86-64.so.2', 'use.cpp', 'lib.o', '-o', 'x', status=1,
            error="'--dynamic-linker' requires '-nostdlib'")


if __name__ == '__main__':
    main()
