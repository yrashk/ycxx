"""Hosted WebAssembly WASI Preview 1 integration suite (wasm32-wasip1 and wasm64-wasip1).

Tier A runs everywhere (diagnostic & option validation).
Tier B exercises hosted wasm32-wasip1 (requires WASI sysroot, builtins, and wasm32-wasip1 libycxx).
Tier C exercises hosted wasm64-wasip1 (requires wasm64-wasip1 libycxx + libycxx-wasi-crt.a; no C sysroot).
Pass --require-hosted to fail if Tier B or Tier C cannot locate its runtime artifacts.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def read_uleb(data: bytes, pos: int) -> tuple[int, int]:
    val = 0
    shift = 0
    while True:
        b = data[pos]
        pos += 1
        val |= (b & 0x7F) << shift
        if (b & 0x80) == 0:
            return val, pos
        shift += 7


def parse_wasm_exports(wasm_path: Path) -> set[str]:
    """Read exported names from the WebAssembly Export section (section ID 7)."""
    data = wasm_path.read_bytes()
    assert data[:8] == b"\x00asm\x01\x00\x00\x00", f"{wasm_path}: bad wasm header"
    pos = 8
    exports: set[str] = set()
    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len, pos = read_uleb(data, pos)
        sec_end = pos + sec_len
        if sec_id == 7:
            count, p = read_uleb(data, pos)
            for _ in range(count):
                name_len, p = read_uleb(data, p)
                name = data[p : p + name_len].decode("utf-8")
                p += name_len
                p += 1  # kind
                _, p = read_uleb(data, p)  # index
                exports.add(name)
        pos = sec_end
    return exports


def run_cmd(cmd, *, cwd=None, stdin_text=None, env=None, check=True, timeout=60):
    proc = subprocess.run(
        [str(c) for c in cmd],
        cwd=cwd,
        input=stdin_text,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        timeout=timeout,
    )
    if check and proc.returncode != 0:
        raise AssertionError(
            f"command failed (exit {proc.returncode}): {' '.join(map(str, cmd))}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def validate_wasm(wasm_validate: str, path: Path, is_64: bool) -> None:
    cmd = [wasm_validate]
    if is_64:
        cmd.append("--enable-memory64")
    cmd.append(str(path))
    run_cmd(cmd)


def discover_runtime_dir(ycxx_path: Path, triple: str, explicit: str) -> Path | None:
    candidates: list[Path] = []
    staged = ycxx_path.resolve().parent.parent / "lib" / "ycxx" / triple
    candidates.append(staged)
    if explicit:
        candidates.append(Path(explicit))
    sibling = Path(__file__).resolve().parents[4] / "libycxx" / "build" / triple
    candidates.append(sibling)
    for cand in candidates:
        if (cand / "libycxx.a").is_file() and (cand / "libycxx-abi.a").is_file():
            return cand
    return None


def discover_libycxx_headers(ycxx_path: Path, triple: str, rt_dir: Path, explicit_src: str) -> list[str]:
    staged = ycxx_path.resolve().parent.parent / "lib" / "ycxx" / triple
    if (staged / "include" / "ycxx" / "config.hpp").is_file() and (
        staged / "generated" / "include" / "ycxx" / "generated" / "hosted_layers.hpp"
    ).is_file():
        return []
    flags: list[str] = []
    inc_candidates = []
    if explicit_src:
        inc_candidates.append(Path(explicit_src) / "include")
        inc_candidates.append(Path(explicit_src))
    inc_candidates.append(Path(__file__).resolve().parents[4] / "libycxx" / "include")
    for cand in inc_candidates:
        if (cand / "ycxx" / "config.hpp").is_file():
            flags.extend(["-isystem", str(cand)])
            break
    gen = rt_dir / "generated" / "include"
    if (gen / "ycxx" / "generated" / "hosted_layers.hpp").is_file():
        flags.extend(["-isystem", str(gen)])
    return flags


def run_tier_a(ycxx: Path, env: dict[str, str], tmp: Path) -> None:
    src = tmp / "a_main.cpp"
    src.write_text("int main() { return 0; }\n")

    # 1. Hosted wasm32-wasip1 without --sysroot uses the zero-sysroot raw WASI path (#3682):
    #    without a staged runtime it diagnoses missing libycxx / libycxx-wasi-crt.a rather than
    #    requiring --sysroot.
    out1 = tmp / "a_missing_runtime.wasm"
    p1 = run_cmd(
        [ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1", src, "-o", out1],
        env=env, check=False,
    )
    if p1.returncode != 0:
        assert ("libycxx.a" in p1.stderr or "libycxx-wasi-crt.a" in p1.stderr), p1.stderr
        assert not out1.exists()

    # 1b. Zero-sysroot wasm32-wasip1 reactor with -nostdlib++ synthesizes _initialize without
    #     needing any external sysroot (#3682).
    reactor_src = tmp / "a_reactor32.cpp"
    reactor_src.write_text('extern "C" int add32(int a, int b) { return a + b; }\n')
    out1b = tmp / "a_reactor32.wasm"
    run_cmd(
        [ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1", "-mexec-model=reactor",
         "-nostdlib++", "-Wl,--export=add32", reactor_src, "-o", out1b],
        env=env,
    )
    assert out1b.is_file() and out1b.read_bytes()[:4] == b"\x00asm", out1b

    # 2. Nonexistent --sysroot on wasm32-wasip1.
    out2 = tmp / "a_bad_sysroot.wasm"
    p2 = run_cmd(
        [ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1",
         f"--sysroot={tmp / 'no-such-sysroot'}", src, "-o", out2],
        env=env, check=False,
    )
    assert p2.returncode == 1, f"expected exit 1, got {p2.returncode}\n{p2.stderr}"
    assert ("--sysroot" in p2.stderr or "crt1" in p2.stderr) and "-nostdlib" in p2.stderr, p2.stderr
    assert not out2.exists()

    # 3. Invalid -mexec-model value.
    out3 = tmp / "a_bad_model.wasm"
    p3 = run_cmd(
        [ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1", "-mexec-model=invalid", src, "-o", out3],
        env=env, check=False,
    )
    assert p3.returncode == 1 and "-mexec-model=" in p3.stderr, p3.stderr
    assert not out3.exists()

    # 4. Unsupported -nostartfiles / -nodefaultlibs on non-Wasm target.
    for flag in ("-nostartfiles", "-nodefaultlibs"):
        p4 = run_cmd(
            [ycxx, "cxx", "--no-daemon", "--target=x86_64-pc-linux-gnu", flag, "-fsyntax-only", src],
            env=env, check=False,
        )
        assert p4.returncode == 1 and flag in p4.stderr, (flag, p4.stderr)

    # 5. Deprecated WASI target triple aliases emit -Wdeprecated warning on -E and -c,
    # respect -w / -Wno-deprecated / -Werror / -Werror=deprecated / -Wno-error=deprecated,
    # follow last-flag-wins, and keep canonical triples silent under -Werror.
    for alias, canon in (
        ("wasm32-wasi", "wasm32-wasip1"),
        ("wasm32-unknown-wasi", "wasm32-wasip1"),
        ("wasm64-wasi", "wasm64-wasip1"),
        ("wasm64-unknown-wasi", "wasm64-wasip1"),
    ):
        p_pp = run_cmd([ycxx, "cxx", "--no-daemon", f"--target={alias}", "-E", src], env=env, check=False)
        assert p_pp.returncode == 0 and "deprecated" in p_pp.stderr and canon in p_pp.stderr, (alias, p_pp)

        obj_out = tmp / f"a_dep_{alias}.o"
        p_obj = run_cmd([ycxx, "cxx", "--no-daemon", f"--target={alias}", "-c", src, "-o", obj_out], env=env, check=False)
        assert p_obj.returncode == 0 and "deprecated" in p_obj.stderr and canon in p_obj.stderr and obj_out.is_file(), (alias, p_obj)

        for quiet in (("-w",), ("-Wno-deprecated",), ("-Wno-deprecated", "-Werror")):
            p_q = run_cmd([ycxx, "cxx", "--no-daemon", f"--target={alias}", *quiet, "-E", src], env=env, check=False)
            assert p_q.returncode == 0 and p_q.stderr == "", (alias, quiet, p_q)

        for err_flags in (("-Werror",), ("-Werror=deprecated",), ("-Wno-deprecated", "-Werror=deprecated")):
            p_e = run_cmd([ycxx, "cxx", "--no-daemon", f"--target={alias}", *err_flags, "-E", src], env=env, check=False)
            assert p_e.returncode == 1 and "error:" in p_e.stderr and "deprecated" in p_e.stderr, (alias, err_flags, p_e)

        p_downgrade = run_cmd(
            [ycxx, "cxx", "--no-daemon", f"--target={alias}", "-Werror", "-Wno-error=deprecated", "-E", src],
            env=env, check=False,
        )
        assert p_downgrade.returncode == 0 and "warning:" in p_downgrade.stderr and "deprecated" in p_downgrade.stderr, (alias, p_downgrade)

        p_override = run_cmd(
            [ycxx, "cxx", "--no-daemon", f"--target={alias}", f"--target={canon}", "-Werror", "-E", src],
            env=env, check=False,
        )
        assert p_override.returncode == 0 and p_override.stderr == "", (alias, canon, p_override)

    for canon in ("wasm32-unknown-unknown", "wasm32-wasip1", "wasm64-unknown-unknown", "wasm64-wasip1"):
        p_c = run_cmd([ycxx, "cxx", "--no-daemon", f"--target={canon}", "-Werror", "-E", src], env=env, check=False)
        assert p_c.returncode == 0 and p_c.stderr == "", (canon, p_c)

    print("  Tier A (diagnostics & CLI): PASS")


def run_tier_b(
    ycxx: Path,
    wasm_validate: str,
    wasmtime: str,
    sysroot: Path,
    builtins: Path | None,
    rt_dir: Path,
    extra_hdr_flags: list[str],
    env: dict[str, str],
    tmp: Path,
) -> None:
    staged = ycxx.resolve().parent.parent / "lib" / "ycxx" / "wasm32-wasip1"
    rt_flags: list[str] = []
    if rt_dir != staged:
        rt_flags.extend([f"-L{rt_dir}"])
    if builtins is not None and not (staged / "libclang_rt.builtins.a").is_file():
        rt_flags.append(f"-L{builtins.parent}")

    def build_w32(sources, out_name: str, extra=(), triple="wasm32-wasip1", check=True):
        out = tmp / out_name
        cmd = [
            ycxx, "cxx", "--no-daemon", f"--target={triple}", f"--sysroot={sysroot}",
            "-fno-exceptions", *extra_hdr_flags, *rt_flags, *extra, *sources, "-o", out,
        ]
        proc = run_cmd(cmd, env=env, check=check)
        if check:
            validate_wasm(wasm_validate, out, is_64=False)
        return out, proc

    # 1. Entry points: 0-arg main (0 & 42), 2-arg main(argc, argv), std::exit & _Exit.
    s_zero = tmp / "b_zero.cpp"
    s_zero.write_text("int main() { return 0; }\n")
    out, _ = build_w32([s_zero], "b_zero.wasm")
    assert "_start" in parse_wasm_exports(out)
    assert run_cmd([wasmtime, out], env=env, check=False).returncode == 0

    s_42 = tmp / "b_42.cpp"
    s_42.write_text("int main() { return 42; }\n")
    out, _ = build_w32([s_42], "b_42.wasm")
    assert run_cmd([wasmtime, out], env=env, check=False).returncode == 42

    s_args = tmp / "b_args.cpp"
    s_args.write_text(
        '#include <cstdio>\n'
        'int main(int argc, char** argv) {\n'
        '  std::printf("argc=%d %s %s %s\\n", argc, argv[1], argv[2], argv[3]);\n'
        '  return 7;\n'
        '}\n'
    )
    out, _ = build_w32([s_args], "b_args.wasm")
    p = run_cmd([wasmtime, out, "alpha", "beta", "gamma"], env=env, check=False)
    assert p.returncode == 7 and p.stdout == "argc=4 alpha beta gamma\n", (p.returncode, p.stdout, p.stderr)

    s_exit = tmp / "b_exit.cpp"
    s_exit.write_text(
        '#include <cstdio>\n'
        '#include <cstdlib>\n'
        'static void on_exit() { std::puts("atexit-ran"); }\n'
        'int main(int argc, char** argv) {\n'
        '  std::atexit(on_exit);\n'
        '  if (argc > 1 && argv[1][0] == \'q\') std::_Exit(23);\n'
        '  std::exit(19);\n'
        '}\n'
    )
    out, _ = build_w32([s_exit], "b_exit.wasm")
    p_ex = run_cmd([wasmtime, out], env=env, check=False)
    assert p_ex.returncode == 19 and p_ex.stdout == "atexit-ran\n", (p_ex.returncode, p_ex.stdout)
    p_qex = run_cmd([wasmtime, out, "q"], env=env, check=False)
    assert p_qex.returncode == 23 and p_qex.stdout == "", (p_qex.returncode, p_qex.stdout)

    # 2. Environment variables.
    s_env = tmp / "b_env.cpp"
    s_env.write_text(
        '#include <cstdio>\n'
        '#include <cstdlib>\n'
        '#include <cstring>\n'
        'int main() {\n'
        '  const char* foo = std::getenv("FOO");\n'
        '  const char* empty = std::getenv("EMPTY");\n'
        '  const char* missing = std::getenv("MISSING");\n'
        '  if (!foo || std::strcmp(foo, "bar") != 0) return 1;\n'
        '  if (!empty || empty[0] != 0) return 2;\n'
        '  if (missing != nullptr) return 3;\n'
        '  std::puts("env-ok");\n'
        '  return 0;\n'
        '}\n'
    )
    out, _ = build_w32([s_env], "b_env.wasm")
    p = run_cmd([wasmtime, "--env", "FOO=bar", "--env", "EMPTY=", out], env=env)
    assert p.stdout == "env-ok\n", p.stdout

    # 3. Stdio & piped stdin/stdout/stderr.
    s_stdio = tmp / "b_stdio.cpp"
    s_stdio.write_text(
        '#include <cstdio>\n'
        'int main() {\n'
        '  char buf[64] = {};\n'
        '  if (!std::fgets(buf, sizeof(buf), stdin)) return 1;\n'
        '  std::printf("in=%s", buf);\n'
        '  std::fprintf(stderr, "err-line\\n");\n'
        '  return 0;\n'
        '}\n'
    )
    out, _ = build_w32([s_stdio], "b_stdio.wasm")
    p = run_cmd([wasmtime, out], stdin_text="hello-wasi\n", env=env)
    assert p.stdout == "in=hello-wasi\n" and p.stderr == "err-line\n", (p.stdout, p.stderr)

    # 4. File I/O via wasmtime --dir.
    work_dir = tmp / "w32_work"
    work_dir.mkdir()
    s_fio = tmp / "b_fio.cpp"
    s_fio.write_text(
        '#include <cstdio>\n'
        '#include <cstring>\n'
        'int main() {\n'
        '  FILE* f = std::fopen("/work/data.txt", "wb");\n'
        '  if (!f) return 1;\n'
        '  const char* msg = "wasi-file-payload";\n'
        '  if (std::fwrite(msg, 1, std::strlen(msg), f) != std::strlen(msg)) return 2;\n'
        '  std::fclose(f);\n'
        '  f = std::fopen("/work/data.txt", "rb");\n'
        '  if (!f) return 3;\n'
        '  std::fseek(f, 0, SEEK_END);\n'
        '  long sz = std::ftell(f);\n'
        '  std::fseek(f, 0, SEEK_SET);\n'
        '  char buf[64] = {};\n'
        '  if (sz != (long)std::strlen(msg)) return 4;\n'
        '  if (std::fread(buf, 1, (size_t)sz, f) != (size_t)sz) return 5;\n'
        '  std::fclose(f);\n'
        '  if (std::strcmp(buf, msg) != 0) return 6;\n'
        '  if (std::remove("/work/data.txt") != 0) return 7;\n'
        '  return 0;\n'
        '}\n'
    )
    out, _ = build_w32([s_fio], "b_fio.wasm")
    run_cmd([wasmtime, f"--dir={work_dir}::/work", out], env=env)
    assert not (work_dir / "data.txt").exists()

    # 5. Static constructors, destructors, and atexit LIFO order.
    s_ctors = tmp / "b_ctors.cpp"
    s_ctors.write_text(
        '#include <cstdio>\n'
        '#include <cstdlib>\n'
        '__attribute__((constructor(101))) static void c101() { std::puts("c101"); }\n'
        '__attribute__((constructor(200))) static void c200() { std::puts("c200"); }\n'
        'struct Global {\n'
        '  Global() { std::puts("global_ctor"); }\n'
        '  ~Global() { std::puts("global_dtor"); }\n'
        '} g;\n'
        'struct Local {\n'
        '  Local() { std::puts("local_ctor"); }\n'
        '  ~Local() { std::puts("local_dtor"); }\n'
        '};\n'
        'static void ax1() { std::puts("atexit_1"); }\n'
        'static void ax2() { std::puts("atexit_2"); }\n'
        'int main() {\n'
        '  std::puts("main");\n'
        '  std::atexit(ax1);\n'
        '  static Local loc;\n'
        '  std::atexit(ax2);\n'
        '  return 0;\n'
        '}\n'
    )
    out, _ = build_w32([s_ctors], "b_ctors.wasm")
    p = run_cmd([wasmtime, out], env=env)
    want_lines = ["c101", "c200", "global_ctor", "main", "local_ctor", "atexit_2", "local_dtor", "atexit_1", "global_dtor"]
    assert p.stdout.splitlines() == want_lines, (p.stdout.splitlines(), want_lines)

    # 6. C++26 standard library (vector, string, format, print, atomic, bit, span, source_location, cmath).
    s_cpp = tmp / "b_cpp26.cpp"
    s_cpp.write_text(
        '#include <atomic>\n'
        '#include <bit>\n'
        '#include <cmath>\n'
        '#include <cstdint>\n'
        '#include <format>\n'
        '#include <print>\n'
        '#include <source_location>\n'
        '#include <span>\n'
        '#include <string>\n'
        '#include <vector>\n'
        'int main() {\n'
        '  std::vector<int> v{3, 1, 4, 1, 5};\n'
        '  v.push_back(9);\n'
        '  std::string s = "wasi32-long-string-past-sso-threshold-0123456789";\n'
        '  std::atomic<int> a{40};\n'
        '  a.fetch_add(2);\n'
        '  std::span<int> sp(v.data(), v.size());\n'
        '  auto loc = std::source_location::current();\n'
        '  double root = std::sqrt(81.0);\n'
        '  std::println("n={} a={} b={:x} r={} l={}", sp.size(), a.load(), std::byteswap<std::uint16_t>(0x1234u), (int)root, loc.line());\n'
        '  return (s.size() > 40 && root == 9.0) ? 0 : 1;\n'
        '}\n'
    )
    out, _ = build_w32([s_cpp], "b_cpp26.wasm")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout.startswith("n=6 a=42 b=3412 r=9 l="), p.stdout

    # 7. Reactor model (-mexec-model=reactor).
    s_react = tmp / "b_react.cpp"
    s_react.write_text(
        'int counter = 0;\n'
        'struct Init { Init() { counter = 100; } } init;\n'
        'extern "C" __attribute__((export_name("bump"))) int bump() { return ++counter; }\n'
    )
    out, _ = build_w32([s_react], "b_react.wasm", extra=("-mexec-model=reactor",))
    exps = parse_wasm_exports(out)
    assert "_initialize" in exps and "memory" in exps and "bump" in exps and "_start" not in exps, exps
    p = run_cmd([wasmtime, "--invoke", "bump", out], env=env)
    assert p.stdout.strip() == "101", p.stdout

    # 8. -nostdlib++ (C-only succeeds; C++ operator new fails cleanly).
    s_conly = tmp / "b_conly.cpp"
    s_conly.write_text('extern "C" int puts(const char*);\nint main() { puts("c-only"); return 5; }\n')
    out, _ = build_w32([s_conly], "b_conly.wasm", extra=("-nostdlib++",))
    p = run_cmd([wasmtime, out], env=env, check=False)
    assert p.returncode == 5 and p.stdout == "c-only\n", (p.returncode, p.stdout)

    s_needcxx = tmp / "b_needcxx.cpp"
    s_needcxx.write_text("int main() { int* p = new int(1); return *p; }\n")
    out_fail, p_fail = build_w32([s_needcxx], "b_needcxx.wasm", extra=("-nostdlib++",), check=False)
    assert p_fail.returncode != 0 and "undefined symbol" in p_fail.stderr and not out_fail.exists(), p_fail.stderr

    # 9. Triple alias wasm32-wasi + multi-TU with ycxx archive -o.
    s_mod = tmp / "b_mod.cpp"
    s_mod.write_text('#include <string>\nstd::string greet(const char* who) { return std::string("hi-") + who; }\n')
    s_use = tmp / "b_use.cpp"
    s_use.write_text(
        '#include <cstdio>\n'
        '#include <string>\n'
        'std::string greet(const char* who);\n'
        'int main() { auto s = greet("alias32"); std::puts(s.c_str()); return 0; }\n'
    )
    mod_o = tmp / "b_mod.o"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm32-wasi", f"--sysroot={sysroot}",
             "-fno-exceptions", *extra_hdr_flags, "-c", s_mod, "-o", mod_o], env=env)
    mod_a = tmp / "libb_mod.a"
    run_cmd([ycxx, "archive", "-o", mod_a, mod_o], env=env)
    out, _ = build_w32([s_use, mod_a], "b_alias.wasm", triple="wasm32-wasi")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout == "hi-alias32\n", p.stdout

    # 10. Multi-TU nested static locals with destructors (regression for atexit_wrapper vector growth).
    s_sta = tmp / "b_static_a.cpp"
    s_sta.write_text(
        '#include <cstdio>\n'
        'extern const int* get_b32();\n'
        'namespace {\n'
        'struct A { int v; A() : v(10 + *get_b32()) { std::puts("initA"); } ~A() { std::puts("dtorA"); } };\n'
        '}\n'
        'const int* get_a32() { static A a; return &a.v; }\n'
    )
    s_stb = tmp / "b_static_b.cpp"
    s_stb.write_text(
        '#include <cstdio>\n'
        'namespace {\n'
        'struct B { int v; B() : v(20) { std::puts("initB"); } ~B() { std::puts("dtorB"); } };\n'
        '}\n'
        'const int* get_b32() { static B b; return &b.v; }\n'
    )
    s_stm = tmp / "b_static_main.cpp"
    s_stm.write_text(
        '#include <cstdio>\n'
        'extern const int* get_a32();\n'
        'int main() { std::printf("v=%d\\n", *get_a32()); return *get_a32() == 30 ? 0 : 1; }\n'
    )
    out, _ = build_w32([s_sta, s_stb, s_stm], "b_static_multi.wasm")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout.splitlines() == ["initB", "initA", "v=30", "dtorA", "dtorB"], p.stdout.splitlines()

    # 11. Trailing slash on --sysroot=DIR/ still discovers sibling libclang_rt-* builtins,
    # and __attribute__((export_name("main"))) on 0-arg main keeps canonical (i32, i32) -> i32 signature.
    s_exp32 = tmp / "b_exp_main.cpp"
    s_exp32.write_text('__attribute__((export_name("main"))) int main() { return 7; }\n')
    out_exp32 = tmp / "b_exp_main.wasm"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1", f"--sysroot={sysroot}/",
             "-fno-exceptions", *extra_hdr_flags, *rt_flags, s_exp32, "-o", out_exp32], env=env)
    validate_wasm(wasm_validate, out_exp32, is_64=False)
    p = run_cmd([wasmtime, out_exp32], env=env, check=False)
    assert p.returncode == 7, (p.returncode, p.stdout, p.stderr)

    # 12. [BUG-T5-B1] Earlier libc-printscan-long-double.a overrides libc.a transitive vfprintf
    # so std::snprintf("%.4Lf", ...) formats binary128 long double without trapping.
    s_ld32 = tmp / "b_ld_printf.cpp"
    s_ld32.write_text(
        '#include <cstdio>\n'
        'int main() {\n'
        '  char buf[64];\n'
        '  std::snprintf(buf, sizeof(buf), "%.4Lf", 3.14159L);\n'
        '  std::printf("PRINTF_LF=[%s]\\n", buf);\n'
        '  return 0;\n'
        '}\n'
    )
    out_ld32, _ = build_w32([s_ld32], "b_ld_printf.wasm")
    p_ld32 = run_cmd([wasmtime, out_ld32], env=env)
    assert p_ld32.stdout == "PRINTF_LF=[3.1416]\n", p_ld32.stdout

    # 13. Static archive main parity with wasm-ld: int main() extracts automatically,
    # int main(int, char**) uses -Wl,-u,__main_argc_argv, and linking app.o (defining int main())
    # against an unreferenced archive defining int main(int, char**) + conflicting symbol / static ctor
    # must NOT extract the stray member or run its static constructor.
    s_ar32_m0 = tmp / "b_ar_m0.cpp"
    s_ar32_m0.write_text('#include <cstdio>\nint main() { std::puts("from-ar32-m0"); return 42; }\n')
    s_ar32_m2 = tmp / "b_ar_m2.cpp"
    s_ar32_m2.write_text(
        '#include <cstdio>\n'
        'int main(int argc, char** argv) { (void)argv; std::printf("from-ar32-m2 argc=%d\\n", argc); return 42; }\n'
    )
    s_app32 = tmp / "b_stray_app.cpp"
    s_app32.write_text(
        '#include <cstdio>\n'
        'extern "C" int shared_sym() { return 1; }\n'
        'int main() { std::printf("APP_MAIN %d\\n", shared_sym()); return 0; }\n'
    )
    s_stray32_cf = tmp / "b_stray_conflict.cpp"
    s_stray32_cf.write_text(
        '#include <cstdio>\n'
        'extern "C" int shared_sym() { return 99; }\n'
        'struct StrayCtor { StrayCtor() { std::puts("STRAY_CTOR"); } } stray_ctor;\n'
        'int main(int argc, char** argv) { (void)argc; (void)argv; return 99; }\n'
    )
    s_stray32_nc = tmp / "b_stray_ctor.cpp"
    s_stray32_nc.write_text(
        '#include <cstdio>\n'
        'struct StrayCtor { StrayCtor() { std::puts("STRAY_CTOR"); } } stray_ctor;\n'
        'int main(int argc, char** argv) { (void)argc; (void)argv; return 99; }\n'
    )
    o_b_m0, o_b_m2 = tmp / "b_ar_m0.o", tmp / "b_ar_m2.o"
    o_b_app, o_b_cf, o_b_nc = tmp / "b_stray_app.o", tmp / "b_stray_conflict.o", tmp / "b_stray_ctor.o"
    for src, dst in (
        (s_ar32_m0, o_b_m0),
        (s_ar32_m2, o_b_m2),
        (s_app32, o_b_app),
        (s_stray32_cf, o_b_cf),
        (s_stray32_nc, o_b_nc),
    ):
        run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1", f"--sysroot={sysroot}",
                 "-fno-exceptions", *extra_hdr_flags, "-c", src, "-o", dst], env=env)
    a_b_m0, a_b_m2 = tmp / "libb_ar_m0.a", tmp / "libb_ar_m2.a"
    a_b_cf, a_b_nc = tmp / "libb_stray_cf.a", tmp / "libb_stray_nc.a"
    for arc, obj in ((a_b_m0, o_b_m0), (a_b_m2, o_b_m2), (a_b_cf, o_b_cf), (a_b_nc, o_b_nc)):
        run_cmd([ycxx, "archive", "-o", arc, obj], env=env)

    out_bm0, _ = build_w32([a_b_m0], "b_ar_m0.wasm")
    p_bm0 = run_cmd([wasmtime, out_bm0], env=env, check=False)
    assert p_bm0.returncode == 42 and p_bm0.stdout == "from-ar32-m0\n", (p_bm0.returncode, p_bm0.stdout, p_bm0.stderr)

    out_bm2, _ = build_w32([a_b_m2], "b_ar_m2.wasm", extra=("-Wl,-u,__main_argc_argv",))
    p_bm2 = run_cmd([wasmtime, "--argv0", "p32", out_bm2, "x", "y"], env=env, check=False)
    assert p_bm2.returncode == 42 and p_bm2.stdout == "from-ar32-m2 argc=3\n", (p_bm2.returncode, p_bm2.stdout, p_bm2.stderr)

    for tag_name, stray_ar in (("cf", a_b_cf), ("nc", a_b_nc)):
        out_st, _ = build_w32([o_b_app, stray_ar], f"b_stray_{tag_name}.wasm")
        p_st = run_cmd([wasmtime, out_st], env=env, check=False)
        assert p_st.returncode == 0 and p_st.stdout == "APP_MAIN 1\n" and "STRAY_CTOR" not in p_st.stdout, (
            tag_name, p_st.returncode, p_st.stdout, p_st.stderr
        )

    print("  Tier B (hosted wasm32-wasip1): PASS")


def run_tier_c(
    ycxx: Path,
    wasm_validate: str,
    wasmtime: str,
    rt_dir: Path,
    extra_hdr_flags: list[str],
    env: dict[str, str],
    tmp: Path,
) -> None:
    staged = ycxx.resolve().parent.parent / "lib" / "ycxx" / "wasm64-wasip1"
    rt_flags = [] if rt_dir == staged else [f"-L{rt_dir}"]

    def build_w64(sources, out_name: str, extra=(), triple="wasm64-wasip1", check=True):
        out = tmp / out_name
        cmd = [
            ycxx, "cxx", "--no-daemon", f"--target={triple}",
            "-ffreestanding", "-fno-exceptions", *extra_hdr_flags, *rt_flags, *extra, *sources, "-o", out,
        ]
        proc = run_cmd(cmd, env=env, check=check)
        if check:
            validate_wasm(wasm_validate, out, is_64=True)
        return out, proc

    # 1. LP64 checks, 0-arg main (0 & 42), 2-arg main(argc, argv).
    s_lp64 = tmp / "c_lp64.cpp"
    s_lp64.write_text(
        'static_assert(sizeof(void*) == 8 && sizeof(long) == 8);\n'
        'int main() { return 42; }\n'
    )
    out, _ = build_w64([s_lp64], "c_lp64.wasm")
    assert "_start" in parse_wasm_exports(out)
    assert run_cmd([wasmtime, out], env=env, check=False).returncode == 42

    s_args = tmp / "c_args.cpp"
    s_args.write_text(
        'static_assert(sizeof(void*) == 8);\n'
        'int main(int argc, char** argv) {\n'
        '  if (argc != 3) return 1;\n'
        '  if (argv[1][0] != \'f\' || argv[2][0] != \'b\') return 2;\n'
        '  if (argv[3] != nullptr) return 3;\n'
        '  return 11;\n'
        '}\n'
    )
    out, _ = build_w64([s_args], "c_args.wasm")
    assert run_cmd([wasmtime, out, "foo", "bar"], env=env, check=False).returncode == 11

    # 2. C++26 containers (> 64 KiB memory.grow alloc), format, print, atomic, bit, span, source_location.
    s_cpp = tmp / "c_cpp26.cpp"
    s_cpp.write_text(
        '#include <atomic>\n'
        '#include <bit>\n'
        '#include <cstdint>\n'
        '#include <format>\n'
        '#include <print>\n'
        '#include <source_location>\n'
        '#include <span>\n'
        '#include <string>\n'
        '#include <vector>\n'
        'int main() {\n'
        '  std::vector<std::uint64_t> big(12000, 7ULL);\n'
        '  std::string s = "wasm64-hosted-raw-wasi-no-clib-layer-string";\n'
        '  std::atomic<int> a{40};\n'
        '  a.fetch_add(2);\n'
        '  std::span<std::uint64_t> sp(big.data(), big.size());\n'
        '  auto loc = std::source_location::current();\n'
        '  std::println("sz={} a={} b={:x} ptr={} l={}", sp.size(), a.load(), std::byteswap<std::uint16_t>(0xabcdu), sizeof(void*), loc.line());\n'
        '  return (big.back() == 7ULL && s.size() > 30) ? 0 : 1;\n'
        '}\n'
    )
    out, _ = build_w64([s_cpp], "c_cpp26.wasm")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout.startswith("sz=12000 a=42 b=cdab ptr=8 l="), p.stdout

    # 3. Static constructors/destructors and atexit LIFO order.
    s_ctors = tmp / "c_ctors.cpp"
    s_ctors.write_text(
        '#include <cstdlib>\n'
        '#include <print>\n'
        'struct Global {\n'
        '  Global() { std::println("g64_ctor"); }\n'
        '  ~Global() { std::println("g64_dtor"); }\n'
        '} g;\n'
        'static void ax() { std::println("ax64"); }\n'
        'int main() {\n'
        '  std::println("main64");\n'
        '  std::atexit(ax);\n'
        '  return 0;\n'
        '}\n'
    )
    out, _ = build_w64([s_ctors], "c_ctors.wasm")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout.splitlines() == ["g64_ctor", "main64", "ax64", "g64_dtor"], p.stdout.splitlines()

    # 4. Reactor model (-mexec-model=reactor) with synthesized _initialize.
    s_react = tmp / "c_react.cpp"
    s_react.write_text(
        'int counter = 0;\n'
        'struct Init { Init() { counter = 200; } } init;\n'
        'extern "C" __attribute__((export_name("bump"))) int bump() { return ++counter; }\n'
    )
    out, _ = build_w64([s_react], "c_react.wasm", extra=("-mexec-model=reactor",))
    exps = parse_wasm_exports(out)
    assert "_initialize" in exps and "memory" in exps and "bump" in exps and "_start" not in exps, exps
    p = run_cmd([wasmtime, "--invoke", "bump", out], env=env)
    assert p.stdout.strip() == "201", p.stdout

    # 5. -nostdlib++: raw main succeeds with libycxx-wasi-crt.a; C++ new fails cleanly.
    s_raw = tmp / "c_raw.cpp"
    s_raw.write_text("int main() { return 17; }\n")
    out, _ = build_w64([s_raw], "c_raw.wasm", extra=("-nostdlib++",))
    assert run_cmd([wasmtime, out], env=env, check=False).returncode == 17

    s_needcxx = tmp / "c_needcxx.cpp"
    s_needcxx.write_text("int main() { int* p = new int(1); return *p; }\n")
    out_fail, p_fail = build_w64([s_needcxx], "c_needcxx.wasm", extra=("-nostdlib++",), check=False)
    assert p_fail.returncode != 0 and "undefined symbol" in p_fail.stderr and not out_fail.exists(), p_fail.stderr

    # 6. Triple alias wasm64-wasi + multi-TU with ycxx archive -o.
    s_mod = tmp / "c_mod.cpp"
    s_mod.write_text('#include <string>\nstd::string tag64() { return "alias64"; }\n')
    s_use = tmp / "c_use.cpp"
    s_use.write_text(
        '#include <print>\n'
        '#include <string>\n'
        'std::string tag64();\n'
        'int main() { std::println("{}", tag64()); return 0; }\n'
    )
    mod_o = tmp / "c_mod.o"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasi",
             "-ffreestanding", "-fno-exceptions", *extra_hdr_flags, "-c", s_mod, "-o", mod_o], env=env)
    mod_a = tmp / "libc_mod.a"
    run_cmd([ycxx, "archive", "-o", mod_a, mod_o], env=env)
    out, _ = build_w64([s_use, mod_a], "c_alias.wasm", triple="wasm64-wasi")
    p = run_cmd([wasmtime, out], env=env)
    assert p.stdout == "alias64\n", p.stdout

    # 7. Hosted wasm64-wasip1 WITHOUT -ffreestanding: <cstdio>, std::getenv, soft <cmath>, and multi-TU static locals.
    s_h64_a = tmp / "c_hosted_a.cpp"
    s_h64_a.write_text(
        '#include <cstdio>\n'
        'extern const int* get_b64();\n'
        'namespace {\n'
        'struct A64 { int v; A64() : v(10 + *get_b64()) { std::puts("initA64"); } ~A64() { std::puts("dtorA64"); } };\n'
        '}\n'
        'const int* get_a64() { static A64 a; return &a.v; }\n'
    )
    s_h64_b = tmp / "c_hosted_b.cpp"
    s_h64_b.write_text(
        '#include <cstdio>\n'
        'namespace {\n'
        'struct B64 { int v; B64() : v(20) { std::puts("initB64"); } ~B64() { std::puts("dtorB64"); } };\n'
        '}\n'
        'const int* get_b64() { static B64 b; return &b.v; }\n'
    )
    s_h64_m = tmp / "c_hosted_main.cpp"
    s_h64_m.write_text(
        '#include <cmath>\n'
        '#include <cstdio>\n'
        '#include <cstdlib>\n'
        '#include <cstring>\n'
        'extern const int* get_a64();\n'
        'int main() {\n'
        '  const char* ev = std::getenv("W64_KEY");\n'
        '  if (!ev || std::strcmp(ev, "ok=1") != 0) return 1;\n'
        '  volatile double vx = 9.0;\n'
        '  double r = std::sqrt(vx);\n'
        '  std::printf("h64=%s v=%d r=%.1f\\n", ev, *get_a64(), r);\n'
        '  std::fflush(stdout);\n'
        '  return (r > 2.999 && r < 3.001) ? 0 : 2;\n'
        '}\n'
    )
    out_h64 = tmp / "c_hosted_stdio.wasm"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1",
             "-fno-exceptions", *extra_hdr_flags, *rt_flags,
             s_h64_a, s_h64_b, s_h64_m, "-o", out_h64], env=env)
    validate_wasm(wasm_validate, out_h64, is_64=True)
    p = run_cmd([wasmtime, "--env", "W64_KEY=ok=1", out_h64], env=env)
    assert p.stdout.splitlines() == ["initB64", "initA64", "h64=ok=1 v=30 r=3.0", "dtorA64", "dtorB64"], p.stdout.splitlines()

    # 8. __attribute__((export_name("main"))) on 0-arg main links cleanly on wasm64-wasip1 & wasm64-wasi,
    # and explicit -lycxx/-lycxx-abi deduplication links cleanly without duplicating staged archives.
    s_exp64 = tmp / "c_exp_main.cpp"
    s_exp64.write_text('__attribute__((export_name("main"))) int main() { return 7; }\n')
    for tr in ("wasm64-wasip1", "wasm64-wasi"):
        out_exp64 = tmp / f"c_exp_main_{tr}.wasm"
        run_cmd([ycxx, "cxx", "--no-daemon", f"--target={tr}",
                 "-fno-exceptions", *extra_hdr_flags, *rt_flags, s_exp64, "-o", out_exp64], env=env)
        validate_wasm(wasm_validate, out_exp64, is_64=True)
        p = run_cmd([wasmtime, out_exp64], env=env, check=False)
        assert p.returncode == 7, (tr, p.returncode, p.stdout, p.stderr)

    out_lflag = tmp / "c_lflag_dedup.wasm"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1",
             "-fno-exceptions", *extra_hdr_flags, f"-L{rt_dir}",
             s_h64_a, s_h64_b, s_h64_m, "-lycxx", "-lycxx-abi", "-o", out_lflag], env=env)
    validate_wasm(wasm_validate, out_lflag, is_64=True)
    p = run_cmd([wasmtime, "--env", "W64_KEY=ok=1", out_lflag], env=env)
    assert p.stdout.splitlines() == ["initB64", "initA64", "h64=ok=1 v=30 r=3.0", "dtorA64", "dtorB64"], p.stdout.splitlines()

    # 9. User -L directory takes precedence over staged lib/ycxx/wasm64-wasip1/ defaults.
    override_dir = tmp / "c_override_lib"
    override_dir.mkdir()
    s_custom_crt = tmp / "c_custom_crt.cpp"
    s_custom_crt.write_text(
        'extern "C" [[clang::import_module("wasi_snapshot_preview1"), clang::import_name("proc_exit")]] '
        'void wasi_proc_exit(int code);\n'
        'extern "C" void _start() { wasi_proc_exit(41); }\n'
    )
    custom_crt_o = tmp / "c_custom_crt.o"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1", "-ffreestanding", "-fno-exceptions",
             "-c", s_custom_crt, "-o", custom_crt_o], env=env)
    run_cmd([ycxx, "archive", "-o", override_dir / "libycxx-wasi-crt.a", custom_crt_o], env=env)
    out_override = tmp / "c_override_crt.wasm"
    run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1", "-nostdlib++",
             f"-L{override_dir}", s_raw, "-o", out_override], env=env)
    validate_wasm(wasm_validate, out_override, is_64=True)
    p_ov = run_cmd([wasmtime, out_override], env=env, check=False)
    assert p_ov.returncode == 41, (p_ov.returncode, p_ov.stdout, p_ov.stderr)

    # 10. [BUG-T5-A3] Hosted wasm64-wasip1 extracts int main() and int main(int, char**) from static
    # archives (alone and with helper.o), and diagnoses missing main() instead of silently exiting 0.
    s_ar_m0 = tmp / "c_ar_m0.cpp"
    s_ar_m0.write_text('#include <cstdio>\nint main() { std::puts("from-ar-m0"); return 42; }\n')
    s_ar_m2 = tmp / "c_ar_m2.cpp"
    s_ar_m2.write_text(
        '#include <cstdio>\n'
        'int ar_helper();\n'
        'int main(int argc, char** argv) { (void)argv; std::printf("from-ar-m2 argc=%d h=%d\\n", argc, ar_helper()); return 42; }\n'
    )
    s_ar_h = tmp / "c_ar_h.cpp"
    s_ar_h.write_text('int ar_helper() { return 9; }\n')
    o_m0, o_m2, o_h = tmp / "c_ar_m0.o", tmp / "c_ar_m2.o", tmp / "c_ar_h.o"
    for src, dst in ((s_ar_m0, o_m0), (s_ar_m2, o_m2), (s_ar_h, o_h)):
        run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1",
                 "-fno-exceptions", *extra_hdr_flags, "-c", src, "-o", dst], env=env)
    a_m0, a_m2 = tmp / "libc_ar_m0.a", tmp / "libc_ar_m2.a"
    run_cmd([ycxx, "archive", "-o", a_m0, o_m0], env=env)
    run_cmd([ycxx, "archive", "-o", a_m2, o_m2], env=env)

    out_am0, _ = build_w64([a_m0], "c_ar_m0.wasm")
    p_am0 = run_cmd([wasmtime, out_am0], env=env, check=False)
    assert p_am0.returncode == 42 and p_am0.stdout == "from-ar-m0\n", (p_am0.returncode, p_am0.stdout, p_am0.stderr)

    out_am2, _ = build_w64([o_h, a_m2], "c_ar_m2.wasm")
    p_am2 = run_cmd([wasmtime, "--argv0", "p64", out_am2, "x", "y"], env=env, check=False)
    assert p_am2.returncode == 42 and p_am2.stdout == "from-ar-m2 argc=3 h=9\n", (p_am2.returncode, p_am2.stdout, p_am2.stderr)

    out_nomain, p_nomain = build_w64([o_h], "c_nomain.wasm", check=False)
    assert p_nomain.returncode != 0 and "main" in p_nomain.stderr and not out_nomain.exists(), p_nomain.stderr

    # 11. Linking app.o (defining int main()) against an unreferenced archive defining
    # int main(int, char**) + conflicting symbol / static ctor must NOT extract the stray member.
    s_app64 = tmp / "c_stray_app.cpp"
    s_app64.write_text(
        '#include <cstdio>\n'
        'extern "C" int shared_sym() { return 1; }\n'
        'int main() { std::printf("APP_MAIN %d\\n", shared_sym()); return 0; }\n'
    )
    s_stray64_cf = tmp / "c_stray_conflict.cpp"
    s_stray64_cf.write_text(
        '#include <cstdio>\n'
        'extern "C" int shared_sym() { return 99; }\n'
        'struct StrayCtor { StrayCtor() { std::puts("STRAY_CTOR"); } } stray_ctor;\n'
        'int main(int argc, char** argv) { (void)argc; (void)argv; return 99; }\n'
    )
    s_stray64_nc = tmp / "c_stray_ctor.cpp"
    s_stray64_nc.write_text(
        '#include <cstdio>\n'
        'struct StrayCtor { StrayCtor() { std::puts("STRAY_CTOR"); } } stray_ctor;\n'
        'int main(int argc, char** argv) { (void)argc; (void)argv; return 99; }\n'
    )
    o_c_app, o_c_cf, o_c_nc = tmp / "c_stray_app.o", tmp / "c_stray_conflict.o", tmp / "c_stray_ctor.o"
    for src, dst in ((s_app64, o_c_app), (s_stray64_cf, o_c_cf), (s_stray64_nc, o_c_nc)):
        run_cmd([ycxx, "cxx", "--no-daemon", "--target=wasm64-wasip1",
                 "-fno-exceptions", *extra_hdr_flags, "-c", src, "-o", dst], env=env)
    a_c_cf, a_c_nc = tmp / "libc_stray_cf.a", tmp / "libc_stray_nc.a"
    run_cmd([ycxx, "archive", "-o", a_c_cf, o_c_cf], env=env)
    run_cmd([ycxx, "archive", "-o", a_c_nc, o_c_nc], env=env)
    for tag_name, stray_ar in (("cf", a_c_cf), ("nc", a_c_nc)):
        out_st64, _ = build_w64([o_c_app, stray_ar], f"c_stray_{tag_name}.wasm")
        p_st64 = run_cmd([wasmtime, out_st64], env=env, check=False)
        assert p_st64.returncode == 0 and p_st64.stdout == "APP_MAIN 1\n" and "STRAY_CTOR" not in p_st64.stdout, (
            tag_name, p_st64.returncode, p_st64.stdout, p_st64.stderr
        )

    print("  Tier C (hosted wasm64-wasip1): PASS")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--ycxx", required=True)
    ap.add_argument("--wasm-validate", required=True)
    ap.add_argument("--wasmtime", required=True)
    ap.add_argument("--wasi-sysroot", default="")
    ap.add_argument("--wasi-builtins", default="")
    ap.add_argument("--libycxx-wasm32", default="")
    ap.add_argument("--libycxx-wasm64", default="")
    ap.add_argument("--libycxx-source", default="")
    ap.add_argument("--require-hosted", action="store_true")
    args = ap.parse_args()

    ycxx = Path(args.ycxx).resolve()
    env = dict(os.environ, YCXX_NO_DAEMON="1", LC_ALL="C")

    with tempfile.TemporaryDirectory(prefix="ycxx-wasi-hosted-") as td:
        tmp = Path(td)
        run_tier_a(ycxx, env, tmp)

        skipped = []
        sysroot = Path(args.wasi_sysroot) if args.wasi_sysroot else None
        builtins = Path(args.wasi_builtins) if args.wasi_builtins and Path(args.wasi_builtins).is_file() else None
        rt32 = discover_runtime_dir(ycxx, "wasm32-wasip1", args.libycxx_wasm32)
        if sysroot and (sysroot / "lib" / "wasm32-wasip1" / "libc.a").is_file() and rt32 is not None:
            hdr32 = discover_libycxx_headers(ycxx, "wasm32-wasip1", rt32, args.libycxx_source)
            run_tier_b(ycxx, args.wasm_validate, args.wasmtime, sysroot, builtins, rt32, hdr32, env, tmp)
        else:
            msg = "Tier B (wasm32-wasip1) SKIPPED: missing WASI sysroot or wasm32-wasip1 libycxx runtime"
            print(f"  {msg}")
            skipped.append(msg)

        rt64 = discover_runtime_dir(ycxx, "wasm64-wasip1", args.libycxx_wasm64)
        if rt64 is not None and (rt64 / "libycxx-wasi-crt.a").is_file():
            hdr64 = discover_libycxx_headers(ycxx, "wasm64-wasip1", rt64, args.libycxx_source)
            run_tier_c(ycxx, args.wasm_validate, args.wasmtime, rt64, hdr64, env, tmp)
        else:
            msg = "Tier C (wasm64-wasip1) SKIPPED: missing wasm64-wasip1 libycxx runtime or libycxx-wasi-crt.a"
            print(f"  {msg}")
            skipped.append(msg)

        if args.require_hosted and skipped:
            sys.stderr.write("unit.wasm_wasi_hosted: --require-hosted failed:\n" + "\n".join(skipped) + "\n")
            return 1

    print("unit.wasm_wasi_hosted: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
