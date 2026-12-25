"""Declarative portable SDK bundle (--sdk=<dir>) and cross-target missing-header tests (#3681)."""
import json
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
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <ycxxc>", file=sys.stderr)
        return 2

    ycxx = Path(sys.argv[1])
    host_os = platform.system()
    host_arch = platform.machine().lower()
    cross_triple = "aarch64-unknown-linux-gnu" if (host_os == "Linux" and host_arch in ("x86_64", "amd64")) else "x86_64-pc-linux-gnu"
    other_triple = "x86_64-pc-linux-gnu" if cross_triple == "aarch64-unknown-linux-gnu" else "aarch64-unknown-linux-gnu"

    with tempfile.TemporaryDirectory(prefix="ycxx-sdk-bundle-") as tmp:
        td = Path(tmp)
        sdk = td / "vendor-sdk"
        (sdk / "include" / "vendor").mkdir(parents=True)
        (sdk / "lib").mkdir(parents=True)
        (sdk / "include" / "vendor" / "api.h").write_text(
            "extern \"C\" int vendor_magic(void);\n#define VENDOR_HEADER_OK 1\n",
            encoding="utf-8",
        )
        (sdk / "ycxx-sdk.json").write_text(
            json.dumps({
                "schema": 1,
                "name": "example-vendor-sdk",
                "target": cross_triple,
                "include_dirs": ["include"],
                "lib_dirs": ["lib"],
                "defines": ["VENDOR_SDK_VER=7", "VENDOR_ENABLED"],
            }),
            encoding="utf-8",
        )

        src = td / "app.cpp"
        src.write_text(
            """
#include <vendor/api.h>
static_assert(VENDOR_HEADER_OK == 1);
static_assert(VENDOR_SDK_VER == 7);
static_assert(VENDOR_ENABLED == 1);
int call_vendor() { return vendor_magic(); }
""",
            encoding="utf-8",
        )

        # 1. Compiling with --sdk=<dir> succeeds for matching cross-target.
        obj = td / "app.o"
        run_cmd([ycxx, "cxx", f"--target={cross_triple}", f"--sdk={sdk}", "-c", str(src), "-o", str(obj)])
        assert obj.is_file() and obj.stat().st_size > 0

        # 2. Target mismatch produces an actionable error.
        mismatch = run_cmd(
            [ycxx, "cxx", f"--target={other_triple}", f"--sdk={sdk}", "-c", str(src), "-o", str(td / "m.o")],
            check=False,
        )
        assert mismatch.returncode != 0, "SDK target mismatch should fail"
        assert cross_triple in mismatch.stderr and other_triple in mismatch.stderr, (
            f"expected both target triples in error, got:\n{mismatch.stderr}"
        )

        # 3. Directory missing ycxx-sdk.json produces a clear error.
        empty_sdk = td / "empty-sdk"
        empty_sdk.mkdir()
        no_manifest = run_cmd(
            [ycxx, "cxx", f"--target={cross_triple}", f"--sdk={empty_sdk}", "-c", str(src), "-o", str(td / "e.o")],
            check=False,
        )
        assert no_manifest.returncode != 0
        assert "ycxx-sdk.json" in no_manifest.stderr, f"expected manifest hint, got:\n{no_manifest.stderr}"

        # 4. Missing vendor header on cross-target without --sdk/--sysroot gives actionable help.
        missing = run_cmd(
            [ycxx, "cxx", f"--target={cross_triple}", "-c", str(src), "-o", str(td / "x.o")],
            check=False,
        )
        assert missing.returncode != 0
        assert "--sysroot=<path>" in missing.stderr and "--sdk=<bundle>" in missing.stderr, (
            f"expected cross-target --sysroot/--sdk help, got:\n{missing.stderr}"
        )

    print("sdk_bundle: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
