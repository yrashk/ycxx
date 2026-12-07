#!/usr/bin/env python3
"""End-to-end freestanding WebAssembly execution & ABI regression tests (wasm32 & wasm64)."""

import argparse
import hashlib
import os
import pathlib
import subprocess
import tempfile
import time


def run(cmd, cwd=None):
    proc = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if proc.returncode != 0:
        raise AssertionError(
            f"command failed ({proc.returncode}): {' '.join(map(str, cmd))}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def validate(wasm_validate, path, is_64):
    cmd = [wasm_validate]
    if is_64:
        cmd.append("--enable-memory64")
    cmd.append(str(path))
    run(cmd)


def invoke(wasmtime, path, fn, args=()):
    proc = run([wasmtime, "--invoke", fn, str(path), *(str(a) for a in args)])
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    return lines[-1] if lines else ""


def read_wasm_exports(path):
    data = path.read_bytes()
    assert data[:8] == b"\x00asm\x01\x00\x00\x00", f"bad wasm header in {path}"
    pos = 8
    def uleb():
        nonlocal pos
        val = 0
        shift = 0
        while True:
            b = data[pos]
            pos += 1
            val |= (b & 0x7F) << shift
            if (b & 0x80) == 0:
                return val
            shift += 7
    exports = set()
    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len = uleb()
        sec_end = pos + sec_len
        if sec_id == 7:  # Export section
            count = uleb()
            for _ in range(count):
                nlen = uleb()
                name = data[pos:pos + nlen].decode("utf-8")
                pos += nlen
                _kind = data[pos]
                pos += 1
                _idx = uleb()
                exports.add(name)
        pos = sec_end
    return exports


FREESTANDING_SRC = r"""
using uptr = __UINTPTR_TYPE__;
using iptr = __INTPTR_TYPE__;
using usize = __SIZE_TYPE__;

// 1. Predefined macros, _BitInt(1..128), _Complex, and constexpr signed bit-fields.
static_assert(__FLOAT128__ == 1);
static_assert(__BITINT_MAXWIDTH__ == 128);
static_assert(__GCC_HAVE_SYNC_COMPARE_AND_SWAP_1 == 1);
static_assert(__GCC_HAVE_SYNC_COMPARE_AND_SWAP_8 == 1);

static_assert(sizeof(unsigned _BitInt(1)) == 1 && alignof(unsigned _BitInt(1)) == 1);
static_assert(sizeof(_BitInt(16)) == 2 && alignof(_BitInt(16)) == 2);
static_assert(sizeof(_BitInt(65)) == 16 && alignof(_BitInt(65)) == 8);
static_assert(sizeof(_BitInt(128)) == 16 && alignof(_BitInt(128)) == 8);
static_assert(sizeof(__int128) == 16 && alignof(__int128) == 16);

struct BitIntHolder { char tag; _BitInt(128) wide; };
static_assert(sizeof(BitIntHolder) == 24 && alignof(BitIntHolder) == 8);

struct __attribute__((aligned(16))) AlignedStruct { int lanes[4]; };
static_assert(sizeof(AlignedStruct) == 16 && alignof(AlignedStruct) == 16);

static_assert(sizeof(_Complex float) == 8 && alignof(_Complex float) == 4);
static_assert(sizeof(_Complex double) == 16 && alignof(_Complex double) == 8);
static_assert(sizeof(_Complex long double) == 32 && alignof(_Complex long double) == 16);

struct SignedBf { int a : 3; char b : 3; unsigned int u : 3; };
constexpr SignedBf kBf{-1, -4, 7u};
static_assert(kBf.a == -1 && kBf.a < 0);
static_assert(kBf.b == -4 && kBf.b < 0);
static_assert(kBf.u == 7u);

// 2. Global and local alignas(16).
alignas(16) static unsigned char g_aligned_buf[64];

__attribute__((noinline)) static int check_local_align(int depth) {
  volatile unsigned char pad[5];
  alignas(16) volatile unsigned char buf[32];
  pad[0] = static_cast<unsigned char>(depth);
  buf[0] = static_cast<unsigned char>(depth + 1);
  uptr a = reinterpret_cast<uptr>(const_cast<unsigned char*>(&buf[0]));
  if ((a & 15u) != 0) __builtin_trap();
  int sub = depth > 0 ? check_local_align(depth - 1) : 0;
  if (pad[0] != static_cast<unsigned char>(depth)) __builtin_trap();
  if (buf[0] != static_cast<unsigned char>(depth + 1)) __builtin_trap();
  return sub + 1;
}

// 3. _Complex arithmetic and indirect/sret calls.
__attribute__((noinline)) static _Complex double add_c(_Complex double x, _Complex double y) {
  return x + y;
}

// 4. PMD + PMF + __builtin_bit_cast + multi-PMF signature.
struct Rec {
  int first;
  long long mid;
  int last;
  Rec(int a, long long b, int c) : first(a), mid(b), last(c) {}
  virtual int vf(int x) const { return first + last + x; }
  int nvf(int x) const { return first - last + x; }
};
struct PmfBits { uptr ptr; uptr adj; };

// 5. extern "C" function pointer conversion + reinterpret_cast<uptr>(fn_ptr).
extern "C" int ext_helper(int x);

extern "C" __attribute__((export_name("run_all"))) int run_all() {
  if ((reinterpret_cast<uptr>(g_aligned_buf) & 15u) != 0) __builtin_trap();
  if (check_local_align(6) != 7) __builtin_trap();

  // Bulk memory + Wasm FP + popcount + linear memory.
  __builtin_memset(g_aligned_buf, 0x33, 32);
  __builtin_memcpy(g_aligned_buf + 32, g_aligned_buf, 32);
  __builtin_memmove(g_aligned_buf + 8, g_aligned_buf, 16);
  if (g_aligned_buf[63] != 0x33) __builtin_trap();
  if (__builtin_popcount(0xA55Au) != 8) __builtin_trap();
  if (__builtin_popcountll(0x0001000000000080ULL) != 2) __builtin_trap();
  if (__builtin_sqrt(16.0) != 4.0) __builtin_trap();
  if (__builtin_floor(-2.25) != -3.0) __builtin_trap();
  if (__builtin_ceil(-2.25) != -2.0) __builtin_trap();
  if (__builtin_trunc(-2.75) != -2.0) __builtin_trap();
  if (__builtin_copysign(3.5, -1.0) != -3.5) __builtin_trap();

  usize pages0 = __builtin_wasm_memory_size(0);
  usize prev = __builtin_wasm_memory_grow(0, 1);
  if (prev != pages0 || __builtin_wasm_memory_size(0) != pages0 + 1) __builtin_trap();

  // _Complex
  _Complex double z1 = __builtin_complex(2.5, 3.0);
  _Complex double z2 = 4.25;
  _Complex double zs = add_c(z1, z2);
  if (__real__ zs != 6.75 || __imag__ zs != 3.0) __builtin_trap();

  // PMD & PMF
  int Rec::*pnull = nullptr;
  int Rec::*pfirst = &Rec::first;
  int Rec::*plast = &Rec::last;
  if (!(pnull == nullptr) || !(pfirst != nullptr) || !(pfirst != pnull)) __builtin_trap();
  if (__builtin_bit_cast(iptr, pnull) != static_cast<iptr>(-1)) __builtin_trap();
  if (__builtin_bit_cast(iptr, pfirst) != static_cast<iptr>(sizeof(void*))) __builtin_trap();
  Rec r{10, 20LL, 30};
  int Rec::*volatile vp = plast;
  if (r.*pfirst + r.*vp != 40) __builtin_trap();

  int (Rec::*pv)(int) const = &Rec::vf;
  PmfBits pb = __builtin_bit_cast(PmfBits, pv);
  if ((pb.adj & 1u) != 1u || pb.ptr != 0) __builtin_trap();
  if ((r.*pv)(2) != 42) __builtin_trap();

  // Function pointer from GNU ar archive + reinterpret_cast to uptr
  int (*fp)(int) = &ext_helper;
  if (reinterpret_cast<uptr>(fp) == 0) __builtin_trap();
  return fp(100);
}
"""

ARCHIVE_MEMBER_SRC = r"""
extern "C" int ext_helper(int x) { return x + 23; }
"""

MEMBER_ATTRS_SRC = r"""
typedef _BitInt(16) my_bi16;
_BitInt(16) g_bi16;

static int g_member_ctor = 0;

struct BiWidths {
  unsigned _BitInt(1) u1{};
  _BitInt(2) s2{};
  _BitInt(16) s16{};
  unsigned _BitInt(16) u16{};
  _BitInt(37) s37{};
  unsigned _BitInt(37) u37{};
  _BitInt(65) s65{};
  unsigned _BitInt(65) u65{};
  _BitInt(128) s128{};
  unsigned _BitInt(128) u128{};
  int tag = 7;
};
BiWidths g_bi_widths{};

struct BiPair { _BitInt(16) a; int b; };

struct MemberHolder {
  _BitInt(16) m_bi{};
  int g() { return 2; }
  [[clang::export_name("m_exp_cxx")]] static int f_cxx(int x) { return x + 1; }
  [[using clang: export_name("m_exp_using")]] static int f_using(int x) { return x + 2; }
  __attribute__((export_name("m_exp_gnu"))) static int f_gnu(int x) { return x + 3; }
  [[gnu::used]] static int f_used(int x) { return x + 4; }
  [[gnu::visibility("hidden")]] static int f_hidden(int x) { return x + 5; }
  static int f_ool_hidden(int x);
  static int v_ool_hidden;
  [[gnu::visibility("hidden")]] inline static int v_inl_hidden = 6;
  __attribute__((visibility("hidden"))) inline static int v_inl_hidden_gnu = 7;
  [[gnu::constructor(101)]] static void f_ctor() { g_member_ctor += 11; }
};

[[gnu::visibility("hidden")]] int MemberHolder::f_ool_hidden(int x) { return x + 8; }
[[gnu::visibility("hidden")]] int MemberHolder::v_ool_hidden = 9;

extern "C" void __wasm_call_ctors();

static int tls_counter() {
  thread_local int count = 0;
  return ++count;
}

extern "C" __attribute__((export_name("bi_zero_ret"))) _BitInt(16) bi_zero_ret() {
  _BitInt(16) x;
  x = {};
  return x;
}

extern "C" __attribute__((export_name("run_members"))) int run_members(int x) {
  __wasm_call_ctors();
  MemberHolder mh{};
  MemberHolder mh2;
  my_bi16 local_bi{};
  _BitInt(16) local_bi2;
  local_bi2 = {};
  _BitInt(37) local_bi37;
  local_bi37 = {};
  unsigned _BitInt(65) local_bi65;
  local_bi65 = {};
  _BitInt(128) local_bi128;
  local_bi128 = {};
  (void)local_bi; (void)local_bi2; (void)local_bi37; (void)local_bi65; (void)local_bi128;
  BiPair bp = BiPair{};
  BiWidths bw{};
  int t1 = tls_counter();
  int t2 = tls_counter();
  return MemberHolder::f_cxx(x) + MemberHolder::f_hidden(x) + MemberHolder::f_ool_hidden(x) +
         MemberHolder::v_ool_hidden + MemberHolder::v_inl_hidden + MemberHolder::v_inl_hidden_gnu +
         g_member_ctor + t1 * 10 + t2 + mh.g() + mh2.g() + bp.b + bw.tag + g_bi_widths.tag;
}
"""

BAD_STATIC_DATA_EXPORT_SRC = r"""
struct BadDataExport {
  [[clang::export_name("bad_var")]] static int x;
};
int BadDataExport::x = 1;
"""

BAD_FIELD_EXPORT_SRC = r"""
struct BadFieldExport {
  [[clang::export_name("bad_field")]] int x = 1;
};
"""

LARGE_AGGREGATE_SRC = r"""
struct Empty {};

template <unsigned N>
struct ByteStruct {
  unsigned char b[N];
};

static ByteStruct<65> g_src65{{4, 5, 6}};
static ByteStruct<65> g_dst65;
static ByteStruct<10500> g_src10500{{1, 2, 3}};
static ByteStruct<10500> g_dst10500;
static ByteStruct<20000> g_src20000{{9, 8, 7}};
static ByteStruct<20000> g_dst20000;

template <unsigned N>
__attribute__((noinline)) static int check_arr_zero() {
  unsigned char buf[N] = {};
  if (buf[0] != 0 || buf[N - 1] != 0) return -1;
  buf[0] = 3;
  buf[N - 1] = 7;
  return N == 1 ? (buf[0] == 7 ? 10 : -2) : (buf[0] + buf[N - 1]);
}

template <unsigned N>
__attribute__((noinline)) static int check_arr_erroneous() {
  unsigned char buf[N];
  buf[0] = 1;
  buf[N - 1] = 2;
  return buf[0] + buf[N - 1];
}

__attribute__((noinline)) static int check_volatile_20k() {
  volatile unsigned char buf[20000];
  buf[0] = 5;
  buf[19999] = 6;
  return buf[0] + buf[19999];
}

__attribute__((noinline)) static int check_aligned_96k() {
  alignas(16) volatile unsigned char buf[98304];
  buf[0] = 11;
  buf[98303] = 22;
  return buf[0] + buf[98303];
}

__attribute__((noinline)) static ByteStruct<65> make_struct65() {
  ByteStruct<65> s{};
  s.b[0] = 10;
  s.b[64] = 20;
  return s;
}

extern "C" __attribute__((export_name("test_large"))) int test_large() {
  Empty e1{}, e2{};
  e2 = e1;
  if (check_arr_zero<1>() != 10) return 1;
  if (check_arr_zero<7>() != 10) return 2;
  if (check_arr_zero<16>() != 10) return 3;
  if (check_arr_zero<17>() != 10) return 4;
  if (check_arr_zero<63>() != 10) return 5;
  if (check_arr_zero<64>() != 10) return 6;
  if (check_arr_zero<65>() != 10) return 7;
  if (check_arr_erroneous<16665>() != 3) return 8;
  if (check_arr_zero<20000>() != 10) return 9;
  if (check_arr_zero<65536>() != 10) return 10;
  if (check_volatile_20k() != 11) return 11;
  if (check_aligned_96k() != 33) return 12;

  g_src65.b[64] = 99;
  g_dst65 = g_src65;
  if (g_dst65.b[0] != 4 || g_dst65.b[64] != 99) return 13;

  g_src10500.b[10499] = 42;
  g_dst10500 = g_src10500;
  g_dst10500 = g_dst10500;
  if (g_dst10500.b[0] != 1 || g_dst10500.b[2] != 3 || g_dst10500.b[10499] != 42) return 14;

  g_src20000.b[19999] = 77;
  g_dst20000 = g_src20000;
  if (g_dst20000.b[0] != 9 || g_dst20000.b[19999] != 77) return 15;

  ByteStruct<65> r = make_struct65();
  if (r.b[0] != 10 || r.b[64] != 20) return 16;
  return 0;
}
"""

COMPACT_ZERO_20K_SRC = r"""
extern "C" __attribute__((export_name("f"))) int f() {
  unsigned char buf[20000] = {};
  buf[0] = 1;
  return buf[0] + buf[19999];
}
"""

ATEXIT_DETERMINISM_SRC = r"""
struct S { int x; ~S() {} };
namespace { struct Anon { int y; ~Anon() {} }; }
struct Outer { struct Inner { int z; ~Inner() {} }; };
template <class T> struct Box { T v; ~Box() {} };

static S g_s{1};
static Anon g_a{2};
static Outer::Inner g_i{3};
static Box<int> g_bi{4};
static Box<long> g_bl{5};

int f() {
  struct Local { int k; ~Local() {} };
  static Local l1{10};
  {
    struct Local { int k; ~Local() {} };
    static Local l2{20};
    return l1.k + l2.k;
  }
}

int g() {
  struct Local { int k; ~Local() {} };
  static Local l3{30};
  return l3.k + g_s.x + g_a.y + g_i.z + g_bi.v + static_cast<int>(g_bl.v);
}
"""

ATEXIT_SHIFT_SRC = r"""
struct A { int a; };
struct B { int b; };
struct C { int c; };
struct D { int d; ~D() {} };
int shift_entities(A x, B y, C z) {
  static D d{1};
  return x.a + y.b + z.c + d.d;
}
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ycxx", required=True)
    ap.add_argument("--ar", required=True)
    ap.add_argument("--wasm-validate", required=True)
    ap.add_argument("--wasmtime", required=True)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory(prefix="ycxx_wasm_freestanding_") as td:
        tmp = pathlib.Path(td)
        main_src = tmp / "main.cpp"
        lib_src = tmp / "helper.cpp"
        main_src.write_text(FREESTANDING_SRC)
        lib_src.write_text(ARCHIVE_MEMBER_SRC)

        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            main_o = tmp / f"main_{tag}.o"
            lib_o = tmp / f"helper_{tag}.o"
            lib_a = tmp / f"libhelper_{tag}.a"
            out_wasm = tmp / f"prog_{tag}.wasm"

            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-ffreestanding", "-fno-rtti", "-fno-exceptions",
                "-c", str(main_src), "-o", str(main_o),
            ])
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-ffreestanding", "-fno-rtti", "-fno-exceptions",
                "-c", str(lib_src), "-o", str(lib_o),
            ])
            # Indexless GNU ar archive (binutils ar omits `/` for Wasm objects).
            run([args.ar, "rcs", str(lib_a), str(lib_o)])
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_all", "-Wl,-z,stack-size=131072",
                str(main_o), str(lib_a), "-o", str(out_wasm),
            ])
            validate(args.wasm_validate, out_wasm, is_64)
            got = invoke(args.wasmtime, out_wasm, "run_all")
            assert got == "123", f"{triple}: expected 123, got {got!r}"

            # Also verify `ycxx archive -o` + `-L`/`-l` archive resolution.
            libdir = tmp / f"lib_{tag}"
            libdir.mkdir(exist_ok=True)
            ycxx_lib_a = libdir / "libhelper.a"
            out_l_wasm = tmp / f"prog_l_{tag}.wasm"
            run([args.ycxx, "archive", "-o", str(ycxx_lib_a), str(lib_o)])
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_all",
                str(main_o), f"-L{libdir}", "-lhelper", "-o", str(out_l_wasm),
            ])
            validate(args.wasm_validate, out_l_wasm, is_64)
            got_l = invoke(args.wasmtime, out_l_wasm, "run_all")
            assert got_l == "123", f"{triple} (-L/-l): expected 123, got {got_l!r}"

            # Verify leading class member attributes (export_name, used, hidden on inline/OOL,
            # constructor), _BitInt value-init (widths 1..128), and block-scope thread_local.
            mem_src = tmp / "members.cpp"
            mem_src.write_text(MEMBER_ATTRS_SRC)
            mem_wasm = tmp / f"members_{tag}.wasm"
            mem_all_wasm = tmp / f"members_all_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export-dynamic",
                str(mem_src), "-o", str(mem_wasm),
            ])
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export-all",
                str(mem_src), "-o", str(mem_all_wasm),
            ])
            validate(args.wasm_validate, mem_wasm, is_64)
            validate(args.wasm_validate, mem_all_wasm, is_64)
            exports = read_wasm_exports(mem_wasm)
            exports_all = read_wasm_exports(mem_all_wasm)
            for name in ("m_exp_cxx", "m_exp_using", "m_exp_gnu", "run_members", "bi_zero_ret", "_ZN12MemberHolder6f_usedEi"):
                assert name in exports, f"{triple}: missing expected export {name!r} in {sorted(exports)}"
            for hidden_name in (
                "_ZN12MemberHolder8f_hiddenEi",
                "_ZN12MemberHolder12f_ool_hiddenEi",
                "_ZN12MemberHolder12v_ool_hiddenE",
                "_ZN12MemberHolder12v_inl_hiddenE",
                "_ZN12MemberHolder16v_inl_hidden_gnuE",
            ):
                assert hidden_name not in exports, (
                    f"{triple}: hidden member {hidden_name!r} was exported under --export-dynamic: {sorted(exports)}"
                )
                assert hidden_name in exports_all, (
                    f"{triple}: hidden member {hidden_name!r} missing under --export-all: {sorted(exports_all)}"
                )
            assert invoke(args.wasmtime, mem_wasm, "m_exp_cxx", (10,)) == "11"
            assert invoke(args.wasmtime, mem_wasm, "m_exp_using", (10,)) == "12"
            assert invoke(args.wasmtime, mem_wasm, "m_exp_gnu", (10,)) == "13"
            assert invoke(args.wasmtime, mem_wasm, "_ZN12MemberHolder6f_usedEi", (10,)) == "14"
            assert invoke(args.wasmtime, mem_wasm, "bi_zero_ret") == "0"
            # (10+1) + (10+5) + (10+8) + 9 + 6 + 7 + 11 + (1*10 + 2) + 2 + 2 + 0 + 7 + 7 = 107
            assert invoke(args.wasmtime, mem_wasm, "run_members", (10,)) == "107"

            # Verify export_name on class static and non-static data members is rejected cleanly.
            for bad_tag, bad_code in (
                ("static_data", BAD_STATIC_DATA_EXPORT_SRC),
                ("field", BAD_FIELD_EXPORT_SRC),
            ):
                bad_src = tmp / f"bad_{bad_tag}_export.cpp"
                bad_src.write_text(bad_code)
                bad_o = tmp / f"bad_{bad_tag}_export_{tag}.o"
                bad_proc = subprocess.run(
                    [args.ycxx, "cxx", "--no-daemon", f"--target={triple}", "-c", str(bad_src), "-o", str(bad_o)],
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                )
                assert bad_proc.returncode != 0, f"{triple}: expected export_name on {bad_tag} to fail"

        # Verify hosted WASI diagnostics on missing sysroot and keep -c / -nostdlib freestanding WASI working.
        missing_sysroot = tmp / "no_such_sysroot"
        hosted_bad = tmp / "hosted_missing_sysroot.wasm"
        proc = subprocess.run(
            [args.ycxx, "cxx", "--no-daemon", "--target=wasm32-wasip1",
             f"--sysroot={missing_sysroot}", str(lib_src), "-o", str(hosted_bad)],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
        )
        assert proc.returncode != 0, "wasm32-wasip1: expected missing sysroot to fail"
        assert ("--sysroot" in proc.stderr or "crt1" in proc.stderr) and "-nostdlib" in proc.stderr, (
            f"wasm32-wasip1: unexpected diagnostic:\n{proc.stderr}"
        )
        assert not hosted_bad.exists(), "wasm32-wasip1: failed link must not leave output file"

        for triple, is_64 in [("wasm32-wasip1", False), ("wasm64-wasip1", True)]:
            tag = "wasm64_wasi" if is_64 else "wasm32_wasi"

            wasi_o = tmp / f"helper_{tag}.o"
            wasi_wasm = tmp / f"helper_{tag}.wasm"
            run([args.ycxx, "cxx", "--no-daemon", f"--target={triple}", "-c", str(lib_src), "-o", str(wasi_o)])
            validate(args.wasm_validate, wasi_o, is_64)
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=ext_helper",
                str(wasi_o), "-o", str(wasi_wasm),
            ])
            validate(args.wasm_validate, wasi_wasm, is_64)
            got_w = invoke(args.wasmtime, wasi_wasm, "ext_helper", (100,))
            assert got_w == "123", f"{triple} (-nostdlib): expected 123, got {got_w!r}"

        # Verify large local byte arrays and large trivial byte-aligned struct copies emit compact,
        # valid WebAssembly (well below Wasm's 50,000-local limit) and execute accurately.
        large_src = tmp / "large_agg.cpp"
        large_src.write_text(LARGE_AGGREGATE_SRC)
        compact_src = tmp / "compact_zero_20k.cpp"
        compact_src.write_text(COMPACT_ZERO_20K_SRC)
        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            compact_o = tmp / f"compact_zero_20k_{tag}.o"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(compact_src), "-o", str(compact_o),
            ])
            validate(args.wasm_validate, compact_o, is_64)
            compact_size = compact_o.stat().st_size
            assert compact_size < 4096, f"{triple}: 20 KiB zero-init .o bloated to {compact_size} bytes"

            large_o = tmp / f"large_agg_{tag}.o"
            large_wasm = tmp / f"large_agg_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(large_src), "-o", str(large_o),
            ])
            validate(args.wasm_validate, large_o, is_64)
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,-z,stack-size=131072", "-Wl,--export=test_large",
                str(large_o), "-o", str(large_wasm),
            ])
            validate(args.wasm_validate, large_wasm, is_64)
            got_large = invoke(args.wasmtime, large_wasm, "test_large")
            assert got_large == "0", f"{triple} (large aggregates): expected 0, got {got_large!r}"

        # Verify Wasm .o determinism across consecutive cold runs and cold-vs-resident daemon runs
        # for TUs with static-local & global destructors (including duplicate local class names).
        work_dir = tmp / "daemon_work"
        rt_dir = tmp / "daemon_rt"
        work_dir.mkdir(mode=0o700)
        rt_dir.mkdir(mode=0o700)
        det_src = work_dir / "atexit_det.cpp"
        det_src.write_text(ATEXIT_DETERMINISM_SRC)
        shift_src = work_dir / "atexit_shift.cpp"
        shift_src.write_text(ATEXIT_SHIFT_SRC)
        daemon_env = dict(os.environ)
        daemon_env["XDG_RUNTIME_DIR"] = str(rt_dir)
        daemon_proc = subprocess.Popen(
            [args.ycxx, "daemon", "--root", str(work_dir), "--idle-exit", "60"],
            env=daemon_env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            ready = False
            for _ in range(50):
                st = subprocess.run(
                    [args.ycxx, "ctl", "status", "--root", str(work_dir)],
                    env=daemon_env,
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
                if st.returncode == 0:
                    ready = True
                    break
                time.sleep(0.1)
            assert ready, "isolated probe daemon did not become ready"

            def sha256_of(path):
                return hashlib.sha256(path.read_bytes()).hexdigest()

            for triple, is_64 in [
                ("wasm32-unknown-unknown", False),
                ("wasm64-unknown-unknown", True),
                ("wasm32-wasip1", False),
                ("wasm64-wasip1", True),
            ]:
                tag = triple.replace("-", "_")
                cold1 = tmp / f"det_c1_{tag}.o"
                cold2 = tmp / f"det_c2_{tag}.o"
                shift_o = tmp / f"det_shift_{tag}.o"
                warm1 = tmp / f"det_w1_{tag}.o"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-std=c++26", "-fno-exceptions", "-fno-rtti",
                    "-c", str(det_src), "-o", str(cold1),
                ])
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-std=c++26", "-fno-exceptions", "-fno-rtti",
                    "-c", str(det_src), "-o", str(cold2),
                ])
                # Compile a different TU in the resident daemon first to shift internal EntityIds.
                p_shift = subprocess.run(
                    [
                        args.ycxx, "cxx", "--daemon=require", f"--target={triple}",
                        "-std=c++26", "-fno-exceptions", "-fno-rtti",
                        "-c", str(shift_src), "-o", str(shift_o),
                    ],
                    env=daemon_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                )
                assert p_shift.returncode == 0, f"{triple} daemon shift failed:\n{p_shift.stderr}"
                p_warm = subprocess.run(
                    [
                        args.ycxx, "cxx", "--daemon=require", f"--target={triple}",
                        "-std=c++26", "-fno-exceptions", "-fno-rtti",
                        "-c", str(det_src), "-o", str(warm1),
                    ],
                    env=daemon_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                )
                assert p_warm.returncode == 0, f"{triple} daemon det failed:\n{p_warm.stderr}"
                validate(args.wasm_validate, cold1, is_64)
                h_c1, h_c2, h_w1 = sha256_of(cold1), sha256_of(cold2), sha256_of(warm1)
                assert h_c1 == h_c2, f"{triple}: non-deterministic cold .o ({h_c1} != {h_c2})"
                assert h_c1 == h_w1, f"{triple}: cold vs daemon .o mismatch ({h_c1} != {h_w1})"
        finally:
            subprocess.run(
                [args.ycxx, "ctl", "shutdown", "--root", str(work_dir)],
                env=daemon_env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
            )
            try:
                daemon_proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                daemon_proc.kill()
                daemon_proc.wait(timeout=5)

    print("unit.wasm_freestanding: PASS")


if __name__ == "__main__":
    main()
