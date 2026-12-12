"""Zero-libc static Linux target (x86_64-linux-ycxx and aarch64-linux-ycxx) pipeline tests (#3678).

Cross-compilation and ELF structure checks run on every host without a sysroot or -nostdlib.
Native execution checks run when the host OS is Linux and the host architecture matches the target.
"""
import platform
import struct
import subprocess
import sys
import tempfile
from pathlib import Path


EM_X86_64 = 62
EM_AARCH64 = 183
ET_EXEC = 2
PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3


def run_cmd(cmd, *, env=None, check=True):
    proc = subprocess.run(
        [str(c) for c in cmd],
        env=env,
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


def check_static_elf64(path: Path, expected_machine: int) -> None:
    data = path.read_bytes()
    assert len(data) >= 64, f"{path}: too small for ELF64 header ({len(data)} bytes)"
    assert data[:4] == b"\x7fELF", f"{path}: bad ELF magic"
    assert data[4] == 2, f"{path}: expected ELFCLASS64, got {data[4]}"
    assert data[5] == 1, f"{path}: expected ELFDATA2LSB, got {data[5]}"
    e_type, e_machine = struct.unpack_from("<HH", data, 16)
    assert e_type == ET_EXEC, f"{path}: expected ET_EXEC ({ET_EXEC}), got {e_type}"
    assert e_machine == expected_machine, (
        f"{path}: expected e_machine {expected_machine}, got {e_machine}"
    )
    e_phoff, = struct.unpack_from("<Q", data, 32)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    assert e_phnum > 0, f"{path}: expected at least one program header"

    pt_types = []
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, = struct.unpack_from("<I", data, off)
        pt_types.append(p_type)

    assert PT_LOAD in pt_types, f"{path}: missing PT_LOAD segment"
    assert PT_INTERP not in pt_types, f"{path}: static linux-ycxx binary must not have PT_INTERP"
    assert PT_DYNAMIC not in pt_types, f"{path}: static linux-ycxx binary must not have PT_DYNAMIC"


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <ycxxc>", file=sys.stderr)
        return 2

    ycxx = Path(sys.argv[1])
    host_os = platform.system()
    host_arch = platform.machine().lower()
    is_linux_x86_64 = host_os == "Linux" and host_arch in ("x86_64", "amd64")
    is_linux_aarch64 = host_os == "Linux" and host_arch in ("aarch64", "arm64")

    with tempfile.TemporaryDirectory(prefix="ycxx-linux-ycxx-") as tmp:
        td = Path(tmp)
        src = td / "main.cpp"
        src.write_text(
            """
#ifndef __ycxx_linux__
#error "expected __ycxx_linux__ for *-linux-ycxx"
#endif
#ifndef __linux__
#error "expected __linux__ for *-linux-ycxx"
#endif
#if __has_include(<gnu/stubs.h>)
#error "host glibc /usr/include must not be in the search path for *-linux-ycxx"
#endif

static int init_val = 0;

struct Init {
  Init() { init_val = 17; }
};

static Init g_init;

static bool str_eq(const char* a, const char* b) {
  while (*a && *b) {
    if (*a != *b) return false;
    ++a;
    ++b;
  }
  return *a == *b;
}

int main(int argc, char** argv) {
  int code = init_val;
  if (argc >= 2 && str_eq(argv[1], "hello")) code += 10;
  if (argc >= 3 && str_eq(argv[2], "world")) code += 15;
  return code;
}
""",
            encoding="utf-8",
        )

        for triple, machine, can_run in (
            ("x86_64-linux-ycxx", EM_X86_64, is_linux_x86_64),
            ("aarch64-linux-ycxx", EM_AARCH64, is_linux_aarch64),
        ):
            out = td / f"app_{triple}"
            run_cmd([ycxx, "cxx", f"--target={triple}", str(src), "-o", str(out)])
            check_static_elf64(out, machine)

            if can_run:
                proc = run_cmd([str(out), "hello", "world"], check=False)
                expected = 17 + 10 + 15
                assert proc.returncode == expected, (
                    f"{triple}: expected exit code {expected}, got {proc.returncode}\n"
                    f"stdout: {proc.stdout}\nstderr: {proc.stderr}"
                )

    print("linux_ycxx_static: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
