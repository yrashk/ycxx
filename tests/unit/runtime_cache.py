"""Unit tests for `ycxx runtime` and per-target runtime cache discovery (#3677)."""

from pathlib import Path
import os
import subprocess
import sys
import tempfile


def run(args: list[str], env: dict[str, str], check: bool = True) -> subprocess.CompletedProcess[str]:
    p = subprocess.run(args, env=env, capture_output=True, text=True, timeout=60)
    if check and p.returncode != 0:
        raise AssertionError(f"command failed ({p.returncode}): {args}\nstdout:\n{p.stdout}\nstderr:\n{p.stderr}")
    return p


def main() -> None:
    ycxx = sys.argv[1]
    with tempfile.TemporaryDirectory(prefix="ycxx-runtime-cache-") as td:
        root = Path(td)
        cache_dir = root / "cache"
        src_dir = root / "src"
        src_dir.mkdir()
        env = dict(os.environ)
        env["YCXX_RUNTIME_CACHE_DIR"] = str(cache_dir)

        # 1. Help and path queries.
        h = run([ycxx, "runtime", "--help"], env)
        assert "prewarm" in h.stdout and "YCXX_RUNTIME_CACHE_DIR" in h.stdout, h.stdout

        p_root = run([ycxx, "runtime", "path"], env)
        assert p_root.stdout.strip() == str(cache_dir), p_root.stdout

        p_w64 = run([ycxx, "runtime", "path", "--target=wasm64-wasip1"], env)
        assert p_w64.stdout.strip() == str(cache_dir / "wasm64-wasip1"), p_w64.stdout

        # 2. Initial status reports missing.
        st0 = run([ycxx, "runtime", "status", "--target=wasm64-wasip1"], env)
        assert "wasm64-wasip1" in st0.stdout and "missing" in st0.stdout, st0.stdout

        # 3. Build a minimal wasm64-wasip1 CRT archive and prewarm it into the runtime cache.
        crt_cpp = src_dir / "crt.cpp"
        crt_cpp.write_text('extern "C" void _start() {}\n')
        crt_o = src_dir / "crt.o"
        run([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1", "-c", str(crt_cpp), "-o", str(crt_o)], env)
        staging = root / "prebuilt"
        staging.mkdir()
        run([ycxx, "archive", "-o", str(staging / "libycxx-wasi-crt.a"), str(crt_o)], env)

        pre = run([ycxx, "runtime", "prewarm", "--target=wasm64-wasip1", f"--from={staging}"], env)
        assert "prewarmed wasm64-wasip1" in pre.stdout, pre.stdout
        assert (cache_dir / "wasm64-wasip1" / "libycxx-wasi-crt.a").is_file()
        assert (cache_dir / "wasm64-wasip1" / "ycxx-runtime-stamp").is_file()

        st1 = run([ycxx, "runtime", "status", "--target=wasm64-wasip1"], env)
        assert "cached" in st1.stdout and "wasi-crt=yes" in st1.stdout, st1.stdout

        # 4. Hosted wasm64-wasip1 link discovers cached libycxx-wasi-crt.a automatically with no -L.
        main_cpp = src_dir / "main.cpp"
        main_cpp.write_text("int main() { return 0; }\n")
        out_wasm = root / "app.wasm"
        run([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1", "-nostdlib++",
             str(main_cpp), "-o", str(out_wasm)], env)
        assert out_wasm.is_file() and out_wasm.read_bytes()[:4] == b"\x00asm", out_wasm

        # 5. Clean removes the cached target directory.
        run([ycxx, "runtime", "clean", "--target=wasm64-wasip1"], env)
        assert not (cache_dir / "wasm64-wasip1").exists()
        st2 = run([ycxx, "runtime", "status", "--target=wasm64-wasip1"], env)
        assert "missing" in st2.stdout, st2.stdout


if __name__ == "__main__":
    main()
