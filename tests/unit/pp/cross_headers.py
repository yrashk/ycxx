"""Clean-room C23 and POSIX-subset cross-target header tests (#3680).

Verifies:
1. Zero-sysroot cross-compilation of C23 + POSIX-subset headers on every host.
2. Per-(os, arch) ABI layout tables (struct stat, timespec, pthread_mutex_t, errno/O_*/MAP_*/CLOCK_*).
3. Compile-time OS/libc availability diagnostics (glibc 2.17 vs 2.28, macOS 10.11 vs 14).
4. Explicit --sysroot precedence over bundled cross headers.
"""
import platform
import subprocess
import sys
import tempfile
from pathlib import Path


def run_cmd(cmd, *, check=True):
    proc = subprocess.run(
        [str(c) for c in cmd],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=60,
    )
    if check and proc.returncode != 0:
        raise AssertionError(
            f"command failed (exit {proc.returncode}): {' '.join(map(str, cmd))}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def main() -> int:
    if len(sys.argv) != 3:
        print(f"usage: {sys.argv[0]} <ycxxc> <resources_dir>", file=sys.stderr)
        return 2

    ycxx = Path(sys.argv[1])
    resources = Path(sys.argv[2])
    host_os = platform.system()
    host_arch = platform.machine().lower()

    with tempfile.TemporaryDirectory(prefix="ycxx-cross-headers-") as tmp:
        td = Path(tmp)

        # 1. C23 + POSIX-subset compilation and per-(os, arch) ABI layout checks.
        abi_src = td / "abi_check.cpp"
        abi_src.write_text(
            """
#include <assert.h>
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <fenv.h>
#include <inttypes.h>
#include <locale.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <uchar.h>
#include <unistd.h>
#include <wchar.h>
#include <wctype.h>

static_assert(sizeof(struct timespec) == 16);
static_assert(sizeof(struct pollfd) == 8);
static_assert(sizeof(off_t) == 8);
static_assert(sizeof(pid_t) == 4);

#if defined(__APPLE__) && defined(__aarch64__)
static_assert(sizeof(struct stat) == 144);
static_assert(sizeof(pthread_mutex_t) == 64);
static_assert(sizeof(pthread_cond_t) == 48);
static_assert(EAGAIN == 35);
static_assert(ETIMEDOUT == 60);
static_assert(O_CREAT == 0x0200);
static_assert(O_NONBLOCK == 0x0004);
static_assert(MAP_ANON == 0x1000);
static_assert(CLOCK_MONOTONIC == 6);
#elif defined(__linux__) && defined(__aarch64__)
static_assert(sizeof(struct stat) == 128);
static_assert(sizeof(pthread_mutex_t) == 48);
static_assert(sizeof(pthread_cond_t) == 48);
static_assert(EAGAIN == 11);
static_assert(ETIMEDOUT == 110);
static_assert(O_CREAT == 0100);
static_assert(O_NONBLOCK == 04000);
static_assert(MAP_ANONYMOUS == 0x20);
static_assert(CLOCK_MONOTONIC == 1);
#elif defined(__linux__) && defined(__x86_64__)
static_assert(sizeof(struct stat) == 144);
static_assert(sizeof(pthread_mutex_t) == 40);
static_assert(sizeof(pthread_cond_t) == 48);
static_assert(EAGAIN == 11);
static_assert(ETIMEDOUT == 110);
static_assert(O_CREAT == 0100);
static_assert(O_NONBLOCK == 04000);
static_assert(MAP_ANONYMOUS == 0x20);
static_assert(CLOCK_MONOTONIC == 1);
#endif

int exercise(const char* path) {
  struct stat st;
  if (stat(path, &st) != 0) return errno;
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  if (fd >= 0) close(fd);
  return (int)strlen(path);
}
""",
            encoding="utf-8",
        )

        # Zero-sysroot automatic cross-compilation for every non-native target on this host.
        cross_targets = []
        if not (host_os == "Linux" and host_arch in ("x86_64", "amd64")):
            cross_targets.append("x86_64-linux-gnu.2.28")
        if not (host_os == "Linux" and host_arch in ("aarch64", "arm64")):
            cross_targets.append("aarch64-linux-gnu.2.28")
        if host_os != "Darwin":
            cross_targets.append("arm64-apple-macos14")

        for triple in cross_targets:
            obj = td / f"abi_{triple}.o"
            run_cmd([ycxx, "cxx", f"--target={triple}", "-c", str(abi_src), "-o", str(obj)])
            assert obj.is_file() and obj.stat().st_size > 0, f"{triple}: expected object file"

        # Also verify the clean-room headers directly for all 3 targets via -nostdinc -isystem.
        for triple, res_sub in (
            ("x86_64-linux-gnu.2.28", "linux/include"),
            ("aarch64-linux-gnu.2.28", "linux/include"),
            ("arm64-apple-macos14", "common/include"),
        ):
            obj = td / f"direct_{triple}.o"
            run_cmd([
                ycxx, "cxx", f"--target={triple}", "-nostdinc",
                "-isystem", str(resources / res_sub),
                "-isystem", str(resources / "common/include"),
                "-isystem", str(resources / "cross/include"),
                "-c", str(abi_src), "-o", str(obj),
            ])
            assert obj.is_file() and obj.stat().st_size > 0, f"{triple}: direct cross header compile failed"

        # 2. Compile-time OS/libc availability diagnostics.
        glibc_src = td / "glibc_ver.cpp"
        glibc_src.write_text(
            """
#include <sys/random.h>
ssize_t f(void* buf, size_t n) { return getrandom(buf, n, 0); }
""",
            encoding="utf-8",
        )
        glibc_cross = "aarch64-linux-gnu" if host_arch in ("x86_64", "amd64") else "x86_64-linux-gnu"
        fail_glibc = run_cmd(
            [ycxx, "cxx", f"--target={glibc_cross}.2.17", "-c", str(glibc_src), "-o", str(td / "g17.o")],
            check=False,
        )
        assert fail_glibc.returncode != 0, "getrandom should fail for glibc 2.17"
        assert "getrandom requires glibc 2.25 or newer" in fail_glibc.stderr, (
            f"expected glibc 2.25 diagnostic, got:\n{fail_glibc.stderr}"
        )
        run_cmd([ycxx, "cxx", f"--target={glibc_cross}.2.28", "-c", str(glibc_src), "-o", str(td / "g28.o")])

        macos_src = td / "macos_ver.cpp"
        macos_src.write_text(
            """
#include <time.h>
int f(struct timespec* ts) { return timespec_getres(ts, TIME_UTC); }
""",
            encoding="utf-8",
        )
        fail_macos = run_cmd(
            [
                ycxx, "cxx", "--target=arm64-apple-macos12", "-nostdinc",
                "-isystem", str(resources / "common/include"),
                "-isystem", str(resources / "cross/include"),
                "-c", str(macos_src), "-o", str(td / "m12.o"),
            ],
            check=False,
        )
        assert fail_macos.returncode != 0, "timespec_getres should fail for macOS 12"
        assert "timespec_getres requires macOS 13.0 or newer" in fail_macos.stderr, (
            f"expected macOS 13.0 diagnostic, got:\n{fail_macos.stderr}"
        )
        run_cmd([
            ycxx, "cxx", "--target=arm64-apple-macos14", "-nostdinc",
            "-isystem", str(resources / "common/include"),
            "-isystem", str(resources / "cross/include"),
            "-c", str(macos_src), "-o", str(td / "m14.o"),
        ])

        # 3. Explicit --sysroot overrides bundled clean-room cross headers.
        custom_sysroot = td / "custom_sysroot"
        (custom_sysroot / "usr/include").mkdir(parents=True)
        (custom_sysroot / "usr/include/errno.h").write_text("#define YCXX_CUSTOM_SYSROOT_MARKER 42\n", encoding="utf-8")
        sysroot_src = td / "sysroot_override.cpp"
        sysroot_src.write_text(
            """
#include <errno.h>
static_assert(YCXX_CUSTOM_SYSROOT_MARKER == 42);
int marker() { return YCXX_CUSTOM_SYSROOT_MARKER; }
""",
            encoding="utf-8",
        )
        run_cmd([
            ycxx, "cxx", f"--target={glibc_cross}", f"--sysroot={custom_sysroot}",
            "-c", str(sysroot_src), "-o", str(td / "sr.o"),
        ])

        # 4. libycxx C wrapper headers (<cstdio> including std::tmpnam, <cstdlib>, <cmath>, etc.)
        # compile cleanly against the bundled clean-room cross headers on Linux and Darwin.
        cheaders_src = td / "libycxx_cheaders.cpp"
        cheaders_src.write_text(
            """
#include <cctype>
#include <cerrno>
#include <cfenv>
#include <cfloat>
#include <cinttypes>
#include <climits>
#include <clocale>
#include <cmath>
#include <csetjmp>
#include <csignal>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cuchar>
#include <cwchar>
#include <cwctype>

int hello_cross() {
  char buf[L_tmpnam];
  (void)std::tmpnam(buf);
  return std::printf("ok\\n");
}
""",
            encoding="utf-8",
        )
        run_cmd([ycxx, "cxx", f"--target={glibc_cross}", "-c", str(cheaders_src), "-o", str(td / "c_linux.o")])
        if sys.platform != "darwin":
            run_cmd([ycxx, "cxx", "--target=arm64-apple-macos14", "-c", str(cheaders_src), "-o", str(td / "c_darwin.o")])

    print("pp_cross_headers: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
