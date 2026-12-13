#!/usr/bin/env python3
"""Bidirectional ycxx <-> Clang 23 mixed-object WebAssembly ABI oracle tests (wasm32 & wasm64)."""

import argparse
import pathlib
import subprocess
import tempfile

WASM_MAGIC = b"\x00asm\x01\x00\x00\x00"


def run(cmd, cwd=None):
    proc = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if proc.returncode != 0:
        raise AssertionError(
            f"command failed ({proc.returncode}): {' '.join(map(str, cmd))}\n"
            f"stdout:\n{proc.stdout}\nstderr:\n{proc.stderr}"
        )
    return proc


def validate_wasm(tool, path, is_64):
    cmd = [tool]
    if is_64:
        cmd.append("--enable-memory64")
    cmd.append(str(path))
    run(cmd)


def invoke(wasmtime, wasm_path, func, args=()):
    cmd = [wasmtime, "--invoke", func, str(wasm_path), *(str(a) for a in args)]
    proc = run(cmd)
    lines = [ln.strip() for ln in proc.stdout.splitlines() if ln.strip()]
    return lines[-1] if lines else ""


def read_wasm_exports(wasm_path):
    data = pathlib.Path(wasm_path).read_bytes()
    assert data[:8] == WASM_MAGIC
    pos = 8

    def uleb():
        nonlocal pos
        val = 0
        shift = 0
        while True:
            b = data[pos]
            pos += 1
            val |= (b & 0x7F) << shift
            if not (b & 0x80):
                return val
            shift += 7

    exports = {}
    while pos < len(data):
        sec_id = data[pos]
        pos += 1
        sec_len = uleb()
        sec_end = pos + sec_len
        if sec_id == 7:
            for _ in range(uleb()):
                nlen = uleb()
                name = data[pos:pos + nlen].decode("utf-8")
                pos += nlen
                kind = data[pos]
                pos += 1
                idx = uleb()
                exports[name] = (kind, idx)
        pos = sec_end
    return exports


def compile_ycxx(ycxx, triple, src, obj, extra=()):
    run([ycxx, "cxx", "--no-daemon", f"--target={triple}", "-fno-rtti", "-fno-exceptions", *extra, "-c", str(src), "-o", str(obj)])


def compile_clang(clangxx, triple, src, obj, extra=()):
    run([
        clangxx, f"--target={triple}", "-std=c++26", "-fno-rtti", "-fno-exceptions",
        "-O0", *extra, "-c", str(src), "-o", str(obj),
    ])


def link_and_check(ycxx, wasm_ld, wasm_validate, wasmtime, triple, is_64, inputs, exports, tmp, label, checks):
    # 1. Link with ycxx native static Wasm linker
    out_ycxx = tmp / f"{label}_ycxx.wasm"
    ycxx_cmd = [ycxx, "cxx", "--no-daemon", f"--target={triple}", "-nostdlib", "-Wl,--no-entry"]
    for exp in exports:
        ycxx_cmd.append(f"-Wl,--export={exp}")
    ycxx_cmd.extend(str(p) for p in inputs)
    ycxx_cmd.extend(["-o", str(out_ycxx)])
    run(ycxx_cmd)
    validate_wasm(wasm_validate, out_ycxx, is_64)

    # 2. Link with wasm-ld
    out_lld = tmp / f"{label}_lld.wasm"
    lld_cmd = [wasm_ld, "--no-entry"]
    if is_64:
        lld_cmd.append("-mwasm64")
    for exp in exports:
        lld_cmd.append(f"--export={exp}")
    lld_cmd.extend(str(p) for p in inputs)
    lld_cmd.extend(["-o", str(out_lld)])
    run(lld_cmd)
    validate_wasm(wasm_validate, out_lld, is_64)

    # 3. Execute both in wasmtime and verify identical expected outputs
    for func, args, expected in checks:
        got_ycxx = invoke(wasmtime, out_ycxx, func, args)
        got_lld = invoke(wasmtime, out_lld, func, args)
        assert got_ycxx == str(expected), f"{label} [ycxx link] {func}{args}: got {got_ycxx}, expected {expected}"
        assert got_lld == str(expected), f"{label} [wasm-ld] {func}{args}: got {got_lld}, expected {expected}"


SHARED_HEADER = r"""
#pragma once
#include <stdarg.h>
using int8_t = __INT8_TYPE__;
using uint8_t = __UINT8_TYPE__;
using int16_t = __INT16_TYPE__;
using uint16_t = __UINT16_TYPE__;
using int32_t = __INT32_TYPE__;
using uint32_t = __UINT32_TYPE__;
using int64_t = __INT64_TYPE__;
using uint64_t = __UINT64_TYPE__;

// 1. Scalars & small-int extension
extern "C" int32_t abi_scalars(bool b, int8_t s8, uint8_t u8, int16_t s16, uint16_t u16,
                               int32_t s32, int64_t s64, float f32, double f64, int* p);
extern "C" int8_t abi_ret_i8(int32_t x);
extern "C" uint16_t abi_ret_u16(int32_t x);

// 2. Empty & singleton trivially-copyable structs
struct Empty {};
struct SingleI32 { int32_t v; };
struct SingleArr { int64_t a[1]; };
union SingleUnion { double d; };
struct EboSingle : Empty { int32_t v; };
struct NuaSingle { [[no_unique_address]] Empty e; int32_t v; };
struct SingleBitfield { int32_t bf : 17; };

extern "C" SingleI32 abi_singletons(Empty e, SingleI32 s1, SingleArr s2, SingleUnion s3,
                                    EboSingle s4, NuaSingle s5, SingleBitfield s6);
extern "C" Empty abi_ret_empty(int32_t* out, int32_t v);

// 3. Indirect structs & sret returns (over-aligned, multi-field, non-trivial, _Complex)
struct alignas(16) OverAligned { int32_t v; };
struct Pair { int32_t a; int64_t b; };
struct NonTrivial {
  int32_t v;
  NonTrivial(int32_t x) : v(x) {}
  NonTrivial(const NonTrivial& o) : v(o.v + 1) {}
  ~NonTrivial() {}
};
struct TwoEmpty { Empty e1; Empty e2; };
union MultiUnion { int32_t i; double d; };

extern "C" Pair abi_indirect(OverAligned oa, Pair p, NonTrivial nt, TwoEmpty te, MultiUnion mu);
extern "C" NonTrivial abi_ret_nontrivial(int32_t x);

// 4. __int128 / unsigned __int128
extern "C" __int128 abi_i128(__int128 a, unsigned __int128 b, int32_t k);

// 5. long double (IEEE binary128)
extern "C" long double abi_f128(long double a, long double b, bool pick_b);

// 6. Variadic functions (scalars, 128-bit, singletons, indirect structs, _Complex)
struct SingleI8 { int8_t c; };
struct SingleF32 { float f; };
struct SingleF64 { double d; };
struct SmallPair { int8_t a; int16_t b; };
extern "C" int64_t abi_varargs(int32_t n, ...);
extern "C" int32_t abi_varargs_agg(int32_t tag, ...);

// 6b. Itanium §5.1.8 substitutions for _BitInt(N) and _Complex T
struct MangleTag {};
int32_t abi_mangle_complex(_Complex double a, _Complex double b);
int32_t abi_mangle_bitint(_BitInt(16) a, _BitInt(16) b);
int32_t abi_mangle_mixed(_Complex double a, _Complex double b, MangleTag* p, MangleTag* q);

// 6c. Diamond virtual inheritance under -fno-rtti (construction vtables)
struct VTop {
  int32_t top;
  VTop(int32_t t);
  virtual ~VTop();
  virtual int32_t get() const;
};
struct VLeft : virtual VTop {
  int32_t l;
  VLeft(int32_t t, int32_t a);
  ~VLeft() override;
};
struct VRight : virtual VTop {
  int32_t r;
  VRight(int32_t t, int32_t b);
  ~VRight() override;
};
struct VDiamond : VLeft, VRight {
  int32_t d;
  VDiamond(int32_t t, int32_t a, int32_t b, int32_t c);
  ~VDiamond() override;
  int32_t get() const override;
};

// 7. PMF & 8. Virtual calls + MI thunks + 9. Ctor/Dtor returning this
struct VBase1 {
  int32_t x;
  VBase1(int32_t v);
  virtual ~VBase1();
  virtual int32_t get1() const;
  int32_t add1(int32_t d) const;
};
struct VBase2 {
  int32_t y;
  VBase2(int32_t v);
  virtual ~VBase2();
  virtual int32_t get2() const;
  virtual int32_t mix(int32_t k) const;
};
struct VDerived : VBase1, VBase2 {
  int32_t z;
  VDerived(int32_t a, int32_t b, int32_t c);
  ~VDerived() override;
  int32_t get1() const override;
  int32_t get2() const override;
  int32_t mix(int32_t k) const override;
};

int32_t abi_pmf_call(const VBase1& b1, int32_t (VBase1::*pmf)(int32_t) const, int32_t d);
int32_t abi_pmf_vcall(const VBase2& b2, int32_t (VBase2::*pmf)(int32_t) const, int32_t k);
int32_t abi_virtual_mi(const VBase1* b1, const VBase2* b2, int32_t k);

// 11. Weak / COMDAT templates & inline functions
template <typename T>
inline T comdat_add(T a, T b) { return a + b + 3; }

extern "C" __attribute__((weak)) int32_t weak_override(int32_t x);
"""

CALLEE_CPP = r"""
#include "abi.hpp"

void operator delete(void*) noexcept {}
void operator delete(void*, __SIZE_TYPE__) noexcept {}

extern "C" int32_t abi_scalars(bool b, int8_t s8, uint8_t u8, int16_t s16, uint16_t u16,
                               int32_t s32, int64_t s64, float f32, double f64, int* p) {
  int32_t r = (b ? 1 : 0) + int32_t(s8) + int32_t(u8) + int32_t(s16) + int32_t(u16) +
              s32 + int32_t(s64) + int32_t(f32) + int32_t(f64) + *p;
  *p = r;
  return r;
}

extern "C" int8_t abi_ret_i8(int32_t x) { return static_cast<int8_t>(x); }
extern "C" uint16_t abi_ret_u16(int32_t x) { return static_cast<uint16_t>(x); }

extern "C" SingleI32 abi_singletons(Empty, SingleI32 s1, SingleArr s2, SingleUnion s3,
                                    EboSingle s4, NuaSingle s5, SingleBitfield s6) {
  return SingleI32{s1.v + int32_t(s2.a[0]) + int32_t(s3.d) + s4.v + s5.v + s6.bf};
}

extern "C" Empty abi_ret_empty(int32_t* out, int32_t v) {
  *out = v * 2;
  return Empty{};
}

extern "C" Pair abi_indirect(OverAligned oa, Pair p, NonTrivial nt, TwoEmpty, MultiUnion mu) {
  return Pair{oa.v + p.a + nt.v + mu.i, p.b + 9};
}

extern "C" NonTrivial abi_ret_nontrivial(int32_t x) { return NonTrivial{x + 10}; }

extern "C" __int128 abi_i128(__int128 a, unsigned __int128 b, int32_t k) {
  return a + static_cast<__int128>(b) + static_cast<__int128>(k);
}

extern "C" long double abi_f128(long double a, long double b, bool pick_b) {
  return pick_b ? b : a;
}

extern "C" int64_t abi_varargs(int32_t n, ...) {
  va_list ap;
  va_start(ap, n);
  int64_t sum = 0;
  for (int32_t i = 0; i < n; ++i) {
    if (i == 0) sum += va_arg(ap, int32_t);
    else if (i == 1) sum += va_arg(ap, int64_t);
    else if (i == 2) sum += static_cast<int64_t>(va_arg(ap, double));
    else if (i == 3) sum += *va_arg(ap, int32_t*);
    else sum += static_cast<int64_t>(va_arg(ap, __int128));
  }
  va_end(ap);
  return sum;
}

extern "C" int32_t abi_varargs_agg(int32_t tag, ...) {
  va_list ap;
  va_start(ap, tag);
  int32_t a = va_arg(ap, int32_t);
  SingleI8 s8 = va_arg(ap, SingleI8);
  SingleI32 s32 = va_arg(ap, SingleI32);
  SingleF32 sf32 = va_arg(ap, SingleF32);
  SingleF64 sf64 = va_arg(ap, SingleF64);
  SmallPair sp = va_arg(ap, SmallPair);
  Pair pr = va_arg(ap, Pair);
  OverAligned oa = va_arg(ap, OverAligned);
  SingleUnion u1 = va_arg(ap, SingleUnion);
  MultiUnion u2 = va_arg(ap, MultiUnion);
  _Complex float cf = va_arg(ap, _Complex float);
  _Complex double cd = va_arg(ap, _Complex double);
  int32_t tail = va_arg(ap, int32_t);
  va_end(ap);
  return a + int32_t(s8.c) + s32.v + int32_t(sf32.f) + int32_t(sf64.d) +
         int32_t(sp.a) + int32_t(sp.b) + pr.a + int32_t(pr.b) + oa.v +
         int32_t(u1.d) + int32_t(u2.d) + int32_t(__real__ cf) + int32_t(__imag__ cf) +
         int32_t(__real__ cd) + int32_t(__imag__ cd) + tail;
}

int32_t abi_mangle_complex(_Complex double a, _Complex double b) {
  return int32_t(__real__ a) * 10 + int32_t(__imag__ b);
}
int32_t abi_mangle_bitint(_BitInt(16), _BitInt(16)) { return 16; }
int32_t abi_mangle_mixed(_Complex double a, _Complex double b, MangleTag* p, MangleTag* q) {
  return int32_t(__real__ a + __real__ b) + (p == q ? 100 : 0);
}

VTop::VTop(int32_t t) : top(t) {}
VTop::~VTop() {}
int32_t VTop::get() const { return top; }
VLeft::VLeft(int32_t t, int32_t a) : VTop(t), l(a) {}
VLeft::~VLeft() {}
VRight::VRight(int32_t t, int32_t b) : VTop(t), r(b) {}
VRight::~VRight() {}

VBase1::VBase1(int32_t v) : x(v) {}
VBase1::~VBase1() {}
int32_t VBase1::get1() const { return x; }
int32_t VBase1::add1(int32_t d) const { return x + d; }

VBase2::VBase2(int32_t v) : y(v) {}
VBase2::~VBase2() {}
int32_t VBase2::get2() const { return y; }
int32_t VBase2::mix(int32_t k) const { return y + k; }

VDerived::VDerived(int32_t a, int32_t b, int32_t c) : VBase1(a), VBase2(b), z(c) {}
VDerived::~VDerived() {}
int32_t VDerived::get1() const { return x + z; }
int32_t VDerived::get2() const { return y + z * 2; }
int32_t VDerived::mix(int32_t k) const { return x + y + z + k; }

int32_t abi_pmf_call(const VBase1& b1, int32_t (VBase1::*pmf)(int32_t) const, int32_t d) {
  return (b1.*pmf)(d);
}
int32_t abi_pmf_vcall(const VBase2& b2, int32_t (VBase2::*pmf)(int32_t) const, int32_t k) {
  return (b2.*pmf)(k);
}
int32_t abi_virtual_mi(const VBase1* b1, const VBase2* b2, int32_t k) {
  return b1->get1() + b2->get2() + b2->mix(k);
}

extern "C" int32_t callee_comdat(int32_t a, int32_t b) { return comdat_add(a, b); }
extern "C" __attribute__((weak)) int32_t weak_override(int32_t x) { return x + 100; }
"""

CALLER_CPP = r"""
#include "abi.hpp"

extern "C" int32_t callee_comdat(int32_t a, int32_t b);

// Strong definition overrides weak_override in callee.
extern "C" int32_t weak_override(int32_t x) { return x + 7; }

extern "C" int32_t test_scalars() {
  int cell = 10;
  int32_t r = abi_scalars(true, int8_t(-5), uint8_t(200), int16_t(-300), uint16_t(400),
                          1000, int64_t(2000), 3.0f, 4.0, &cell);
  // 1 - 5 + 200 - 300 + 400 + 1000 + 2000 + 3 + 4 + 10 = 3313
  int32_t i8r = abi_ret_i8(-42);
  int32_t u16r = abi_ret_u16(50000);
  if (cell != 3313) return -1;
  return r + i8r + u16r;  // 3313 - 42 + 50000 = 53271
}

extern "C" int32_t test_singletons() {
  SingleI32 r = abi_singletons(Empty{}, SingleI32{10}, SingleArr{{20}}, SingleUnion{30.0},
                               EboSingle{{}, 40}, NuaSingle{{}, 50}, SingleBitfield{-7});
  int32_t out = 0;
  (void)abi_ret_empty(&out, 11);
  return r.v + out;  // (10+20+30+40+50-7) + 22 = 165
}

extern "C" int32_t test_indirect() {
  MultiUnion mu{};
  mu.i = 5;
  NonTrivial local_nt(4);
  Pair p = abi_indirect(OverAligned{3}, Pair{10, 20}, local_nt, TwoEmpty{}, mu);
  // NonTrivial copy ctor adds +1 -> nt.v == 5; p.a = 3+10+5+5 = 23; p.b = 20+9 = 29
  NonTrivial nt2 = abi_ret_nontrivial(7);  // 17
  return p.a * 1000 + int32_t(p.b) * 10 + nt2.v;  // 23000 + 290 + 17 = 23307
}

extern "C" int32_t test_i128() {
  __int128 a = (static_cast<__int128>(1) << 70) + 123;
  unsigned __int128 b = (static_cast<unsigned __int128>(2) << 70) + 456;
  __int128 r = abi_i128(a, b, 21);
  int64_t hi = static_cast<int64_t>(r >> 70);
  int64_t lo = static_cast<int64_t>(r & 0xFFFF);
  return int32_t(hi * 1000 + lo);  // 3 * 1000 + 600 = 3600
}

extern "C" int32_t test_f128() {
  union F128Bits { long double ld; uint64_t u[2]; };
  F128Bits a{};
  a.u[0] = 0x1122334455667788ULL;
  a.u[1] = 0x3FFF000000000000ULL;
  F128Bits b{};
  b.u[0] = 0x99AABBCCDDEEFF00ULL;
  b.u[1] = 0x4000000000000000ULL;
  F128Bits r1{};
  r1.ld = abi_f128(a.ld, b.ld, false);
  F128Bits r2{};
  r2.ld = abi_f128(a.ld, b.ld, true);
  bool ok = (r1.u[0] == a.u[0] && r1.u[1] == a.u[1] && r2.u[0] == b.u[0] && r2.u[1] == b.u[1]);
  return ok ? 128 : -1;
}

extern "C" int32_t test_varargs() {
  int32_t cell = 40;
  int64_t s = abi_varargs(5, int32_t(10), int64_t(200), 30.0, &cell, static_cast<__int128>(500));
  return int32_t(s);  // 780
}

extern "C" int32_t test_varargs_agg() {
  MultiUnion u2{};
  u2.d = 19.0;
  return abi_varargs_agg(0, int32_t(1), SingleI8{-2}, SingleI32{3}, SingleF32{4.0f}, SingleF64{5.0},
                         SmallPair{6, 7}, Pair{8, 9}, OverAligned{10}, SingleUnion{12.0}, u2,
                         __builtin_complex(13.0f, 14.0f), __builtin_complex(15.0, 16.0), int32_t(17));
  // 1 - 2 + 3 + 4 + 5 + 6 + 7 + 8 + 9 + 10 + 12 + 19 + 13 + 14 + 15 + 16 + 17 = 157
}

extern "C" int32_t test_mangle_subs() {
  MangleTag tag{};
  _BitInt(16) bi{};
  return abi_mangle_complex(__builtin_complex(3.0, 1.0), __builtin_complex(2.0, 7.0)) +
         abi_mangle_bitint(bi, bi) +
         abi_mangle_mixed(__builtin_complex(4.0, 0.0), __builtin_complex(5.0, 0.0), &tag, &tag);
  // 37 + 16 + 109 = 162
}

VDiamond::VDiamond(int32_t t, int32_t a, int32_t b, int32_t c) : VTop(t), VLeft(t, a), VRight(t, b), d(c) {}
VDiamond::~VDiamond() {}
int32_t VDiamond::get() const { return top + l + r + d; }

extern "C" int32_t test_diamond_no_rtti() {
  VDiamond dm(10, 20, 30, 40);
  const VTop* p = &dm;
  return p->get();  // 100
}

extern "C" int32_t test_oop_pmf() {
  VDerived d(10, 20, 30);
  int32_t m1 = abi_pmf_call(d, &VBase1::add1, 5);   // 15
  int32_t m2 = abi_pmf_vcall(d, &VBase2::mix, 7);   // 10+20+30+7 = 67
  int32_t m3 = abi_virtual_mi(&d, &d, 4);           // (10+30) + (20+60) + (10+20+30+4) = 40 + 80 + 64 = 184
  return m1 + m2 + m3;  // 266
}

extern "C" int32_t test_comdat_weak() {
  return comdat_add(10, 20) + callee_comdat(1, 2) + weak_override(5);  // 33 + 6 + 12 = 51
}
"""

CUSTOM_EXPORT_CPP = r"""
extern "C" __attribute__((export_name("my_exported_fn"))) int32_t orig_fn(int32_t x) { return x + 10; }
"""

EXPORT_DYNAMIC_CPP = r"""
extern "C" __attribute__((visibility("default"))) int32_t def_vis_fn(int32_t x) { return x + 7; }
extern "C" __attribute__((visibility("default"))) int32_t dyn_fn(int32_t x) { return x + 11; }
extern "C" __attribute__((visibility("hidden"))) int32_t hid_fn(int32_t x) { return x + 13; }
extern "C" __attribute__((visibility("default"))) int32_t dyn_data = 123;
extern "C" __attribute__((visibility("hidden"))) int32_t hid_data = 456;
extern "C" __attribute__((export_name("custom_exp"))) int32_t call_def(int32_t x) { return def_vis_fn(x) + hid_fn(x); }
"""

YCXX_DYNAMIC_CPP = r"""
extern "C" __attribute__((visibility("default"))) int32_t api_fn(int32_t x) { return x + 3; }
extern "C" int32_t default_unannotated(int32_t x) { return x + 4; }
extern "C" __attribute__((visibility("hidden"))) int32_t priv_fn(int32_t x) { return x + 5; }
extern "C" __attribute__((visibility("default"))) int32_t api_data = 77;
extern "C" __attribute__((visibility("hidden"))) int32_t priv_data = 88;
"""

CTOR_A_CPP = r"""
extern "C" void record_ctor(int step);
static __attribute__((constructor(101))) void ctor_a1() { record_ctor(1); }
static __attribute__((constructor(250))) void ctor_a2() { record_ctor(4); }
"""

CTOR_B_CPP = r"""
extern "C" void __wasm_call_ctors();
static int g_seq = 0;
extern "C" void record_ctor(int step) { g_seq = g_seq * 10 + step; }
static __attribute__((constructor(150))) void ctor_b1() { record_ctor(2); }
static __attribute__((constructor(200))) void ctor_b2() { record_ctor(3); }
static __attribute__((constructor)) void ctor_b3() { record_ctor(5); }
extern "C" int test_ctors() {
  __wasm_call_ctors();
  return g_seq;  // 12345
}
"""


def main():
    p = argparse.ArgumentParser()
    p.add_argument("ycxx")
    p.add_argument("clangxx")
    p.add_argument("wasm_validate")
    p.add_argument("wasm_ld")
    p.add_argument("wasmtime")
    p.add_argument("ar")
    args = p.parse_args()

    with tempfile.TemporaryDirectory(prefix="ycxx_wasm_oracle_") as td:
        tmp = pathlib.Path(td)
        (tmp / "abi.hpp").write_text(SHARED_HEADER)
        callee_src = tmp / "callee.cpp"
        caller_src = tmp / "caller.cpp"
        ctor_a_src = tmp / "ctor_a.cpp"
        ctor_b_src = tmp / "ctor_b.cpp"
        callee_src.write_text(CALLEE_CPP)
        caller_src.write_text(CALLER_CPP)
        ctor_a_src.write_text(CTOR_A_CPP)
        ctor_b_src.write_text(CTOR_B_CPP)

        abi_exports = [
            "test_scalars", "test_singletons", "test_indirect",
            "test_i128", "test_f128", "test_varargs", "test_varargs_agg",
            "test_mangle_subs", "test_diamond_no_rtti", "test_oop_pmf", "test_comdat_weak",
        ]
        abi_checks = [
            ("test_scalars", (), 53271),
            ("test_singletons", (), 165),
            ("test_indirect", (), 23307),
            ("test_i128", (), 3600),
            ("test_f128", (), 128),
            ("test_varargs", (), 780),
            ("test_varargs_agg", (), 157),
            ("test_mangle_subs", (), 162),
            ("test_diamond_no_rtti", (), 100),
            ("test_oop_pmf", (), 266),
            ("test_comdat_weak", (), 51),
        ]

        for triple, is_64 in [("wasm32-unknown-unknown", False), ("wasm64-unknown-unknown", True)]:
            tag = "wasm64" if is_64 else "wasm32"
            inc = (f"-I{tmp}",)

            y_callee = tmp / f"y_callee_{tag}.o"
            y_caller = tmp / f"y_caller_{tag}.o"
            c_callee = tmp / f"c_callee_{tag}.o"
            c_caller = tmp / f"c_caller_{tag}.o"

            compile_ycxx(args.ycxx, triple, callee_src, y_callee, inc)
            compile_ycxx(args.ycxx, triple, caller_src, y_caller, inc)
            compile_clang(args.clangxx, triple, callee_src, c_callee, inc)
            compile_clang(args.clangxx, triple, caller_src, c_caller, inc)

            for obj in (y_callee, y_caller, c_callee, c_caller):
                assert obj.read_bytes().startswith(WASM_MAGIC)
                validate_wasm(args.wasm_validate, obj, is_64)

            # Direction 1: ycxx caller -> clang callee (both linkers)
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [y_caller, c_callee], abi_exports, tmp, f"{tag}_y2c", abi_checks,
            )

            # Direction 2: clang caller -> ycxx callee (both linkers)
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [c_caller, y_callee], abi_exports, tmp, f"{tag}_c2y", abi_checks,
            )

            # Direction 3: GNU ar archive interop (ycxx archive of ycxx .o + clang caller, and llvm-ar of clang .o + ycxx caller)
            y_ar = tmp / f"liby_{tag}.a"
            c_ar = tmp / f"libc_{tag}.a"
            run([args.ycxx, "archive", "-o", str(y_ar), str(y_callee)])
            run([args.ar, "rcs", str(c_ar), str(c_callee)])
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [c_caller, y_ar], abi_exports, tmp, f"{tag}_c2yar", abi_checks,
            )
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [y_caller, c_ar], abi_exports, tmp, f"{tag}_y2car", abi_checks,
            )

            # Static constructor priority ordering across mixed ycxx + Clang TUs (both directions, both linkers)
            y_ca = tmp / f"y_ca_{tag}.o"
            y_cb = tmp / f"y_cb_{tag}.o"
            c_ca = tmp / f"c_ca_{tag}.o"
            c_cb = tmp / f"c_cb_{tag}.o"
            compile_ycxx(args.ycxx, triple, ctor_a_src, y_ca)
            compile_ycxx(args.ycxx, triple, ctor_b_src, y_cb)
            compile_clang(args.clangxx, triple, ctor_a_src, c_ca)
            compile_clang(args.clangxx, triple, ctor_b_src, c_cb)
            for obj in (y_ca, y_cb, c_ca, c_cb):
                validate_wasm(args.wasm_validate, obj, is_64)

            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [y_ca, c_cb], ["test_ctors"], tmp, f"{tag}_ctor_yc", [("test_ctors", (), 12345)],
            )
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [c_ca, y_cb], ["test_ctors"], tmp, f"{tag}_ctor_cy", [("test_ctors", (), 12345)],
            )

            # Custom export_name on Clang .o linked by ycxx native Wasm linker (with and without --gc-sections)
            exp_src = tmp / "custom_export.cpp"
            exp_src.write_text("#include \"abi.hpp\"\n" + CUSTOM_EXPORT_CPP)
            c_exp = tmp / f"c_exp_{tag}.o"
            compile_clang(args.clangxx, triple, exp_src, c_exp, inc + ("-O2",))
            validate_wasm(args.wasm_validate, c_exp, is_64)
            for gc_flag, gc_tag in [((), "gc"), (("-Wl,--no-gc-sections",), "nogc")]:
                out_exp = tmp / f"c_exp_{tag}_{gc_tag}.wasm"
                run([
                    args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                    "-nostdlib", "-Wl,--no-entry", *gc_flag, str(c_exp), "-o", str(out_exp),
                ])
                validate_wasm(args.wasm_validate, out_exp, is_64)
                got_exp = invoke(args.wasmtime, out_exp, "my_exported_fn", (5,))
                assert got_exp == "15", f"{tag} ({gc_tag}) custom export_name: got {got_exp}, expected 15"

            # --export-dynamic & --no-gc-sections --export-dynamic parity against wasm-ld
            # for both Clang -O2 .o (with inlined def_vis_fn + standalone dyn_fn/dyn_data)
            # and standalone ycxx .o on both wasm32 and wasm64.
            dyn_src = tmp / "export_dynamic.cpp"
            dyn_src.write_text("using int32_t = __INT32_TYPE__;\n" + EXPORT_DYNAMIC_CPP)
            ydyn_src = tmp / "ycxx_dynamic.cpp"
            ydyn_src.write_text("using int32_t = __INT32_TYPE__;\n" + YCXX_DYNAMIC_CPP)
            c_dyn = tmp / f"c_dyn_{tag}.o"
            y_dyn = tmp / f"y_dyn_{tag}.o"
            compile_clang(args.clangxx, triple, dyn_src, c_dyn, ("-O2",))
            compile_ycxx(args.ycxx, triple, ydyn_src, y_dyn)
            validate_wasm(args.wasm_validate, c_dyn, is_64)
            validate_wasm(args.wasm_validate, y_dyn, is_64)
            for label, obj, expected_exports, checks in (
                (
                    "clang_dyn",
                    c_dyn,
                    {"custom_exp", "def_vis_fn", "dyn_fn", "dyn_data"},
                    [("def_vis_fn", (5,), "12"), ("dyn_fn", (5,), "16"), ("custom_exp", (5,), "30")],
                ),
                (
                    "ycxx_dyn",
                    y_dyn,
                    {"api_fn", "default_unannotated", "api_data"},
                    [("api_fn", (5,), "8"), ("default_unannotated", (5,), "9")],
                ),
            ):
                for gc_flag, lld_gc, gc_tag in (
                    ((), (), "gc"),
                    (("-Wl,--no-gc-sections",), ("--no-gc-sections",), "nogc"),
                ):
                    out_y = tmp / f"{label}_{tag}_{gc_tag}_ycxx.wasm"
                    out_l = tmp / f"{label}_{tag}_{gc_tag}_lld.wasm"
                    run([
                        args.ycxx, "cxx", "--no-daemon", f"--target={triple}",
                        "-nostdlib", "-Wl,--no-entry", "-Wl,--export-dynamic", *gc_flag,
                        str(obj), "-o", str(out_y),
                    ])
                    lld_cmd = [args.wasm_ld, "--no-entry", "--export-dynamic", *lld_gc]
                    if is_64:
                        lld_cmd.append("-mwasm64")
                    lld_cmd.extend([str(obj), "-o", str(out_l)])
                    run(lld_cmd)
                    validate_wasm(args.wasm_validate, out_y, is_64)
                    validate_wasm(args.wasm_validate, out_l, is_64)
                    ey = {k for k in read_wasm_exports(out_y) if k not in ("memory", "__stack_pointer")}
                    el = {k for k in read_wasm_exports(out_l) if k not in ("memory", "__stack_pointer")}
                    assert ey == el == expected_exports, (
                        f"{label}/{tag}/{gc_tag}: ycxx={sorted(ey)} lld={sorted(el)} expected={sorted(expected_exports)}"
                    )
                    for fn, fargs, want in checks:
                        assert invoke(args.wasmtime, out_y, fn, fargs) == want
                        assert invoke(args.wasmtime, out_l, fn, fargs) == want

            # Regression [BUG-T5-A1 & BUG-T5-A2]:
            # 1) caller sext_mask at L2 index >= 32 (direct & indirect) against Clang 23 -O2
            # 2) over-aligned vs naturally-aligned single-field structs (bidirectional ycxx <-> Clang 23)
            # 3) unapplied __attribute__((packed)) aggregates rejected cleanly (matching x86-64 parity)
            t5_hdr = tmp / "t5_abi.hpp"
            t5_hdr.write_text(
                "#include <stdarg.h>\n"
                "struct Pair { int a; int b; };\n"
                "struct S16 { short x; };\n"
                "struct S4 { int x; };\n"
                "struct S8 { long long x; };\n"
                "struct SF { float x; };\n"
                "struct SD { double x; };\n"
                "struct SP { int* x; };\n"
                "struct S128 { __int128 x; };\n"
                "struct SLD { long double x; };\n"
                "struct alignas(8) OverInt { int x; };\n"
                "struct alignas(4) OverChar { signed char c; };\n"
                "extern \"C\" {\n"
                "int sext_many_c(__int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,\n"
                "                __int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,signed char);\n"
                "Pair sext_sret_c(__int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,\n"
                "                 __int128,__int128,__int128,__int128,__int128,__int128,__int128,int,signed char,short);\n"
                "S16 echo_s16(S16 v);\n"
                "S4 echo_s4(S4 v);\n"
                "S8 echo_s8(S8 v);\n"
                "SF echo_sf(SF v);\n"
                "SD echo_sd(SD v);\n"
                "SP echo_sp(SP v);\n"
                "int sum_s128(S128 v);\n"
                "int sum_sld(SLD v);\n"
                "OverInt echo_over(OverInt v);\n"
                "OverChar echo_over_c(OverChar v);\n"
                "int va_sing_sum(int n, ...);\n"
                "}\n"
            )
            t5_callee = tmp / "t5_callee.cpp"
            t5_callee.write_text(
                '#include "t5_abi.hpp"\n'
                'extern "C" int sext_many_c(__int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,\n'
                '    __int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,signed char c) { return (int)c; }\n'
                'extern "C" Pair sext_sret_c(__int128,__int128,__int128,__int128,__int128,__int128,__int128,__int128,\n'
                '    __int128,__int128,__int128,__int128,__int128,__int128,__int128,int,signed char c,short s) { return Pair{(int)c,(int)s}; }\n'
                'extern "C" S16 echo_s16(S16 v) { return S16{(short)(v.x + 1)}; }\n'
                'extern "C" S4 echo_s4(S4 v) { return S4{v.x + 2}; }\n'
                'extern "C" S8 echo_s8(S8 v) { return S8{v.x + 3}; }\n'
                'extern "C" SF echo_sf(SF v) { return SF{v.x + 0.5f}; }\n'
                'extern "C" SD echo_sd(SD v) { return SD{v.x + 0.25}; }\n'
                'extern "C" SP echo_sp(SP v) { return v; }\n'
                'extern "C" int sum_s128(S128 v) { return (int)(v.x >> 64) + (int)(v.x & 0xff); }\n'
                'extern "C" int sum_sld(SLD v) {\n'
                '  union { long double d; unsigned long long w[2]; } u{v.x};\n'
                '  return (u.w[0] == 0ULL && u.w[1] == 0x4001d00000000000ULL) ? 725 : -1;\n'
                '}\n'
                'extern "C" OverInt echo_over(OverInt v) { return OverInt{v.x + 5}; }\n'
                'extern "C" OverChar echo_over_c(OverChar v) { return OverChar{(signed char)(v.c - 1)}; }\n'
                'extern "C" int va_sing_sum(int n, ...) {\n'
                '  va_list ap; va_start(ap, n);\n'
                '  int a = va_arg(ap, int);\n'
                '  S8 s8 = va_arg(ap, S8);\n'
                '  S128 s128 = va_arg(ap, S128);\n'
                '  va_end(ap);\n'
                '  return a + (int)s8.x + (int)s128.x;\n'
                '}\n'
            )
            t5_caller = tmp / "t5_caller.cpp"
            t5_caller.write_text(
                '#include "t5_abi.hpp"\n'
                'extern "C" __attribute__((export_name("test_t5_sext"))) int test_t5_sext() {\n'
                '  int a = sext_many_c(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, (signed char)-7);\n'
                '  Pair p1 = sext_sret_c(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 1, (signed char)-7, (short)-9);\n'
                '  auto* volatile fp = &sext_sret_c;\n'
                '  Pair p2 = fp(0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 1, (signed char)-7, (short)-9);\n'
                '  return (a == -7 && p1.a == -7 && p1.b == -9 && p2.a == -7 && p2.b == -9) ? 100 : -1;\n'
                '}\n'
                'extern "C" __attribute__((export_name("test_t5_sing"))) int test_t5_sing() {\n'
                '  int local = 99;\n'
                '  S16 r16 = echo_s16(S16{-9});\n'
                '  S4 r4 = echo_s4(S4{10});\n'
                '  S8 r8 = echo_s8(S8{100});\n'
                '  SF rf = echo_sf(SF{2.0f});\n'
                '  SD rd = echo_sd(SD{3.0});\n'
                '  SP rp = echo_sp(SP{&local});\n'
                '  int r128 = sum_s128(S128{((__int128)12 << 64) | 34});\n'
                '  int rld = sum_sld(SLD{7.25L});\n'
                '  OverInt ro = echo_over(OverInt{20});\n'
                '  OverChar roc = echo_over_c(OverChar{-4});\n'
                '  int rva = va_sing_sum(3, 5, S8{11}, S128{22});\n'
                '  if (r16.x != -8 || r4.x != 12 || r8.x != 103 || rf.x != 2.5f || rd.x != 3.25) return -1;\n'
                '  if (rp.x != &local || *rp.x != 99 || r128 != 46 || rld != 725 || ro.x != 25 || roc.c != -5 || rva != 38) return -2;\n'
                '  return 200;\n'
                '}\n'
            )
            y_t5_callee = tmp / f"y_t5_callee_{tag}.o"
            y_t5_caller = tmp / f"y_t5_caller_{tag}.o"
            c_t5_callee = tmp / f"c_t5_callee_{tag}.o"
            c_t5_caller = tmp / f"c_t5_caller_{tag}.o"
            compile_ycxx(args.ycxx, triple, t5_callee, y_t5_callee, inc)
            compile_ycxx(args.ycxx, triple, t5_caller, y_t5_caller, inc)
            compile_clang(args.clangxx, triple, t5_callee, c_t5_callee, inc + ("-O2",))
            compile_clang(args.clangxx, triple, t5_caller, c_t5_caller, inc + ("-O2",))
            for obj in (y_t5_callee, y_t5_caller, c_t5_callee, c_t5_caller):
                validate_wasm(args.wasm_validate, obj, is_64)
            t5_exports = ["test_t5_sext", "test_t5_sing"]
            t5_checks = [("test_t5_sext", (), 100), ("test_t5_sing", (), 200)]
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [y_t5_caller, c_t5_callee], t5_exports, tmp, f"{tag}_t5_y2c", t5_checks,
            )
            link_and_check(
                args.ycxx, args.wasm_ld, args.wasm_validate, args.wasmtime,
                triple, is_64, [c_t5_caller, y_t5_callee], t5_exports, tmp, f"{tag}_t5_c2y", t5_checks,
            )

            # Unapplied __attribute__((packed)) aggregates must be rejected cleanly (no silent ABI mismatch).
            packed_bad = tmp / f"packed_bad_{tag}.cpp"
            packed_bad.write_text('struct __attribute__((packed)) P4 { int x; };\nextern "C" P4 echo_p4(P4 v) { return v; }\n')
            p_res = subprocess.run(
                [args.ycxx, "cxx", "--no-daemon", f"--target={triple}", "-c", str(packed_bad), "-o", str(tmp / f"packed_bad_{tag}.o")],
                capture_output=True, text=True,
            )
            assert p_res.returncode != 0 and p_res.returncode < 128 and "unsupported aggregate" in p_res.stderr, (
                f"{tag} packed reject failed: rc={p_res.returncode} stderr={p_res.stderr}"
            )

    print("unit.wasm_clang_abi_oracle: PASS")


if __name__ == "__main__":
    main()
