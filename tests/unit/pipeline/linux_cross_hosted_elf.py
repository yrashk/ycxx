"""Zero-sysroot hosted dynamic Linux ELF cross-linking via in-memory ABI manifests (#3700).

Verifies on every host that `ycxx cxx --target=<cross-linux>.<ver> src.cpp -o app` (without -c,
-nostdlib, or --sysroot) produces a dynamically linked ELF64 executable with PT_INTERP,
DT_NEEDED libc.so.6, and GLIBC_* version tags, and enforces glibc symbol-version minimums.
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
PT_DYNAMIC = 2
PT_INTERP = 3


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


def check_dynamic_elf64(path: Path, expected_machine: int, interp: bytes, ver: bytes) -> None:
    data = path.read_bytes()
    assert len(data) >= 64 and data[:4] == b"\x7fELF", f"{path}: not an ELF file"
    assert data[4] == 2 and data[5] == 1, f"{path}: expected ELF64 LSB"
    e_type, e_machine = struct.unpack_from("<HH", data, 16)
    assert e_type == ET_EXEC, f"{path}: expected ET_EXEC, got {e_type}"
    assert e_machine == expected_machine, f"{path}: expected e_machine {expected_machine}, got {e_machine}"
    e_phoff, = struct.unpack_from("<Q", data, 32)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    pt_types = [struct.unpack_from("<I", data, e_phoff + i * e_phentsize)[0] for i in range(e_phnum)]
    assert PT_INTERP in pt_types, f"{path}: missing PT_INTERP"
    assert PT_DYNAMIC in pt_types, f"{path}: missing PT_DYNAMIC"
    assert interp in data, f"{path}: missing interpreter {interp!r}"
    assert b"libc.so.6" in data, f"{path}: missing DT_NEEDED libc.so.6"
    assert ver in data, f"{path}: missing version tag {ver!r}"


def main() -> int:
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <ycxxc>", file=sys.stderr)
        return 2

    ycxx = Path(sys.argv[1])
    host_os = platform.system()
    host_arch = platform.machine().lower()

    cross_targets = []
    if not (host_os == "Linux" and host_arch in ("x86_64", "amd64")):
        cross_targets.append(("x86_64-linux-gnu", EM_X86_64, b"/lib64/ld-linux-x86-64.so.2", b"GLIBC_2.2.5"))
    if not (host_os == "Linux" and host_arch in ("aarch64", "arm64")):
        cross_targets.append(("aarch64-linux-gnu", EM_AARCH64, b"/lib/ld-linux-aarch64.so.1", b"GLIBC_2.17"))

    with tempfile.TemporaryDirectory(prefix="ycxx-cross-hosted-elf-") as tmp:
        td = Path(tmp)
        hello_src = td / "hello.cpp"
        hello_src.write_text(
            'extern "C" int puts(const char*);\n'
            'int main() { puts("hello cross"); return 0; }\n',
            encoding="utf-8",
        )
        rand_src = td / "rand.cpp"
        rand_src.write_text(
            'extern "C" long getrandom(void*, unsigned long, unsigned int);\n'
            'int main() { unsigned char b[4]; return (int)getrandom(b, 4, 0); }\n',
            encoding="utf-8",
        )

        for triple, machine, interp, base_ver in cross_targets:
            out = td / f"hello_{triple}"
            run_cmd([ycxx, "cxx", f"--target={triple}.2.28", str(hello_src), "-o", str(out)])
            check_dynamic_elf64(out, machine, interp, base_ver)

            # Link-time glibc version gate: getrandom requires glibc 2.25.
            fail = run_cmd(
                [ycxx, "cxx", f"--target={triple}.2.17", str(rand_src), "-o", str(td / f"r17_{triple}")],
                check=False,
            )
            assert fail.returncode != 0, f"{triple}.2.17: getrandom should fail to link"
            assert "2.25" in fail.stderr and "2.17" in fail.stderr, (
                f"{triple}.2.17: expected glibc 2.25 vs 2.17 diagnostic, got:\n{fail.stderr}"
            )

            out28 = td / f"r28_{triple}"
            run_cmd([ycxx, "cxx", f"--target={triple}.2.28", str(rand_src), "-o", str(out28)])
            check_dynamic_elf64(out28, machine, interp, b"GLIBC_2.25")

    print("linux_cross_hosted_elf: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
