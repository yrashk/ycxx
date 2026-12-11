#!/usr/bin/env python3
"""End-to-end freestanding WebAssembly execution & ABI regression tests (wasm32 & wasm64)."""

import argparse
import hashlib
import os
import pathlib
import shutil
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


def read_wasm_init_funcs(path):
    """Parse linking v2 WASM_INIT_FUNCS subsection (type 6) priorities from a .o file."""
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
    priorities = []
    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len = uleb()
        sec_end = pos + sec_len
        if sec_id == 0:
            nlen = uleb()
            name = data[pos:pos + nlen].decode("utf-8", errors="replace")
            pos += nlen
            if name == "linking":
                version = uleb()
                assert version == 2, f"unexpected linking version {version}"
                while pos < sec_end:
                    sub_type = data[pos]
                    pos += 1
                    sub_len = uleb()
                    sub_end = pos + sub_len
                    if sub_type == 6:  # WASM_INIT_FUNCS
                        count = uleb()
                        for _ in range(count):
                            prio = uleb()
                            _sym = uleb()
                            priorities.append(prio)
                    pos = sub_end
        pos = sec_end
    return priorities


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

PMD_COMPOSITE_ZERO_SRC = r"""
struct S { int a; int b; int c; };
using Pmd = int S::*;
struct HasPMD { Pmd p; };
struct WrapPMD { HasPMD h; int z; };
struct ArrPMD { Pmd a[2]; };
struct DerivedPMD : HasPMD { int y; };
struct B1 { int x; };
struct B2 { Pmd p; };
struct MultiDerived : B1, B2 { Pmd q; };
struct DefaultedCtor { Pmd p; DefaultedCtor() = default; };
struct DerivedDefaulted : HasPMD { int y; DerivedDefaulted() = default; };
union UnionPMDFirst { Pmd p; int x; };
union UnionIntFirst { int x; Pmd p; };
union UnionWrapPMD { HasPMD h; int x; };
struct Empty {};
union EmptyUnion {};
struct WithEmpty : Empty { Pmd p; };
struct HasDMI { HasPMD h; int y = 7; };
struct CtorMemberInit { HasPMD h; CtorMemberInit() : h() {} };
struct DeepArr { HasPMD m[2][3]; };
struct HasPMDDtor { Pmd p; ~HasPMDDtor() {} };

static bool all_ff(const void* ptr, unsigned n) {
  const unsigned char* b = static_cast<const unsigned char*>(ptr);
  for (unsigned i = 0; i < n; ++i)
    if (b[i] != 0xffu) return false;
  return true;
}

static bool all_zero(const void* ptr, unsigned n) {
  const unsigned char* b = static_cast<const unsigned char*>(ptr);
  for (unsigned i = 0; i < n; ++i)
    if (b[i] != 0u) return false;
  return true;
}

static int v(Pmd p) {
  if (p == nullptr) return 100;
  if (p == &S::a) return 1;
  if (p == &S::b) return 2;
  if (p == &S::c) return 3;
  return 99;
}

static Pmd g_pmd;
static HasPMD g_has_pmd = {};
static HasPMD g_arr_pmd[2] = {};
static HasPMD g_partial_pmd[2] = {{&S::b}};
static Pmd g_mat_pmd[2][2] = {};
static DerivedPMD g_derived_pmd = {};
static UnionPMDFirst g_u_pmd = {};
static UnionIntFirst g_u_int = {};

extern "C" __attribute__((export_name("test_pmd_zero"))) int test_pmd_zero() {
  {
    HasPMD a[2] = {};
    if (v(a[0].p) != 100 || v(a[1].p) != 100) return 1;
    if (!all_ff(&a[0].p, sizeof(Pmd)) || !all_ff(&a[1].p, sizeof(Pmd))) return 2;
  }
  {
    HasPMD a[2000] = {};
    if (v(a[0].p) != 100 || v(a[999].p) != 100 || v(a[1999].p) != 100) return 3;
    if (!all_ff(&a[0].p, sizeof(Pmd)) || !all_ff(&a[1999].p, sizeof(Pmd))) return 4;
  }
  {
    HasPMD a[2] = {{&S::b}};
    if (v(a[0].p) != 2 || v(a[1].p) != 100 || !all_ff(&a[1].p, sizeof(Pmd))) return 5;
    HasPMD a2[2000] = {{&S::b}};
    if (v(a2[0].p) != 2 || v(a2[1].p) != 100 || v(a2[1999].p) != 100) return 6;
    if (!all_ff(&a2[1999].p, sizeof(Pmd))) return 7;
  }
  {
    Pmd m[2][2] = {};
    if (v(m[0][0]) != 100 || v(m[1][1]) != 100 || !all_ff(&m[1][1], sizeof(Pmd))) return 8;
    Pmd mp[2][2] = {{&S::b}};
    if (v(mp[0][0]) != 2 || v(mp[0][1]) != 100 || v(mp[1][0]) != 100 || v(mp[1][1]) != 100) return 9;
    Pmd big[40][50] = {};
    if (v(big[0][0]) != 100 || v(big[19][25]) != 100 || v(big[39][49]) != 100) return 10;
    if (!all_ff(&big[39][49], sizeof(Pmd))) return 11;
  }
  {
    WrapPMD w = {};
    if (v(w.h.p) != 100 || w.z != 0 || !all_ff(&w.h.p, sizeof(Pmd))) return 12;
    ArrPMD x = {};
    if (v(x.a[0]) != 100 || v(x.a[1]) != 100 || !all_ff(&x.a[1], sizeof(Pmd))) return 13;
    DerivedPMD d = {};
    if (v(d.p) != 100 || d.y != 0 || !all_ff(&d.p, sizeof(Pmd))) return 14;
    MultiDerived md = {};
    if (md.x != 0 || v(md.p) != 100 || v(md.q) != 100) return 15;
  }
  {
    HasPMD h = HasPMD();
    if (v(h.p) != 100 || !all_ff(&h.p, sizeof(Pmd))) return 16;
    DefaultedCtor dc{};
    if (v(dc.p) != 100 || !all_ff(&dc.p, sizeof(Pmd))) return 17;
    DerivedDefaulted dd{};
    if (v(dd.p) != 100 || dd.y != 0 || !all_ff(&dd.p, sizeof(Pmd))) return 18;
  }
  {
    UnionPMDFirst u1 = {};
    if (v(u1.p) != 100 || !all_ff(&u1.p, sizeof(Pmd))) return 19;
    UnionIntFirst u2 = {};
    if (u2.x != 0 || !all_zero(&u2, sizeof(UnionIntFirst))) return 20;
    UnionWrapPMD u3[2] = {};
    if (v(u3[0].h.p) != 100 || v(u3[1].h.p) != 100) return 21;
    WithEmpty we = {};
    if (v(we.p) != 100) return 22;
    Empty em = {}; (void)em;
    EmptyUnion eu = {}; (void)eu;
    HasDMI dmi = {};
    if (v(dmi.h.p) != 100 || dmi.y != 7) return 23;
    CtorMemberInit cmi;
    if (v(cmi.h.p) != 100) return 24;
    DeepArr da[2] = {};
    if (v(da[0].m[0][0].p) != 100 || v(da[1].m[1][2].p) != 100) return 25;
    HasPMDDtor darr[2] = {};
    if (v(darr[0].p) != 100 || v(darr[1].p) != 100) return 26;
  }
  {
    if (v(g_pmd) != 100 || !all_ff(&g_pmd, sizeof(Pmd))) return 27;
    if (v(g_has_pmd.p) != 100 || !all_ff(&g_has_pmd.p, sizeof(Pmd))) return 28;
    if (v(g_arr_pmd[0].p) != 100 || v(g_arr_pmd[1].p) != 100) return 29;
    if (v(g_partial_pmd[0].p) != 2 || v(g_partial_pmd[1].p) != 100) return 30;
    if (v(g_mat_pmd[0][0]) != 100 || v(g_mat_pmd[1][1]) != 100) return 31;
    if (v(g_derived_pmd.p) != 100 || g_derived_pmd.y != 0) return 32;
    if (v(g_u_pmd.p) != 100 || !all_ff(&g_u_pmd.p, sizeof(Pmd))) return 33;
    if (g_u_int.x != 0 || !all_zero(&g_u_int, sizeof(UnionIntFirst))) return 34;
  }
  return 0;
}
"""

PMD_COMPACT_2000_SRC = r"""
struct S { int a; int b; };
using Pmd = int S::*;
struct HasPMD { Pmd p; };
extern "C" __attribute__((export_name("test_pmd_compact"))) int test_pmd_compact() {
  HasPMD a[2000] = {};
  Pmd b[2000] = {};
  Pmd m[40][50] = {};
  HasPMD c[2000] = {{&S::b}};
  return (a[1999].p == nullptr && b[1999] == nullptr && m[39][49] == nullptr &&
          c[0].p == &S::b && c[1999].p == nullptr) ? 0 : 1;
}
"""

PMD_VBASE_ZERO_SRC = r"""
struct S { int a; int b; };
using Pmd = int S::*;

struct VBase { Pmd p; int x; };
struct VDerived : virtual VBase { long long z; };
struct Mid : virtual VBase { int m; };
struct TransVDerived : Mid { long long z; };
struct Left : virtual VBase { Pmd pl; int l; };
struct Right : virtual VBase { Pmd pr; int r; };
struct Diamond : Left, Right { long long z; };
struct MidV : virtual VBase { Pmd pm; int m; };
struct TopV : virtual MidV { long long z; };
struct NVBase { Pmd pnv; int nv; };
struct VFromNV : NVBase { Pmd pv; int vx; };
struct TopNV : virtual VFromNV { long long z; };
struct V2 { int v2; };
struct BigPad { long long pad[4]; };
struct MultiVBase : virtual V2, BigPad, Mid { long long z; };
struct MemberWrap { long long head; TransVDerived tvd; TransVDerived arr[3]; long long tail; };
struct UserCtorDerived : Mid {
  long long z;
  UserCtorDerived() : VBase(), Mid(), z(42) {}
};

static bool all_ff(const void* ptr, unsigned n) {
  const unsigned char* b = static_cast<const unsigned char*>(ptr);
  for (unsigned i = 0; i < n; ++i)
    if (b[i] != 0xffu) return false;
  return true;
}

static bool is_null_pmd(const Pmd& p) {
  return p == nullptr && p != &S::a && all_ff(&p, sizeof(Pmd));
}

static VDerived g_vd;
static TransVDerived g_tvd;
static Diamond g_dia;
static TopV g_topv;
static TopNV g_topnv;
static MultiVBase g_mvb;
static MemberWrap g_wrap;
static TransVDerived g_arr[3];

extern "C" void __wasm_call_ctors();

extern "C" __attribute__((export_name("test_pmd_vbase"))) int test_pmd_vbase() {
  // Check static derived fields before constructors run (raw static data bytes).
  if (g_vd.z != 0) return 1;
  if (g_tvd.z != 0 || g_tvd.m != 0) return 2;
  if (g_dia.z != 0 || g_dia.l != 0 || g_dia.r != 0) return 3;
  if (g_topv.z != 0) return 4;
  if (g_topnv.z != 0) return 5;
  if (g_mvb.z != 0 || g_mvb.m != 0 || g_mvb.pad[0] != 0 || g_mvb.pad[3] != 0) return 6;
  if (g_wrap.head != 0 || g_wrap.tvd.z != 0 || g_wrap.arr[0].z != 0 || g_wrap.arr[2].z != 0 || g_wrap.tail != 0) return 7;
  if (g_arr[0].z != 0 || g_arr[1].z != 0 || g_arr[2].z != 0) return 8;

  __wasm_call_ctors();

  // Static virtual-base objects after vptr installation.
  if (!is_null_pmd(g_vd.p) || g_vd.x != 0 || g_vd.z != 0) return 11;
  if (!is_null_pmd(g_tvd.p) || g_tvd.x != 0 || g_tvd.m != 0 || g_tvd.z != 0) return 12;
  if (!is_null_pmd(g_dia.p) || !is_null_pmd(g_dia.pl) || !is_null_pmd(g_dia.pr) ||
      g_dia.x != 0 || g_dia.l != 0 || g_dia.r != 0 || g_dia.z != 0) return 13;
  if (!is_null_pmd(g_topv.p) || !is_null_pmd(g_topv.pm) ||
      g_topv.x != 0 || g_topv.m != 0 || g_topv.z != 0) return 14;
  if (!is_null_pmd(g_topnv.pnv) || !is_null_pmd(g_topnv.pv) ||
      g_topnv.nv != 0 || g_topnv.vx != 0 || g_topnv.z != 0) return 15;
  if (!is_null_pmd(g_mvb.p) || g_mvb.v2 != 0 || g_mvb.x != 0 || g_mvb.m != 0 ||
      g_mvb.pad[0] != 0 || g_mvb.pad[3] != 0 || g_mvb.z != 0) return 16;
  if (g_wrap.head != 0 || g_wrap.tail != 0 ||
      !is_null_pmd(g_wrap.tvd.p) || g_wrap.tvd.z != 0) return 17;
  for (int i = 0; i < 3; ++i) {
    if (!is_null_pmd(g_wrap.arr[i].p) || g_wrap.arr[i].x != 0 || g_wrap.arr[i].m != 0 || g_wrap.arr[i].z != 0) return 18;
    if (!is_null_pmd(g_arr[i].p) || g_arr[i].x != 0 || g_arr[i].m != 0 || g_arr[i].z != 0) return 19;
  }

  // Local value-initialized virtual-base objects.
  {
    VDerived vd = {};
    if (!is_null_pmd(vd.p) || vd.x != 0 || vd.z != 0) return 21;
  }
  {
    TransVDerived tvd = {};
    if (!is_null_pmd(tvd.p) || tvd.x != 0 || tvd.m != 0 || tvd.z != 0) return 22;
  }
  {
    Diamond dia = {};
    if (!is_null_pmd(dia.p) || !is_null_pmd(dia.pl) || !is_null_pmd(dia.pr) ||
        dia.x != 0 || dia.l != 0 || dia.r != 0 || dia.z != 0) return 23;
  }
  {
    TopV tv = {};
    if (!is_null_pmd(tv.p) || !is_null_pmd(tv.pm) ||
        tv.x != 0 || tv.m != 0 || tv.z != 0) return 24;
  }
  {
    TopNV tnv = {};
    if (!is_null_pmd(tnv.pnv) || !is_null_pmd(tnv.pv) ||
        tnv.nv != 0 || tnv.vx != 0 || tnv.z != 0) return 25;
  }
  {
    MultiVBase mvb = {};
    if (!is_null_pmd(mvb.p) || mvb.v2 != 0 || mvb.x != 0 || mvb.m != 0 ||
        mvb.pad[0] != 0 || mvb.pad[3] != 0 || mvb.z != 0) return 26;
  }
  {
    MemberWrap w = {};
    if (w.head != 0 || w.tail != 0 || !is_null_pmd(w.tvd.p) || w.tvd.z != 0) return 27;
    for (int i = 0; i < 3; ++i)
      if (!is_null_pmd(w.arr[i].p) || w.arr[i].x != 0 || w.arr[i].m != 0 || w.arr[i].z != 0) return 28;
  }
  {
    TransVDerived arr[3] = {};
    for (int i = 0; i < 3; ++i)
      if (!is_null_pmd(arr[i].p) || arr[i].x != 0 || arr[i].m != 0 || arr[i].z != 0) return 29;
  }
  {
    UserCtorDerived ucd;
    if (!is_null_pmd(ucd.p) || ucd.x != 0 || ucd.m != 0 || ucd.z != 42) return 30;
  }
  return 0;
}
"""

VBASE_ZERO_FILL_SRC = r"""
inline void* operator new(decltype(sizeof(0)), void* p) noexcept { return p; }

struct S { int a; int b; void f() {} };
using Pmd = int S::*;
using Pmf = void (S::*)();

static bool all_ff(const void* p, decltype(sizeof(0)) n) {
  auto* b = static_cast<const unsigned char*>(p);
  for (decltype(sizeof(0)) i = 0; i < n; ++i) if (b[i] != 0xFF) return false;
  return true;
}

static bool all_zero(const void* p, decltype(sizeof(0)) n) {
  auto* b = static_cast<const unsigned char*>(p);
  for (decltype(sizeof(0)) i = 0; i < n; ++i) if (b[i] != 0x00) return false;
  return true;
}

struct VBase { Pmd p; Pmf mf; int x; long long y; };
struct Mid : virtual VBase { int m; };
struct Trans : Mid { long long z; };

struct Left : virtual VBase { int l; };
struct Right : virtual VBase { int r; };
struct Diamond : Left, Right { int d; };

struct EmptyV {};
struct WithEmptyV : virtual EmptyV, virtual VBase { int k; };

struct BigVBase { Pmd p; long long words[16]; int tail; };
struct BigMid : virtual BigVBase { int m; };
struct BigTrans : BigMid { int z; };

struct PolyVBase {
  Pmd p;
  Pmf mf;
  int x;
  virtual int get() const { return x; }
};
struct PolyMid : virtual PolyVBase { int m; int get() const override { return x + m + 7; } };
struct PolyTrans : PolyMid { int z; };

struct Wrapper { Trans t; Wrapper() : t() {} };
struct WrapperConst { const Trans t; WrapperConst() : t() {} };
struct HolderDMI { Trans t{}; };
struct HolderArrDMI { Diamond arr[3] = {}; };
struct HolderArrDMIUserCtor { Diamond arr[3] = {}; HolderArrDMIUserCtor() {} };
union UTrans { Trans t; int u; UTrans() : t() {} };
struct WrapperBig { BigTrans t; WrapperBig() : t() {} };
struct WrapperPoly { PolyTrans t; WrapperPoly() : t() {} };
struct WrapperEmpty { WithEmptyV w; WrapperEmpty() : w() {} };

union UnionPmdFirst { Pmd p; long long ll; };
union UnionIntFirst { int i; Pmd p; };
struct VBaseU { UnionPmdFirst up; UnionIntFirst ui; int x; };
struct MidU : virtual VBaseU { int m; };
struct TransU : MidU { int z; };
struct WrapTU { TransU t; WrapTU() : t() {} };

// Base-object constructor zero_fill(complete=false) must NOT clobber already-constructed VBase.
struct VBaseInit {
  Pmd p;
  int x;
  VBaseInit() : p(&S::b), x(77) {}
};
struct MidInit : virtual VBaseInit { Pmd mp; int m; };
struct DerPreserve : MidInit {
  int z;
  DerPreserve() : VBaseInit(), MidInit(), z(99) {}
};

__attribute__((noinline)) static void poison_stack() {
  volatile unsigned char buf[4096];
  for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
}

static int check_vbase(const VBase& v) {
  if (v.p != nullptr || !all_ff(&v.p, sizeof(Pmd))) return 1;
  if (v.mf != nullptr || !all_zero(&v.mf, sizeof(Pmf))) return 2;
  if (v.x != 0) return 3;
  if (v.y != 0) return 4;
  return 0;
}

__attribute__((noinline)) static int stack_wrapper() {
  Wrapper w;
  if (int e = check_vbase(w.t)) return 10 + e;
  if (w.t.m != 0 || w.t.z != 0) return 19;
  return 0;
}

__attribute__((noinline)) static int stack_wrapper_const() {
  WrapperConst w;
  if (int e = check_vbase(w.t)) return 20 + e;
  if (w.t.m != 0 || w.t.z != 0) return 29;
  return 0;
}

__attribute__((noinline)) static int stack_holder_dmi() {
  HolderDMI h;
  if (int e = check_vbase(h.t)) return 30 + e;
  if (h.t.m != 0 || h.t.z != 0) return 39;
  return 0;
}

__attribute__((noinline)) static int stack_arr_dmi() {
  HolderArrDMI h;
  for (int i = 0; i < 3; ++i) {
    if (int e = check_vbase(h.arr[i])) return 40 + e;
    if (h.arr[i].l != 0 || h.arr[i].r != 0 || h.arr[i].d != 0) return 49;
  }
  return 0;
}

__attribute__((noinline)) static int stack_arr_dmi_user() {
  HolderArrDMIUserCtor h;
  for (int i = 0; i < 3; ++i) {
    if (int e = check_vbase(h.arr[i])) return 50 + e;
    if (h.arr[i].l != 0 || h.arr[i].r != 0 || h.arr[i].d != 0) return 59;
  }
  return 0;
}

__attribute__((noinline)) static int stack_utrans() {
  UTrans u;
  if (int e = check_vbase(u.t)) return 60 + e;
  if (u.t.m != 0 || u.t.z != 0) return 69;
  return 0;
}

__attribute__((noinline)) static int stack_wraptu() {
  WrapTU w;
  if (w.t.up.p != nullptr || !all_ff(&w.t.up.p, sizeof(Pmd))) return 71;
  auto* up_bytes = reinterpret_cast<const unsigned char*>(&w.t.up);
  for (decltype(sizeof(0)) i = sizeof(Pmd); i < sizeof(UnionPmdFirst); ++i)
    if (up_bytes[i] != 0) return 72;
  if (!all_zero(&w.t.ui, sizeof(UnionIntFirst))) return 73;
  if (w.t.x != 0 || w.t.m != 0 || w.t.z != 0) return 74;
  return 0;
}

__attribute__((noinline)) static int stack_big_and_poly() {
  WrapperBig wb;
  if (wb.t.p != nullptr || !all_ff(&wb.t.p, sizeof(Pmd))) return 81;
  for (int i = 0; i < 16; ++i) if (wb.t.words[i] != 0) return 82;
  if (wb.t.tail != 0 || wb.t.m != 0 || wb.t.z != 0) return 83;
  WrapperPoly wp;
  if (wp.t.p != nullptr || !all_ff(&wp.t.p, sizeof(Pmd))) return 84;
  if (wp.t.mf != nullptr || !all_zero(&wp.t.mf, sizeof(Pmf))) return 85;
  if (wp.t.x != 0 || wp.t.m != 0 || wp.t.z != 0) return 86;
  const PolyVBase& vb = wp.t;
  if (vb.get() != 7) return 87;
  return 0;
}

extern "C" __attribute__((export_name("test_vbase_zero_fill"))) int test_vbase_zero_fill() {
  {
    alignas(HolderDMI) unsigned char buf[sizeof(HolderDMI)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* h = new (buf) HolderDMI;
    if (int e = check_vbase(h->t)) return 100 + e;
    if (h->t.m != 0 || h->t.z != 0) return 109;
  }
  {
    alignas(Wrapper) unsigned char buf[sizeof(Wrapper)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* w = new (buf) Wrapper();
    if (int e = check_vbase(w->t)) return 110 + e;
    if (w->t.m != 0 || w->t.z != 0) return 119;
  }
  {
    alignas(HolderArrDMI) unsigned char buf[sizeof(HolderArrDMI)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* h = new (buf) HolderArrDMI;
    for (int i = 0; i < 3; ++i)
      if (int e = check_vbase(h->arr[i])) return 120 + e;
  }
  {
    alignas(UTrans) unsigned char buf[sizeof(UTrans)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* u = new (buf) UTrans();
    if (int e = check_vbase(u->t)) return 130 + e;
  }
  {
    alignas(WrapTU) unsigned char buf[sizeof(WrapTU)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* w = new (buf) WrapTU();
    if (w->t.up.p != nullptr || !all_ff(&w->t.up.p, sizeof(Pmd))) return 141;
    auto* up_bytes = reinterpret_cast<const unsigned char*>(&w->t.up);
    for (decltype(sizeof(0)) i = sizeof(Pmd); i < sizeof(UnionPmdFirst); ++i)
      if (up_bytes[i] != 0) return 142;
    if (!all_zero(&w->t.ui, sizeof(UnionIntFirst))) return 143;
    if (w->t.x != 0 || w->t.m != 0 || w->t.z != 0) return 144;
  }
  {
    alignas(WrapperEmpty) unsigned char buf[sizeof(WrapperEmpty)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* e = new (buf) WrapperEmpty();
    if (int r = check_vbase(e->w)) return 150 + r;
    if (e->w.k != 0) return 159;
  }
  {
    alignas(DerPreserve) unsigned char buf[sizeof(DerPreserve)];
    for (unsigned i = 0; i < sizeof(buf); ++i) buf[i] = 0xAA;
    auto* d = new (buf) DerPreserve();
    if (d->p != &S::b || d->x != 77) return 161;
    if (d->mp != nullptr || !all_ff(&d->mp, sizeof(Pmd)) || d->m != 0 || d->z != 99) return 162;
  }
  poison_stack(); if (int e = stack_wrapper()) return e;
  poison_stack(); if (int e = stack_wrapper_const()) return e;
  poison_stack(); if (int e = stack_holder_dmi()) return e;
  poison_stack(); if (int e = stack_arr_dmi()) return e;
  poison_stack(); if (int e = stack_arr_dmi_user()) return e;
  poison_stack(); if (int e = stack_utrans()) return e;
  poison_stack(); if (int e = stack_wraptu()) return e;
  poison_stack(); if (int e = stack_big_and_poly()) return e;
  return 0;
}
"""

WASM_LD_TABLE_NO_STRIP_CASES = (
    (
        "static_pmf_no_call_ind",
        "7",
        r"""
struct S { void f() {} };
using Pmf = void (S::*)();
struct HasPmf { Pmf f; int x; };
static constexpr HasPmf g_cmf = { &S::f, 7 };
extern "C" __attribute__((export_name("run"))) int run() {
  return g_cmf.f == &S::f ? g_cmf.x : -1;
}
""",
    ),
    (
        "static_fnptr_no_call_ind",
        "1",
        r"""
static void foo() {}
static void (*const g_fp)() = &foo;
extern "C" __attribute__((export_name("run"))) int run() {
  return g_fp == &foo ? 1 : 0;
}
""",
    ),
    (
        "vtable_no_call_ind",
        "3",
        r"""
struct S { int a; virtual int vf(int x) const { return a + x; } };
extern "C" __attribute__((export_name("run"))) int run() {
  S s;
  s.a = 3;
  return s.a;
}
""",
    ),
    (
        "code_fnaddr_no_call_ind",
        "42",
        r"""
static void bar() {}
extern "C" __attribute__((export_name("run"))) int run() {
  void (*p)() = &bar;
  return p != nullptr ? 42 : 0;
}
""",
    ),
)

MINIMAL_ATEXIT_CASES = (
    ("min_global_dtor", "struct S { ~S() {} }; S g;\n"),
    ("min_static_local_dtor", "struct S { ~S() {} }; void f() { static S s; }\n"),
    ("min_ext_dtor", "struct Ext { ~Ext(); }; Ext g;\n"),
    ("min_nonempty_global_dtor", "struct S { int x; ~S() {} }; S g;\n"),
)

INIT_PRIORITY_SINGLE_SRC = r"""
extern "C" void __wasm_call_ctors();
static int g_log[8];
static int g_n = 0;
struct Rec {
  Rec(int tag) { g_log[g_n++] = tag; }
};
// Multi-declarator with distinct priorities must split into separate init functions.
Rec g_a __attribute__((init_priority(300)))(30), g_b __attribute__((init_priority(105)))(10);
[[gnu::init_priority(200)]] Rec g_c(20);
Rec g_d __attribute__((__init_priority__(150)))(15);
Rec g_default(40);

extern "C" __attribute__((export_name("run_init_prio"))) int run_init_prio() {
  __wasm_call_ctors();
  if (g_n != 5) return 100 + g_n;
  if (g_log[0] != 10) return 1;
  if (g_log[1] != 15) return 2;
  if (g_log[2] != 20) return 3;
  if (g_log[3] != 30) return 4;
  if (g_log[4] != 40) return 5;
  return 0;
}
"""

INIT_PRIORITY_TU1_SRC = r"""
extern "C" void __wasm_call_ctors();
extern "C" {
int g_xlog[8];
int g_xn = 0;
}
struct R1 {
  R1(int tag) { g_xlog[g_xn++] = tag; }
};
R1 g_first __attribute__((init_priority(105)))(10);
R1 g_third __attribute__((init_priority(300)))(30);
R1 g_last(40);

extern "C" __attribute__((export_name("run_cross_prio"))) int run_cross_prio() {
  __wasm_call_ctors();
  if (g_xn != 4) return 100 + g_xn;
  if (g_xlog[0] != 10) return 1;
  if (g_xlog[1] != 20) return 2;
  if (g_xlog[2] != 30) return 3;
  if (g_xlog[3] != 40) return 4;
  return 0;
}
"""

INIT_PRIORITY_TU2_SRC = r"""
extern "C" {
extern int g_xlog[8];
extern int g_xn;
}
struct R2 {
  R2(int tag) { g_xlog[g_xn++] = tag; }
};
R2 g_second __attribute__((init_priority(200)))(20);
"""

INIT_PRIORITY_TEMPLATE_SRC = r"""
extern "C" void __wasm_call_ctors();
static int g_log[32];
static int g_n = 0;
struct R {
  int id;
  R(int x) : id(x) { if (g_n < 32) g_log[g_n++] = x; }
  R() : id(116) { if (g_n < 32) g_log[g_n++] = 116; }
};
struct RDep {
  int id;
  RDep() : id(118) { if (g_n < 32) g_log[g_n++] = 118; }
};
using Alias = R;
union U {
  int id;
  U(int x) : id(x) { if (g_n < 32) g_log[g_n++] = x; }
};
struct Self {
  int id;
  static Self m __attribute__((init_priority(140)));
  Self(int x) : id(x) { if (g_n < 32) g_log[g_n++] = x; }
};
Self Self::m(140);
extern R g_ext __attribute__((init_priority(120)));
R g_ext(120);
R r_def(999);
template<int N> extern R evt __attribute__((init_priority(112)));
template<int N> R evt(N);
template<int A> struct ClsMemTmpl {
  template<int B> static R m __attribute__((init_priority(114)));
};
template<int A> template<int B> R ClsMemTmpl<A>::m(A + B);
struct DepHost {
  template<class T> static T m __attribute__((init_priority(116)));
};
template<class T> T DepHost::m{};
template<class T> extern T dep_evt __attribute__((init_priority(118)));
template<class T> T dep_evt{};
struct OverrideHost {
  template<int N> static R sm __attribute__((init_priority(145)));
};
template<int N> R OverrideHost::sm __attribute__((init_priority(135))) (N);
struct Host {
  template<int N> static R sm __attribute__((init_priority(145)));
};
template<int N> R Host::sm(N);
template<int N> R vt __attribute__((init_priority(150))) (N);
Alias g_alias __attribute__((init_priority(160))) (160);
U g_union __attribute__((init_priority(170))) (170);
R g_arr[2] __attribute__((init_priority(180))) = { R(181), R(182) };
R g_mat[2][1] __attribute__((init_priority(185))) = { { R(185) }, { R(186) } };
template<class T> T dep_vt __attribute__((init_priority(190))) (190);
template<int N> struct InCls { static R m __attribute__((init_priority(200))); };
template<int N> R InCls<N>::m(200);
template<int N> R exp_vt(N);
template<> R exp_vt<210> __attribute__((init_priority(210))) (210);
template<int N> struct Box { static R m; };
template<int N> R Box<N>::m __attribute__((init_priority(250))) (N);

int use_templates() {
  return evt<112>.id + ClsMemTmpl<100>::m<14>.id + DepHost::m<R>.id + dep_evt<RDep>.id +
         OverrideHost::sm<135>.id + Host::sm<145>.id + vt<150>.id + dep_vt<R>.id +
         InCls<1>::m.id + exp_vt<210>.id + Box<250>::m.id;
}

extern "C" __attribute__((export_name("run_tmpl_prio"))) int run_tmpl_prio() {
  __wasm_call_ctors();
  (void)use_templates();
  const int expected[] = {
      112, 114, 116, 118, 120, 135, 140, 145, 150, 160, 170, 181, 182, 185, 186, 190, 200, 210, 250, 999
  };
  if (g_n != 20) return 1000 + g_n;
  for (int i = 0; i < 20; ++i)
    if (g_log[i] != expected[i]) return (i + 1) * 1000 + g_log[i];
  return 0;
}
"""

STATIC_LOCAL_TSS_SRC = r"""
static int g_calls = 0;
static int make_val(int base) { ++g_calls; return base + 17; }
static int get_val(int base) {
  static int v = make_val(base);
  return v;
}
extern "C" __attribute__((export_name("run_tss"))) int run_tss() {
  int a = get_val(25);
  int b = get_val(99);
  return (a == 42 && b == 42 && g_calls == 1) ? 42 : -1;
}
"""



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ycxx", required=True)
    ap.add_argument("--ar", required=True)
    ap.add_argument("--wasm-validate", required=True)
    ap.add_argument("--wasmtime", required=True)
    ap.add_argument("--wasm-ld", default=None)
    args = ap.parse_args()
    wasm_ld = args.wasm_ld or shutil.which("wasm-ld")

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

        # Verify composite/nested/2D/derived/union/defaulted-ctor/static Wasm PMD zero-init writes
        # Itanium ABI -1 (0xFF bytes) instead of 0x00 and keeps large PMD arrays compact.
        pmd_src = tmp / "pmd_composite.cpp"
        pmd_src.write_text(PMD_COMPOSITE_ZERO_SRC)
        pmd_compact_src = tmp / "pmd_compact_2000.cpp"
        pmd_compact_src.write_text(PMD_COMPACT_2000_SRC)
        pmd_vbase_src = tmp / "pmd_vbase.cpp"
        pmd_vbase_src.write_text(PMD_VBASE_ZERO_SRC)
        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            pmd_o = tmp / f"pmd_composite_{tag}.o"
            pmd_wasm = tmp / f"pmd_composite_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(pmd_src), "-o", str(pmd_o),
            ])
            validate(args.wasm_validate, pmd_o, is_64)
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,-z,stack-size=131072", "-Wl,--export=test_pmd_zero",
                str(pmd_o), "-o", str(pmd_wasm),
            ])
            validate(args.wasm_validate, pmd_wasm, is_64)
            got_pmd = invoke(args.wasmtime, pmd_wasm, "test_pmd_zero")
            assert got_pmd == "0", f"{triple} (composite PMD zero-init): expected 0, got {got_pmd!r}"

            pmd_c_o = tmp / f"pmd_compact_2000_{tag}.o"
            pmd_c_wasm = tmp / f"pmd_compact_2000_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(pmd_compact_src), "-o", str(pmd_c_o),
            ])
            validate(args.wasm_validate, pmd_c_o, is_64)
            pmd_c_size = pmd_c_o.stat().st_size
            assert pmd_c_size < 4096, f"{triple}: large PMD array zero-init .o bloated to {pmd_c_size} bytes"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,-z,stack-size=131072", "-Wl,--export=test_pmd_compact",
                str(pmd_c_o), "-o", str(pmd_c_wasm),
            ])
            validate(args.wasm_validate, pmd_c_wasm, is_64)
            got_pmd_c = invoke(args.wasmtime, pmd_c_wasm, "test_pmd_compact")
            assert got_pmd_c == "0", f"{triple} (compact PMD 2000): expected 0, got {got_pmd_c!r}"

            pmd_vb_o = tmp / f"pmd_vbase_{tag}.o"
            pmd_vb_wasm = tmp / f"pmd_vbase_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(pmd_vbase_src), "-o", str(pmd_vb_o),
            ])
            validate(args.wasm_validate, pmd_vb_o, is_64)
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,-z,stack-size=131072", "-Wl,--export=test_pmd_vbase",
                str(pmd_vb_o), "-o", str(pmd_vb_wasm),
            ])
            validate(args.wasm_validate, pmd_vb_wasm, is_64)
            got_pmd_vb = invoke(args.wasmtime, pmd_vb_wasm, "test_pmd_vbase")
            assert got_pmd_vb == "0", f"{triple} (virtual-base PMD zero-init): expected 0, got {got_pmd_vb!r}"

        # Verify Gen::zero_fill zeroes virtual bases of complete records (mem-init, DMI,
        # array-DMI, union variant, large/polymorphic/empty virtual base) while base-object
        # zero_fill (complete=false) preserves already-constructed virtual bases.
        vzf_src = tmp / "vbase_zero_fill.cpp"
        vzf_src.write_text(VBASE_ZERO_FILL_SRC)
        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            vzf_o = tmp / f"vbase_zero_fill_{tag}.o"
            vzf_wasm = tmp / f"vbase_zero_fill_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(vzf_src), "-o", str(vzf_o),
            ])
            validate(args.wasm_validate, vzf_o, is_64)
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,-z,stack-size=131072",
                "-Wl,--export=test_vbase_zero_fill",
                str(vzf_o), "-o", str(vzf_wasm),
            ])
            validate(args.wasm_validate, vzf_wasm, is_64)
            got_vzf = invoke(args.wasmtime, vzf_wasm, "test_vbase_zero_fill")
            assert got_vzf == "0", f"{triple} (vbase zero_fill): expected 0, got {got_vzf!r}"

        # Verify env.__indirect_function_table carries WASM_SYM_NO_STRIP so wasm-ld (--gc-sections)
        # and ycxx native linker both link objects with R_WASM_TABLE_INDEX_* and no call_indirect.
        for case_name, want_ret, case_src in WASM_LD_TABLE_NO_STRIP_CASES:
            csrc = tmp / f"{case_name}.cpp"
            csrc.write_text(case_src)
            for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
                tag = "wasm64" if is_64 else "wasm32"
                co = tmp / f"{case_name}_{tag}.o"
                cnat = tmp / f"{case_name}_nat_{tag}.wasm"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                    "-c", str(csrc), "-o", str(co),
                ])
                validate(args.wasm_validate, co, is_64)
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-nostdlib", "-Wl,--no-entry", "-Wl,--export-dynamic",
                    str(co), "-o", str(cnat),
                ])
                validate(args.wasm_validate, cnat, is_64)
                got_nat = invoke(args.wasmtime, cnat, "run")
                assert got_nat == want_ret, f"{triple} ({case_name} native): expected {want_ret!r}, got {got_nat!r}"
                if wasm_ld:
                    cld = tmp / f"{case_name}_ld_{tag}.wasm"
                    ld_cmd = [wasm_ld, "--no-entry", "--export-dynamic"]
                    if is_64:
                        ld_cmd.append("-mwasm64")
                    ld_cmd += [str(co), "-o", str(cld)]
                    run(ld_cmd)
                    validate(args.wasm_validate, cld, is_64)
                    got_ld = invoke(args.wasmtime, cld, "run")
                    assert got_ld == want_ret, f"{triple} ({case_name} wasm-ld): expected {want_ret!r}, got {got_ld!r}"

        # Verify Wasm .o determinism across consecutive cold runs and cold-vs-resident daemon runs
        # for TUs with static-local & global destructors (including duplicate local class names and
        # minimal destructor TUs with no kind-0 AST nodes).
        work_dir = tmp / "daemon_work"
        rt_dir = tmp / "daemon_rt"
        work_dir.mkdir(mode=0o700)
        rt_dir.mkdir(mode=0o700)
        det_src = work_dir / "atexit_det.cpp"
        det_src.write_text(ATEXIT_DETERMINISM_SRC)
        shift_src = work_dir / "atexit_shift.cpp"
        shift_src.write_text(ATEXIT_SHIFT_SRC)
        min_atexit_srcs = []
        for case_name, case_code in MINIMAL_ATEXIT_CASES:
            p = work_dir / f"{case_name}.cpp"
            p.write_text(case_code)
            min_atexit_srcs.append((case_name, p))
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

                # Minimal destructor TUs (no kind-0 AST nodes): must not abort in Runtime::atexit_wrapper().
                for case_name, case_src in min_atexit_srcs:
                    mc_o = tmp / f"{case_name}_c_{tag}.o"
                    mw_o = tmp / f"{case_name}_w_{tag}.o"
                    run([
                        args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                        "-std=c++26", "-fno-exceptions", "-fno-rtti",
                        "-c", str(case_src), "-o", str(mc_o),
                    ])
                    p_mw = subprocess.run(
                        [
                            args.ycxx, "cxx", "--daemon=require", f"--target={triple}",
                            "-std=c++26", "-fno-exceptions", "-fno-rtti",
                            "-c", str(case_src), "-o", str(mw_o),
                        ],
                        env=daemon_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                    )
                    assert p_mw.returncode == 0, f"{triple} {case_name} daemon failed:\n{p_mw.stderr}"
                    validate(args.wasm_validate, mc_o, is_64)
                    validate(args.wasm_validate, mw_o, is_64)
                    assert sha256_of(mc_o) == sha256_of(mw_o), f"{triple} {case_name}: cold vs daemon mismatch"

                # Verify deprecated WASI target alias warnings match identically in cold and daemon modes.
                if triple in ("wasm32-wasip1", "wasm64-wasip1"):
                    alias = "wasm32-wasi" if triple == "wasm32-wasip1" else "wasm64-wasi"
                    dep_src = work_dir / "dep_alias.cpp"
                    dep_src.write_text("int dep_val = 1;\n")
                    p_cold = subprocess.run(
                        [args.ycxx, "cxx", "--no-daemon", f"--target={alias}", "-E", str(dep_src)],
                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                    )
                    p_warm_dep = subprocess.run(
                        [args.ycxx, "cxx", "--daemon=require", f"--target={alias}", "-E", str(dep_src)],
                        env=daemon_env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                    )
                    assert p_cold.returncode == 0 and p_warm_dep.returncode == 0, (p_cold, p_warm_dep)
                    assert "deprecated" in p_cold.stderr and triple in p_cold.stderr, p_cold.stderr
                    assert p_cold.stderr == p_warm_dep.stderr, (p_cold.stderr, p_warm_dep.stderr)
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

        # Verify GNU init_priority / __init_priority__ / [[gnu::init_priority(N)]] on globals,
        # multi-declarator splitting, cross-TU priority ordering (ycxx native linker & wasm-ld),
        # and rejection of out-of-range / misplaced init_priority attributes.
        ip_src = tmp / "init_prio.cpp"
        ip_src.write_text(INIT_PRIORITY_SINGLE_SRC)
        ip_tu1 = tmp / "init_prio_tu1.cpp"
        ip_tu1.write_text(INIT_PRIORITY_TU1_SRC)
        ip_tu2 = tmp / "init_prio_tu2.cpp"
        ip_tu2.write_text(INIT_PRIORITY_TU2_SRC)
        tss_src = tmp / "static_tss.cpp"
        tss_src.write_text(STATIC_LOCAL_TSS_SRC)

        ip_tmpl_src = tmp / "init_prio_tmpl.cpp"
        ip_tmpl_src.write_text(INIT_PRIORITY_TEMPLATE_SRC)

        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            ip_o = tmp / f"init_prio_{tag}.o"
            ip_wasm = tmp / f"init_prio_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(ip_src), "-o", str(ip_o),
            ])
            validate(args.wasm_validate, ip_o, is_64)
            got_prios = read_wasm_init_funcs(ip_o)
            assert got_prios == [105, 150, 200, 300, 65535], f"{triple}: unexpected init_funcs priorities {got_prios}"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_init_prio",
                str(ip_o), "-o", str(ip_wasm),
            ])
            validate(args.wasm_validate, ip_wasm, is_64)
            assert invoke(args.wasmtime, ip_wasm, "run_init_prio") == "0", f"{triple}: single-TU init_priority order failed"

            # Verify variable templates, class-template static data members (in-class and out-of-line),
            # arrays of class, typedef/alias, union, extern, and self-type static member priorities.
            tmpl_o = tmp / f"init_prio_tmpl_{tag}.o"
            tmpl_wasm = tmp / f"init_prio_tmpl_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(ip_tmpl_src), "-o", str(tmpl_o),
            ])
            validate(args.wasm_validate, tmpl_o, is_64)
            tmpl_prios = read_wasm_init_funcs(tmpl_o)
            assert tmpl_prios == [
                112, 114, 116, 118, 120, 135, 140, 145, 150, 160, 170, 180, 185, 190, 200, 210, 250, 65535
            ], f"{triple}: unexpected template init_funcs priorities {tmpl_prios}"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_tmpl_prio",
                str(tmpl_o), "-o", str(tmpl_wasm),
            ])
            validate(args.wasm_validate, tmpl_wasm, is_64)
            assert invoke(args.wasmtime, tmpl_wasm, "run_tmpl_prio") == "0", (
                f"{triple}: template init_priority runtime order failed"
            )

            tu1_o = tmp / f"init_prio_tu1_{tag}.o"
            tu2_o = tmp / f"init_prio_tu2_{tag}.o"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(ip_tu1), "-o", str(tu1_o),
            ])
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(ip_tu2), "-o", str(tu2_o),
            ])
            assert read_wasm_init_funcs(tu1_o) == [105, 300, 65535]
            assert read_wasm_init_funcs(tu2_o) == [200]
            cross_nat = tmp / f"init_prio_cross_nat_{tag}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_cross_prio",
                str(tu1_o), str(tu2_o), "-o", str(cross_nat),
            ])
            validate(args.wasm_validate, cross_nat, is_64)
            assert invoke(args.wasmtime, cross_nat, "run_cross_prio") == "0"
            if wasm_ld:
                cross_ld = tmp / f"init_prio_cross_ld_{tag}.wasm"
                ld_cmd = [wasm_ld, "--no-entry", "--export=run_cross_prio"]
                if is_64:
                    ld_cmd.append("-mwasm64")
                ld_cmd += [str(tu1_o), str(tu2_o), "-o", str(cross_ld)]
                run(ld_cmd)
                validate(args.wasm_validate, cross_ld, is_64)
                assert invoke(args.wasmtime, cross_ld, "run_cross_prio") == "0"

            # Verify -fno-threadsafe-statics and -fthreadsafe-statics on freestanding Wasm.
            for tss_flag, tss_tag in (("-fno-threadsafe-statics", "notss"), ("-fthreadsafe-statics", "tss")):
                tss_o = tmp / f"static_{tss_tag}_{tag}.o"
                tss_wasm = tmp / f"static_{tss_tag}_{tag}.wasm"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti", tss_flag,
                    "-c", str(tss_src), "-o", str(tss_o),
                ])
                validate(args.wasm_validate, tss_o, is_64)
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-nostdlib", "-Wl,--no-entry", "-Wl,--export=run_tss",
                    str(tss_o), "-o", str(tss_wasm),
                ])
                validate(args.wasm_validate, tss_wasm, is_64)
                assert invoke(args.wasmtime, tss_wasm, "run_tss") == "42", (triple, tss_flag)

        # Out-of-range, misplaced, or non-class init_priority must be diagnosed cleanly (rc > 0).
        for bad_idx, bad_code in enumerate((
            "struct S { S(); }; S g __attribute__((init_priority(0)));\n",
            "struct S { S(); }; S g __attribute__((init_priority(100)));\n",
            "struct S { S(); }; S g __attribute__((init_priority(65536)));\n",
            "struct S { S(); }; S g __attribute__((init_priority()));\n",
            "void f() __attribute__((init_priority(200))) {}\n",
            "template<int N> void f() __attribute__((init_priority(200))) {}\n",
            "struct C { template<int N> void f() __attribute__((init_priority(200))); };\n",
            "struct S { S(); }; void f() { static S x __attribute__((init_priority(200))); }\n",
            "struct S { S(); }; void f() { static S x __attribute__((init_priority(50))); }\n",
            "struct S { S(); }; void f() { [[gnu::init_priority(200)]] static S x; }\n",
            "struct S { S(); }; void f() { S x __attribute__((init_priority(200))); }\n",
            "struct S { S(); }; void f() { [[gnu::init_priority(200)]] S x; }\n",
            "struct S { S(); }; struct A { S x __attribute__((init_priority(200))); };\n",
            "struct S { S(); }; struct A { [[gnu::init_priority(200)]] S x; };\n",
            "struct S { S(); }; struct A { S x __attribute__((init_priority(0))); };\n",
            "struct C { __attribute__((init_priority(200))) C(); };\n",
            "struct C { __attribute__((init_priority(50))) C(); };\n",
            "struct C { C() __attribute__((init_priority(200))) {} };\n",
            "struct D { __attribute__((init_priority(200))) ~D(); };\n",
            "struct D { ~D() __attribute__((init_priority(200))) {} };\n",
            "struct C { C(); }; __attribute__((init_priority(200))) C::C() {}\n",
            "struct C { ~C(); }; __attribute__((init_priority(200))) C::~C() {}\n",
            "struct S { S(); }; void f(S x __attribute__((init_priority(200))));\n",
            "int mk(); int g __attribute__((init_priority(200))) = mk();\n",
            "struct S { S(); }; S* p __attribute__((init_priority(200))) = nullptr;\n",
            "struct S { S(); }; extern S s; S& r __attribute__((init_priority(200))) = s;\n",
            "int a[2] __attribute__((init_priority(200)));\n",
            "template<class T> T vt __attribute__((init_priority(150))); int* p = &vt<int>;\n",
            "struct S { S(); }; template<int N> S vt __attribute__((init_priority(50)));\n",
            "struct S { S(); }; template<int N> S vt __attribute__((init_priority(0))); S* p = &vt<1>;\n",
            "struct H { template<class T> static T m __attribute__((init_priority(200))); }; template<class T> T H::m{}; int* p = &H::m<int>;\n",
            "template<class T> extern T dep_evt __attribute__((init_priority(200))); template<class T> T dep_evt{}; int* p = &dep_evt<int>;\n",
            "struct S { S(); }; using A __attribute__((init_priority(200))) = S;\n",
            "struct S { S(); }; using A [[gnu::init_priority(200)]] = S;\n",
            "struct S { S(); }; using A [[gnu::init_priority(0)]] = S;\n",
            "struct S { S(); }; struct C { using A [[gnu::init_priority(200)]] = S; };\n",
            "struct S { S(); }; struct C { using A __attribute__((init_priority(0))) = S; };\n",
            "struct S { S(); }; void f() { using A [[gnu::init_priority(200)]] = S; }\n",
            "struct S { S(); }; void f() { using A __attribute__((init_priority(0))) = S; }\n",
            "template<class T> using A [[gnu::init_priority(200)]] = T;\n",
            "template<class T> using A __attribute__((init_priority(0))) = T;\n",
            "struct C { template<class T> using A [[gnu::init_priority(200)]] = T; };\n",
            "struct C { __attribute__((init_priority(200))) friend void f(); };\n",
            "struct C { [[gnu::init_priority(200)]] friend void f(); };\n",
            "enum E { A [[gnu::init_priority(200)]] = 1 };\n",
            "enum class EC { A [[gnu::init_priority(0)]] = 1 };\n",
            "void f() { try {} catch ([[gnu::init_priority(200)]] int e) { (void)e; } }\n",
            "void f() { try {} catch (__attribute__((init_priority(200))) int e) { (void)e; } }\n",
        )):
            bad_p = tmp / f"bad_init_prio_{bad_idx}.cpp"
            bad_p.write_text(bad_code)
            p_bad = subprocess.run(
                [args.ycxx, "cxx", "--no-daemon", "--target=wasm32-unknown-unknown", "-fsyntax-only", str(bad_p)],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            )
            assert p_bad.returncode > 0, (
                f"expected bad init_priority case {bad_idx} to fail cleanly (rc={p_bad.returncode}): {bad_code}"
            )

        # Verify -fno-threadsafe-statics on threaded x86-64 emits inline guards with zero __cxa_guard_* references.
        x86_tss_src = tmp / "x86_tss.cpp"
        x86_tss_src.write_text("int mk(int x); int f(int x) { static int v = mk(x); return v; }\n")
        x86_tss_o = tmp / "x86_tss.o"
        run([
            args.ycxx, "cxx", "--no-daemon", "--target=x86_64-pc-linux-gnu",
            "-fno-threadsafe-statics", "-c", str(x86_tss_src), "-o", str(x86_tss_o),
        ])
        x86_obj_bytes = x86_tss_o.read_bytes()
        for guard_sym in (b"__cxa_guard_acquire", b"__cxa_guard_release", b"__cxa_guard_abort"):
            assert guard_sym not in x86_obj_bytes, f"unexpected {guard_sym!r} in -fno-threadsafe-statics x86-64 .o"

        # BUG-T5-I2-A1: Freestanding --no-entry and custom --entry must automatically execute
        # WASM_INIT_FUNCS constructors on exported calls without re-running on internal recursion.
        auto_ctor_src = tmp / "auto_ctors.cpp"
        auto_ctor_src.write_text(
            "volatile int g_val = 0;\n"
            "volatile int g_runs = 0;\n"
            "struct Init { Init() { g_val += 42; g_runs = g_runs + 1; } };\n"
            "Init g_init;\n"
            'extern "C" __attribute__((export_name("my_entry"))) void my_entry() {}\n'
            'extern "C" __attribute__((export_name("get_g"))) int get_g() { return g_val; }\n'
            'extern "C" __attribute__((export_name("fact"))) int fact(int n) {\n'
            "  if (n <= 1) return g_runs;\n"
            "  return n * fact(n - 1);\n"
            "}\n"
        )
        for triple, is_64 in (("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)):
            ac_o = tmp / f"auto_ctors_{triple}.o"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-c", str(auto_ctor_src), "-o", str(ac_o),
            ])
            validate(args.wasm_validate, ac_o, is_64)
            for tag, eflag in (("noentry", "-Wl,--no-entry"), ("custom", "-Wl,--entry=my_entry")):
                ac_wasm = tmp / f"auto_ctors_{triple}_{tag}.wasm"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-nostdlib", eflag, str(ac_o), "-o", str(ac_wasm),
                ])
                validate(args.wasm_validate, ac_wasm, is_64)
                assert invoke(args.wasmtime, ac_wasm, "get_g") == "42", (triple, tag)
                assert invoke(args.wasmtime, ac_wasm, "fact", (5,)) == "120", (triple, tag)
            optout_wasm = tmp / f"auto_ctors_{triple}_optout.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", "-Wl,--export=__wasm_call_ctors",
                str(ac_o), "-o", str(optout_wasm),
            ])
            validate(args.wasm_validate, optout_wasm, is_64)
            assert invoke(args.wasmtime, optout_wasm, "get_g") == "0", (triple, "optout")

        # BUG-T5-I2-A2: Function template Wasm import_module / import_name / export_name attributes
        # (GNU and [[clang::...]] spellings, explicit/implicit instantiation, redecl merge, explicit spec override).
        tmpl_attr_src = tmp / "tmpl_wasm_attrs.cpp"
        tmpl_attr_src.write_text(
            'template <typename T>\n'
            '__attribute__((import_module("myhost"), import_name("cb")))\n'
            'T host_tmpl(T x);\n'
            'template <typename T>\n'
            '[[clang::import_module("myhost"), clang::import_name("cb2")]]\n'
            'T host_tmpl2(T x);\n'
            'template <int K> int redecl_tmpl(int x);\n'
            'template <int K> __attribute__((export_name("redecl_exp")))\n'
            'int redecl_tmpl(int x) { return x + K; }\n'
            'template int redecl_tmpl<7>(int);\n'
            'template <int K> [[clang::export_name("imp_exp")]]\n'
            'int imp_tmpl(int x) { return x + K; }\n'
            'template <int K> __attribute__((export_name("spec_base")))\n'
            'int spec_tmpl(int x) { return x + K; }\n'
            'template <> __attribute__((export_name("spec_override")))\n'
            'int spec_tmpl<1>(int x) { return x + 100; }\n'
            'template <int K> __attribute__((export_name("spec_inherit_base")))\n'
            'int spec_inherit(int x) { return x + K; }\n'
            'template <> int spec_inherit<2>(int x) { return x + 200; }\n'
            'extern "C" __attribute__((export_name("caller"))) int caller(int x) {\n'
            '  return host_tmpl<int>(x) + host_tmpl2<int>(x) + imp_tmpl<5>(x) + spec_tmpl<1>(x) + spec_inherit<2>(x);\n'
            '}\n'
        )
        wat2wasm = shutil.which("wat2wasm")
        host_wasm = None
        if wat2wasm:
            host_wat = tmp / "myhost.wat"
            host_wat.write_text(
                '(module\n'
                '  (func (export "cb") (param i32) (result i32) local.get 0 i32.const 10 i32.add)\n'
                '  (func (export "cb2") (param i32) (result i32) local.get 0 i32.const 20 i32.add))\n'
            )
            host_wasm = tmp / "myhost.wasm"
            run([wat2wasm, str(host_wat), "-o", str(host_wasm)])
        for triple, is_64 in (("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)):
            ta_wasm = tmp / f"tmpl_attrs_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-nostdlib", "-Wl,--no-entry", str(tmpl_attr_src), "-o", str(ta_wasm),
            ])
            validate(args.wasm_validate, ta_wasm, is_64)
            exps = read_wasm_exports(ta_wasm)
            for want_exp in ("caller", "redecl_exp", "imp_exp", "spec_override", "spec_inherit_base"):
                assert want_exp in exps, (triple, want_exp, sorted(exps))
            if host_wasm is not None:
                p_call = run([args.wasmtime, "--preload", f"myhost={host_wasm}", "--invoke", "caller", str(ta_wasm), "5"])
                assert p_call.stdout.strip().splitlines()[-1].strip() == str((5 + 10) + (5 + 20) + (5 + 5) + (5 + 100) + (5 + 200)), (triple, p_call.stdout)
                p_redecl = run([args.wasmtime, "--preload", f"myhost={host_wasm}", "--invoke", "redecl_exp", str(ta_wasm), "5"])
                assert p_redecl.stdout.strip().splitlines()[-1].strip() == "12", (triple, p_redecl.stdout)
                p_imp = run([args.wasmtime, "--preload", f"myhost={host_wasm}", "--invoke", "imp_exp", str(ta_wasm), "5"])
                assert p_imp.stdout.strip().splitlines()[-1].strip() == "10", (triple, p_imp.stdout)
                p_spec = run([args.wasmtime, "--preload", f"myhost={host_wasm}", "--invoke", "spec_override", str(ta_wasm), "5"])
                assert p_spec.stdout.strip().splitlines()[-1].strip() == "105", (triple, p_spec.stdout)
                p_inh = run([args.wasmtime, "--preload", f"myhost={host_wasm}", "--invoke", "spec_inherit_base", str(ta_wasm), "5"])
                assert p_inh.stdout.strip().splitlines()[-1].strip() == "205", (triple, p_inh.stdout)

        # BUG-T5-I3-A1: export_name != name must NOT pollute WASM_SYMBOL_TABLE.
        # Covers: 1A archive non-hijacking (ycxx linker & wasm-ld), 1B cross-TU non-exported fn,
        # 1C same-TU data variable collision, 1D weak export_name overridden by strong non-exported fn.
        h2_lib_src = tmp / "h2_lib.cpp"
        h2_lib_src.write_text('extern "C" int helper_fn(int x) { return x + 1000; }\n')
        h2_tu1_src = tmp / "h2_tu1.cpp"
        h2_tu1_src.write_text(
            'extern "C" int helper_fn(int x);\n'
            'extern "C" __attribute__((export_name("call_helper"))) int call_helper(int x) { return helper_fn(x); }\n'
        )
        h2_tu2_src = tmp / "h2_tu2.cpp"
        h2_tu2_src.write_text(
            'extern "C" __attribute__((export_name("helper_fn"))) int exported_impl(int x) { return x + 1; }\n'
        )
        p3_tu1_src = tmp / "p3_tu1.cpp"
        p3_tu1_src.write_text(
            'extern "C" int bar(int x) { return x + 100; }\n'
            'extern "C" __attribute__((export_name("call_bar"))) int call_bar(int x) { return bar(x); }\n'
        )
        p3_tu2_src = tmp / "p3_tu2.cpp"
        p3_tu2_src.write_text(
            'extern "C" __attribute__((export_name("bar"))) int foo(int x) { return x + 1; }\n'
        )
        p4_same_src = tmp / "p4_same_tu.cpp"
        p4_same_src.write_text(
            'extern "C" int bar = 42;\n'
            'extern "C" __attribute__((export_name("bar"))) int foo(int x) { return bar + x; }\n'
        )
        k2_weak_src = tmp / "k2_weak.cpp"
        k2_weak_src.write_text(
            'extern "C" __attribute__((weak, export_name("wk_exp"))) int wk_fn(int x) { return x + 1; }\n'
        )
        k2_strong_src = tmp / "k2_strong.cpp"
        k2_strong_src.write_text(
            'extern "C" int wk_fn(int x) { return x + 100; }\n'
            'extern "C" __attribute__((export_name("call_wk"))) int call_wk(int x) { return wk_fn(x); }\n'
        )
        wasm_ld_bin = shutil.which("wasm-ld")
        for triple, is_64 in (("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)):
            def compile_obj(src, name):
                out_o = tmp / f"{name}_{triple}.o"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                    "-c", str(src), "-o", str(out_o),
                ])
                validate(args.wasm_validate, out_o, is_64)
                return out_o

            # 1A: archive non-hijacking
            h2_lib_o = compile_obj(h2_lib_src, "h2_lib")
            h2_tu1_o = compile_obj(h2_tu1_src, "h2_tu1")
            h2_tu2_o = compile_obj(h2_tu2_src, "h2_tu2")
            h2_a = tmp / f"libh2_{triple}.a"
            run([args.ycxx, "archive", "-o", str(h2_a), str(h2_lib_o)])
            h2_wasm = tmp / f"h2_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", str(h2_tu1_o), str(h2_tu2_o), str(h2_a), "-o", str(h2_wasm),
            ])
            validate(args.wasm_validate, h2_wasm, is_64)
            assert invoke(args.wasmtime, h2_wasm, "call_helper", (5,)) == "1005", (triple, "1A ycxx")
            assert invoke(args.wasmtime, h2_wasm, "helper_fn", (5,)) == "6", (triple, "1A ycxx exp")
            if wasm_ld_bin:
                h2_lld = tmp / f"h2_lld_{triple}.wasm"
                lld_cmd = [wasm_ld_bin, "--no-entry"]
                if is_64:
                    lld_cmd.append("-mwasm64")
                lld_cmd.extend([str(h2_tu1_o), str(h2_tu2_o), str(h2_a), "-o", str(h2_lld)])
                run(lld_cmd)
                validate(args.wasm_validate, h2_lld, is_64)
                assert invoke(args.wasmtime, h2_lld, "call_helper", (5,)) == "1005", (triple, "1A wasm-ld")
                assert invoke(args.wasmtime, h2_lld, "helper_fn", (5,)) == "6", (triple, "1A wasm-ld exp")

            # 1B: cross-TU non-exported fn with same name as export_name
            p3_tu1_o = compile_obj(p3_tu1_src, "p3_tu1")
            p3_tu2_o = compile_obj(p3_tu2_src, "p3_tu2")
            p3_wasm = tmp / f"p3_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", str(p3_tu1_o), str(p3_tu2_o), "-o", str(p3_wasm),
            ])
            validate(args.wasm_validate, p3_wasm, is_64)
            assert invoke(args.wasmtime, p3_wasm, "call_bar", (5,)) == "105", (triple, "1B")
            assert invoke(args.wasmtime, p3_wasm, "bar", (5,)) == "6", (triple, "1B exp")

            # 1C: same-TU data variable with same name as export_name
            p4_o = compile_obj(p4_same_src, "p4_same")
            p4_wasm = tmp / f"p4_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", str(p4_o), "-o", str(p4_wasm),
            ])
            validate(args.wasm_validate, p4_wasm, is_64)
            assert invoke(args.wasmtime, p4_wasm, "bar", (5,)) == "47", (triple, "1C")

            # 1D: weak export_name overridden by strong non-exported fn (both link orders) + un-overridden weak
            k2_w_o = compile_obj(k2_weak_src, "k2_weak")
            k2_s_o = compile_obj(k2_strong_src, "k2_strong")
            for tag, objs in (("ws", (k2_w_o, k2_s_o)), ("sw", (k2_s_o, k2_w_o))):
                k2_wasm = tmp / f"k2_{tag}_{triple}.wasm"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-nostdlib", "-Wl,--no-entry", str(objs[0]), str(objs[1]), "-o", str(k2_wasm),
                ])
                validate(args.wasm_validate, k2_wasm, is_64)
                assert invoke(args.wasmtime, k2_wasm, "call_wk", (5,)) == "105", (triple, "1D", tag)
                k2_exps = read_wasm_exports(k2_wasm)
                assert "wk_exp" not in k2_exps and "wk_fn" not in k2_exps, (triple, "1D", tag, sorted(k2_exps))
            k2_only_wasm = tmp / f"k2_only_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-nostdlib", "-Wl,--no-entry", str(k2_w_o), "-o", str(k2_only_wasm),
            ])
            validate(args.wasm_validate, k2_only_wasm, is_64)
            assert invoke(args.wasmtime, k2_only_wasm, "wk_exp", (5,)) == "6", (triple, "1D weak alone")

        # BUG-T5-I3-A2: Out-of-line plain & template ctors/dtors, out-of-line class template members
        # (GNU, [[clang::...]], trailing __attribute__), and out-of-line member function templates.
        ool_attr_src = tmp / "ool_wasm_attrs.cpp"
        ool_attr_src.write_text(
            "struct Plain {\n"
            "  Plain();\n"
            "  ~Plain();\n"
            "};\n"
            '__attribute__((export_name("e_plain_ctor"))) Plain::Plain() {}\n'
            '__attribute__((export_name("e_plain_dtor"))) Plain::~Plain() {}\n'
            "template <typename T>\n"
            "struct TBox {\n"
            "  TBox();\n"
            "  ~TBox();\n"
            "  static int ool_def_gnu(T x);\n"
            "  static int ool_def_cxx(T x);\n"
            "  static int ool_def_trail(T x);\n"
            "  template <typename U>\n"
            "  static int ool_mem_tmpl(T x, U y);\n"
            "};\n"
            'template <typename T> __attribute__((export_name("e_tbox_ctor"))) TBox<T>::TBox() {}\n'
            'template <typename T> TBox<T>::~TBox() __attribute__((export_name("e_tbox_dtor"))) {}\n'
            'template <typename T> __attribute__((export_name("e_tbox_gnu")))\n'
            "int TBox<T>::ool_def_gnu(T x) { return static_cast<int>(x) + 10; }\n"
            'template <typename T> [[clang::export_name("e_tbox_cxx")]]\n'
            "int TBox<T>::ool_def_cxx(T x) { return static_cast<int>(x) + 20; }\n"
            "template <typename T>\n"
            'int TBox<T>::ool_def_trail(T x) __attribute__((export_name("e_tbox_trail"))) {\n'
            "  return static_cast<int>(x) + 30;\n"
            "}\n"
            "template <typename T> template <typename U>\n"
            '__attribute__((export_name("e_tbox_mem_tmpl")))\n'
            "int TBox<T>::ool_mem_tmpl(T x, U y) {\n"
            "  return static_cast<int>(x) + static_cast<int>(y) + 40;\n"
            "}\n"
            'extern "C" __attribute__((export_name("driver"))) int driver() {\n'
            "  Plain p;\n"
            "  TBox<int> tb;\n"
            "  return TBox<int>::ool_def_gnu(1) + TBox<int>::ool_def_cxx(1)\n"
            "       + TBox<int>::ool_def_trail(1) + TBox<int>::ool_mem_tmpl(1, 2);\n"
            "}\n"
        )
        for triple, is_64 in (("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)):
            ool_wasm = tmp / f"ool_attrs_{triple}.wasm"
            run([
                args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                "-std=c++26", "-ffreestanding", "-fno-exceptions", "-fno-rtti",
                "-nostdlib", "-Wl,--no-entry", str(ool_attr_src), "-o", str(ool_wasm),
            ])
            validate(args.wasm_validate, ool_wasm, is_64)
            exps = read_wasm_exports(ool_wasm)
            for want in ("driver", "e_plain_ctor", "e_plain_dtor", "e_tbox_ctor", "e_tbox_dtor",
                         "e_tbox_gnu", "e_tbox_cxx", "e_tbox_trail", "e_tbox_mem_tmpl"):
                assert want in exps, (triple, want, sorted(exps))
            assert invoke(args.wasmtime, ool_wasm, "e_plain_ctor", (1024,)) == "1024", (triple, "e_plain_ctor")
            assert invoke(args.wasmtime, ool_wasm, "e_plain_dtor", (1024,)) == "1024", (triple, "e_plain_dtor")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_ctor", (1024,)) == "1024", (triple, "e_tbox_ctor")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_dtor", (1024,)) == "1024", (triple, "e_tbox_dtor")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_gnu", (5,)) == "15", (triple, "e_tbox_gnu")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_cxx", (5,)) == "25", (triple, "e_tbox_cxx")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_trail", (5,)) == "35", (triple, "e_tbox_trail")
            assert invoke(args.wasmtime, ool_wasm, "e_tbox_mem_tmpl", (5, 6)) == "51", (triple, "e_tbox_mem_tmpl")
            assert invoke(args.wasmtime, ool_wasm, "driver") == "106", (triple, "driver")

    print("unit.wasm_freestanding: PASS")


if __name__ == "__main__":
    main()
