"""Probe the host's x86-64 Linux loader for libc-free dynamic programs (#2084).

ycxx's `-nostdlib` dynamic executables have no C runtime: their `_start` calls the loader's
finalizer from `%rdx` before `exit`, as the psABI's process-initialization contract allows, so
that shared objects' destructors run. When no loaded object depends on libc, glibc 2.39's loader
(Ubuntu 24.04) leaves itself out of the namespace's object list, and its finalizer then fails an
internal consistency assertion and exits 127. glibc 2.41 (CI's `gcc:16` image) runs the same
programs correctly. A program GCC links reproduces it, so it is a host fact, not ycxx output.

`libc_free_run_env` builds such a program with the host C compiler and runs it once. On a correct
loader it returns no change. On a loader with exactly this defect it returns an `LD_PRELOAD` of a
data-only object that depends on libc, which brings the loader back into the list. libc defines
none of the tests' imports, so binding is unchanged, and the tests still check every mark, the
destructor and the exit status. Any other probe outcome fails the test.
"""

import subprocess
import sys

ASSERTION = "_dl_fini: Assertion `ns != LM_ID_BASE || i == nloaded' failed!"

LEAF = r'''
static void mark(char byte) {
    long written;
    __asm__ volatile("syscall" : "=a"(written) : "0"(1L), "D"(1L), "S"(&byte), "d"(1L)
                     : "rcx", "r11", "memory");
}
__attribute__((constructor)) static void initialize(void) { mark('L'); }
__attribute__((destructor)) static void finalize(void) { mark('F'); }
int step(int value) { mark('E'); return value; }
'''

START = r'''
int step(int);
__attribute__((used)) static void start(void (*rtld_fini)(void)) {
    int status = step(5);
    if (rtld_fini) rtld_fini();
    __asm__ volatile("syscall" :: "a"(60L), "D"((long)status));
    __builtin_unreachable();
}
__asm__(".globl _start\n_start:\n mov %rdx, %rdi\n and $-16, %rsp\n call start\n");
'''


def libc_free_run_env(cc, loader, scope, env):
    """Return the environment additions that let libc-free dynamic programs exit on this host."""
    probe = scope / 'loader-probe'
    probe.mkdir()

    def run(args, extra=None):
        return subprocess.run(args, cwd=probe, env=dict(env, **(extra or {})), capture_output=True,
                              text=True, timeout=45)

    def build(args):
        result = run([cc, *args])
        if result.returncode != 0:
            raise AssertionError(f'loader probe: {args} exited {result.returncode}\n{result.stderr}')

    (probe / 'leaf.c').write_text(LEAF)
    (probe / 'start.c').write_text(START)
    (probe / 'pin.c').write_text('int ycxx_loader_pin;\n')
    build(['-shared', '-fPIC', '-nostdlib', '-Wl,-soname,libprobe-leaf.so', 'leaf.c', '-o', 'libprobe-leaf.so'])
    build(['-nostdlib', '-no-pie', f'-Wl,--dynamic-linker={loader}', 'start.c', 'libprobe-leaf.so',
           '-o', 'probe'])
    search = {'LD_LIBRARY_PATH': str(probe)}
    result = run(['./probe'], search)
    outcome = (result.returncode, result.stdout, result.stderr)
    if outcome == (5, 'LEF', ''):
        return {}
    # by design: glibc 2.39's ld.so asserts in its finalizer when nothing depends on libc (#2084).
    if result.returncode != 127 or result.stdout != 'LE' or ASSERTION not in result.stderr:
        raise AssertionError(f'loader probe: a libc-free GCC-linked program gave {outcome!r}, expected '
                             f"(5, 'LEF', '') or the _dl_fini assertion of #2084")
    build(['-shared', '-fPIC', '-nostdlib', '-Wl,--no-as-needed', 'pin.c', '-lc', '-o', 'libpin.so'])
    preload = {'LD_PRELOAD': str(probe / 'libpin.so')}
    cured = run(['./probe'], dict(search, **preload))
    if (cured.returncode, cured.stdout, cured.stderr) != (5, 'LEF', ''):
        raise AssertionError(f'loader probe: the host ld.so asserts in _dl_fini (#2084), and preloading a '
                             f'libc dependency did not help: {cured.returncode} {cured.stdout!r} {cured.stderr!r}')
    print(f'note: host ld.so asserts in _dl_fini for programs without a libc dependency (#2084); '
          f'libc-free dynamic programs run with LD_PRELOAD={preload["LD_PRELOAD"]}', file=sys.stderr)
    return preload
