# Black-box oracle verification for ycxx.link.wasm (native static WebAssembly linker):
# Scenario 1: Multi-TU Clang C++23 objects + GNU archive (COMDAT vtables, weak symbols,
#             weak-undef null check, static ctors, indirect calls, null-call trap, backward
#             archive rescan) linked by ycxx for BOTH wasm32 and wasm64.
# Scenario 2: Real WASI wasm32-wasip1 command (argc/argv, env, printf/puts, malloc/free,
#             static ctor/dtor via __dso_handle/__cxa_atexit, int main() & int main(int,char**))
#             and reactor (_initialize) linked by ycxx against crt1-*.o + libc.a + builtins.a.
# Scenario 3: Bidirectional mixed ycxx-authored .o + Clang .o linked by BOTH wasm-ld [-mwasm64]
#             AND ycxx on BOTH wasm32 and wasm64, asserting identical wasmtime outputs.

set(TMP_DIR "${WORK_DIR}/wasm_link_oracle_tmp")
file(REMOVE_RECURSE "${TMP_DIR}")
file(MAKE_DIRECTORY "${TMP_DIR}")

function(cleanup_and_fail msg)
  file(REMOVE_RECURSE "${TMP_DIR}")
  message(FATAL_ERROR "${msg}")
endfunction()

function(run_checked desc)
  execute_process(
    COMMAND ${ARGN}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(NOT rc EQUAL 0)
    cleanup_and_fail("${desc} failed (rc=${rc}):\nstdout: ${out}\nstderr: ${err}")
  endif()
endfunction()

# ============================================================================
# Scenario 1: Multi-TU Clang C++23 .o + GNU .a linked by ycxx (wasm32 & wasm64)
# ============================================================================
file(WRITE "${TMP_DIR}/s1_shared.hpp" [=[
struct Base {
  virtual int eval(int x) const { return x; }
};
struct Derived : Base {
  int eval(int x) const override { return x * 3 + 2; }
};
inline int comdat_add(int a, int b) { return a + b + 5; }
extern "C" {
  void __wasm_call_ctors();
  int tu2_work(int x);
  int weak_override();
  int ar_entry(int x);
}
extern int g_ctor_trace;
]=])

file(WRITE "${TMP_DIR}/s1_tu1.cpp" [=[
#include "s1_shared.hpp"

int g_ctor_trace = 0;

__attribute__((constructor(150)))
static void ctor_early() {
  g_ctor_trace = g_ctor_trace * 10 + 1;
}

extern "C" __attribute__((weak)) int weak_override() { return 10; }
extern "C" __attribute__((weak)) int weak_missing_fn();

static int indirect_target(int v) { return v + 13; }
static int (*volatile g_fn_ptr)(int) = &indirect_target;
static int (*volatile g_null_ptr)(int) = nullptr;

extern "C" {
  __attribute__((export_name("run_all")))
  int run_all() {
    __wasm_call_ctors();
    Derived d;
    const Base* b = &d;
    int r_virt = b->eval(4);             // 14
    int r_comdat = comdat_add(3, 4);     // 12
    int r_tu2 = tu2_work(6);             // 20 (uses Derived in tu2) + 6 = 26
    int r_weak = weak_override();        // 77 (overridden strongly in tu2)
    int r_wnull = (&weak_missing_fn == nullptr) ? 100 : 0;  // 100
    int r_ind = g_fn_ptr(7);             // 20
    int r_ar = ar_entry(5);              // 5 * 2 + 11 = 21
    // g_ctor_trace: ctor_early(150) -> 1, ctor_late(200) -> 12
    return g_ctor_trace * 1000 + r_virt + r_comdat + r_tu2 + r_weak + r_wnull + r_ind + r_ar;
    // = 12000 + 14 + 12 + 26 + 77 + 100 + 20 + 21 = 12270
  }

  __attribute__((export_name("trap_null")))
  int trap_null() {
    return g_null_ptr(1);
  }
}
]=])

file(WRITE "${TMP_DIR}/s1_tu2.cpp" [=[
#include "s1_shared.hpp"

__attribute__((constructor(200)))
static void ctor_late() {
  g_ctor_trace = g_ctor_trace * 10 + 2;
}

extern "C" int weak_override() { return 77; }

extern "C" int tu2_work(int x) {
  Derived d;
  const Base* b = &d;
  return b->eval(x) + x;  // (6*3+2) + 6 = 26
}
]=])

file(WRITE "${TMP_DIR}/s1_ar_leaf.cpp" [=[
extern "C" int ar_leaf(int x) { return x * 2 + 11; }
]=])

file(WRITE "${TMP_DIR}/s1_ar_entry.cpp" [=[
extern "C" int ar_leaf(int x);
extern "C" int ar_entry(int x) { return ar_leaf(x); }
]=])

file(WRITE "${TMP_DIR}/s1_ar_unused.cpp" [=[
extern "C" int never_called_missing_symbol();
extern "C" int ar_unused() { return never_called_missing_symbol(); }
]=])

foreach(arch IN ITEMS wasm32 wasm64)
  set(TRIPLE "${arch}-unknown-unknown")
  set(VAL_FLAGS "")
  set(WT_FLAGS "")
  if(arch STREQUAL "wasm64")
    set(VAL_FLAGS --enable-memory64)
    set(WT_FLAGS -W memory64=y)
  endif()

  foreach(src IN ITEMS s1_tu1 s1_tu2 s1_ar_leaf s1_ar_entry s1_ar_unused)
    run_checked("clang++ ${arch} ${src}.cpp"
      "${CLANGXX}" --target=${TRIPLE} -std=c++23 -nostdlib -fno-exceptions -fno-rtti
      -I "${TMP_DIR}" -c "${TMP_DIR}/${src}.cpp" -o "${TMP_DIR}/${src}_${arch}.o")
  endforeach()

  # Backward intra-archive dependency: s1_ar_leaf appears BEFORE s1_ar_entry; s1_ar_unused stays unextracted.
  run_checked("make archive ${arch}"
    "${LINKER}" --make-archive "${TMP_DIR}/libmulti_${arch}.a"
    "${TMP_DIR}/s1_ar_leaf_${arch}.o"
    "${TMP_DIR}/s1_ar_entry_${arch}.o"
    "${TMP_DIR}/s1_ar_unused_${arch}.o")

  run_checked("ycxx link scenario1 ${arch}"
    "${LINKER}" --link --no-entry -o "${TMP_DIR}/s1_${arch}.wasm"
    "${TMP_DIR}/s1_tu1_${arch}.o"
    "${TMP_DIR}/s1_tu2_${arch}.o"
    "${TMP_DIR}/libmulti_${arch}.a")

  run_checked("wasm-validate scenario1 ${arch}"
    "${WASM_VALIDATE}" ${VAL_FLAGS} "${TMP_DIR}/s1_${arch}.wasm")

  execute_process(
    COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke run_all "${TMP_DIR}/s1_${arch}.wasm"
    OUTPUT_VARIABLE out_s1
    ERROR_VARIABLE err_s1
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE rc_s1
  )
  if(NOT rc_s1 EQUAL 0 OR NOT out_s1 STREQUAL "12270")
    cleanup_and_fail("Scenario 1 ${arch} run_all expected '12270', got '${out_s1}' (rc=${rc_s1}, err=${err_s1})")
  endif()

  execute_process(
    COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke trap_null "${TMP_DIR}/s1_${arch}.wasm"
    OUTPUT_QUIET ERROR_QUIET
    RESULT_VARIABLE rc_trap
  )
  if(rc_trap EQUAL 0)
    cleanup_and_fail("Scenario 1 ${arch} trap_null unexpectedly succeeded instead of trapping")
  endif()
endforeach()

# ============================================================================
# Scenario 2: Real WASI wasm32-wasip1 command + reactor linked by ycxx
# ============================================================================
set(WASI_CRT_CMD "${WASI_SYSROOT}/lib/wasm32-wasip1/crt1-command.o")
set(WASI_CRT_REACTOR "${WASI_SYSROOT}/lib/wasm32-wasip1/crt1-reactor.o")
set(WASI_LIBC "${WASI_SYSROOT}/lib/wasm32-wasip1/libc.a")

if(EXISTS "${WASI_CRT_CMD}" AND EXISTS "${WASI_CRT_REACTOR}" AND EXISTS "${WASI_LIBC}" AND EXISTS "${WASI_BUILTINS}")
  file(WRITE "${TMP_DIR}/wasi_cmd.cpp" [=[
extern "C" {
  int printf(const char* fmt, ...);
  char* getenv(const char* name);
  void* malloc(unsigned long size);
  void free(void* ptr);
}

struct Lifecycle {
  int tag;
  Lifecycle(int t) : tag(t) { printf("ctor:%d\n", tag); }
  ~Lifecycle() { printf("dtor:%d\n", tag); }
};
static Lifecycle g_life(77);

int main(int argc, char** argv) {
  const char* ev = getenv("YCXX_ORACLE");
  int* buf = static_cast<int*>(malloc(4 * sizeof(int)));
  if (!buf) return 2;
  buf[0] = 100;
  buf[1] = 23;
  int sum = buf[0] + buf[1];
  free(buf);
  printf("argc=%d arg1=%s env=%s mem=%d\n",
         argc, argc > 1 ? argv[1] : "<none>", ev ? ev : "<none>", sum);
  return 0;
}
]=])

  run_checked("clang++ wasm32-wasip1 wasi_cmd.cpp"
    "${CLANGXX}" --target=wasm32-wasip1 -nostdlibinc
    -std=c++23 -fno-exceptions -fno-rtti
    -c "${TMP_DIR}/wasi_cmd.cpp" -o "${TMP_DIR}/wasi_cmd.o")

  run_checked("ycxx link WASI command"
    "${LINKER}" --link -o "${TMP_DIR}/wasi_cmd.wasm"
    "${WASI_CRT_CMD}" "${TMP_DIR}/wasi_cmd.o" "${WASI_LIBC}" "${WASI_BUILTINS}")

  run_checked("wasm-validate WASI command"
    "${WASM_VALIDATE}" "${TMP_DIR}/wasi_cmd.wasm")

  execute_process(
    COMMAND "${WASMTIME}" --env YCXX_ORACLE=ok42 "${TMP_DIR}/wasi_cmd.wasm" arg_one
    OUTPUT_VARIABLE wasi_out
    ERROR_VARIABLE wasi_err
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE wasi_rc
  )
  set(WASI_EXPECTED "ctor:77\nargc=2 arg1=arg_one env=ok42 mem=123\ndtor:77")
  if(NOT wasi_rc EQUAL 0 OR NOT wasi_out STREQUAL "${WASI_EXPECTED}")
    cleanup_and_fail("WASI command expected:\n${WASI_EXPECTED}\ngot (rc=${wasi_rc}):\n${wasi_out}\nerr:\n${wasi_err}")
  endif()

  # Also verify int main() (strong __main_void overriding libc.a weak __main_void)
  file(WRITE "${TMP_DIR}/wasi_void_main.cpp" [=[
extern "C" int puts(const char* s);
int main() {
  puts("void-main-ok");
  return 0;
}
]=])
  run_checked("clang++ wasm32-wasip1 wasi_void_main.cpp"
    "${CLANGXX}" --target=wasm32-wasip1 -nostdlibinc
    -std=c++23 -fno-exceptions -fno-rtti
    -c "${TMP_DIR}/wasi_void_main.cpp" -o "${TMP_DIR}/wasi_void_main.o")
  run_checked("ycxx link WASI void main"
    "${LINKER}" --link -o "${TMP_DIR}/wasi_void_main.wasm"
    "${WASI_CRT_CMD}" "${TMP_DIR}/wasi_void_main.o" "${WASI_LIBC}" "${WASI_BUILTINS}")
  run_checked("wasm-validate WASI void main"
    "${WASM_VALIDATE}" "${TMP_DIR}/wasi_void_main.wasm")
  execute_process(
    COMMAND "${WASMTIME}" "${TMP_DIR}/wasi_void_main.wasm"
    OUTPUT_VARIABLE vm_out
    ERROR_VARIABLE vm_err
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE vm_rc
  )
  if(NOT vm_rc EQUAL 0 OR NOT vm_out STREQUAL "void-main-ok")
    cleanup_and_fail("WASI void main expected 'void-main-ok', got '${vm_out}' (rc=${vm_rc}, err=${vm_err})")
  endif()

  # WASI Reactor (_initialize via crt1-reactor.o + --no-entry)
  file(WRITE "${TMP_DIR}/wasi_reactor.cpp" [=[
extern "C" int puts(const char* s);
__attribute__((constructor))
static void on_init() {
  puts("reactor-init-ok");
}
extern "C" __attribute__((export_name("ping")))
int ping() { return 42; }
]=])
  run_checked("clang++ wasm32-wasip1 wasi_reactor.cpp"
    "${CLANGXX}" --target=wasm32-wasip1 -nostdlibinc
    -std=c++23 -fno-exceptions -fno-rtti
    -c "${TMP_DIR}/wasi_reactor.cpp" -o "${TMP_DIR}/wasi_reactor.o")
  run_checked("ycxx link WASI reactor"
    "${LINKER}" --link --no-entry -o "${TMP_DIR}/wasi_reactor.wasm"
    "${WASI_CRT_REACTOR}" "${TMP_DIR}/wasi_reactor.o" "${WASI_LIBC}" "${WASI_BUILTINS}")
  run_checked("wasm-validate WASI reactor"
    "${WASM_VALIDATE}" "${TMP_DIR}/wasi_reactor.wasm")
  execute_process(
    COMMAND "${WASMTIME}" --invoke ping "${TMP_DIR}/wasi_reactor.wasm"
    OUTPUT_VARIABLE react_out
    ERROR_VARIABLE react_err
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE react_rc
  )
  set(REACT_EXPECTED "reactor-init-ok\n42")
  if(NOT react_rc EQUAL 0 OR NOT react_out STREQUAL "${REACT_EXPECTED}")
    cleanup_and_fail("WASI reactor ping expected '${REACT_EXPECTED}', got '${react_out}' (rc=${react_rc}, err=${react_err})")
  endif()
endif()

# ============================================================================
# Scenario 3: Bidirectional mixed ycxx .o + Clang .o via BOTH wasm-ld & ycxx
# ============================================================================
run_checked("emit ycxx bidirectional objects"
  "${LINKER}" --emit-ycxx-obj "${TMP_DIR}")

run_checked("wasm-validate ycxx_bi32.o"
  "${WASM_VALIDATE}" "${TMP_DIR}/ycxx_bi32.o")
run_checked("wasm-validate ycxx_bi64.o"
  "${WASM_VALIDATE}" --enable-memory64 "${TMP_DIR}/ycxx_bi64.o")

file(WRITE "${TMP_DIR}/clang_bi32.cpp" [=[
using fn32_t = int (*)(int);
extern "C" {
  extern int shared_val32;
  int ycxx_fn32(int x, fn32_t fp);
  fn32_t ycxx_get_cb32();

  int clang_helper32(int x) { return x * 2 + 1; }
  static int clang_fp32(int x) { return x + 10; }

  __attribute__((export_name("bi_run32")))
  int bi_run32() {
    // shared_val32 starts at 7:
    // ycxx_fn32(5, clang_fp32) = clang_fp32(clang_helper32(5 + 7)) = (12*2 + 1) + 10 = 35; shared_val32 = 35
    int t = ycxx_fn32(5, &clang_fp32);
    fn32_t cb = ycxx_get_cb32();
    int u = cb(t);  // 35 + 100 = 135
    return u + shared_val32;  // 135 + 35 = 170
  }
}
]=])

file(WRITE "${TMP_DIR}/clang_bi64.cpp" [=[
using i64 = long long;
using fn64_t = i64 (*)(i64);
extern "C" {
  extern i64 shared_val64;
  i64 ycxx_fn64(i64 x, fn64_t fp);
  fn64_t ycxx_get_cb64();

  i64 clang_helper64(i64 x) { return x * 2 + 1; }
  static i64 clang_fp64(i64 x) { return x + 10; }

  __attribute__((export_name("bi_run64")))
  i64 bi_run64() {
    // shared_val64 starts at 7:
    // ycxx_fn64(0x100000005, clang_fp64) = ((0x10000000C * 2) + 1) + 10 = 0x200000023
    // ycxx_get_cb64()(t) = 0x200000087 (= 8589934727)
    // + (shared_val64 - 0x200000000) (= 35) = 8589934762
    i64 t = ycxx_fn64(0x100000005LL, &clang_fp64);
    fn64_t cb = ycxx_get_cb64();
    i64 u = cb(t);
    return u + (shared_val64 - 0x200000000LL);
  }
}
]=])

run_checked("clang++ wasm32 clang_bi32.cpp"
  "${CLANGXX}" --target=wasm32-unknown-unknown -std=c++23 -nostdlib -fno-exceptions -fno-rtti
  -c "${TMP_DIR}/clang_bi32.cpp" -o "${TMP_DIR}/clang_bi32.o")
run_checked("clang++ wasm64 clang_bi64.cpp"
  "${CLANGXX}" --target=wasm64-unknown-unknown -std=c++23 -nostdlib -fno-exceptions -fno-rtti
  -c "${TMP_DIR}/clang_bi64.cpp" -o "${TMP_DIR}/clang_bi64.o")

# Link exact same mixed .o pairs via BOTH wasm-ld and ycxx!
run_checked("wasm-ld bi32"
  "${WASM_LD}" --no-entry "${TMP_DIR}/clang_bi32.o" "${TMP_DIR}/ycxx_bi32.o" -o "${TMP_DIR}/bi32_lld.wasm")
run_checked("ycxx link bi32"
  "${LINKER}" --link --no-entry "${TMP_DIR}/clang_bi32.o" "${TMP_DIR}/ycxx_bi32.o" -o "${TMP_DIR}/bi32_ycxx.wasm")

run_checked("wasm-ld -mwasm64 bi64"
  "${WASM_LD}" -mwasm64 --no-entry "${TMP_DIR}/clang_bi64.o" "${TMP_DIR}/ycxx_bi64.o" -o "${TMP_DIR}/bi64_lld.wasm")
run_checked("ycxx link bi64"
  "${LINKER}" --link --no-entry "${TMP_DIR}/clang_bi64.o" "${TMP_DIR}/ycxx_bi64.o" -o "${TMP_DIR}/bi64_ycxx.wasm")

foreach(tag IN ITEMS lld ycxx)
  run_checked("wasm-validate bi32_${tag}" "${WASM_VALIDATE}" "${TMP_DIR}/bi32_${tag}.wasm")
  execute_process(
    COMMAND "${WASMTIME}" --invoke bi_run32 "${TMP_DIR}/bi32_${tag}.wasm"
    OUTPUT_VARIABLE o32
    ERROR_VARIABLE e32
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE r32
  )
  if(NOT r32 EQUAL 0 OR NOT o32 STREQUAL "170")
    cleanup_and_fail("bi32_${tag} expected '170', got '${o32}' (rc=${r32}, err=${e32})")
  endif()

  run_checked("wasm-validate bi64_${tag}" "${WASM_VALIDATE}" --enable-memory64 "${TMP_DIR}/bi64_${tag}.wasm")
  execute_process(
    COMMAND "${WASMTIME}" -W memory64=y --invoke bi_run64 "${TMP_DIR}/bi64_${tag}.wasm"
    OUTPUT_VARIABLE o64
    ERROR_VARIABLE e64
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE r64
  )
  if(NOT r64 EQUAL 0 OR NOT o64 STREQUAL "8589934762")
    cleanup_and_fail("bi64_${tag} expected '8589934762', got '${o64}' (rc=${r64}, err=${e64})")
  endif()
endforeach()

# ============================================================================
# Scenario 4: Runtime verification of passive data remapping & reverse-order
#             cross-object defined global init_expr topological sorting
# ============================================================================
run_checked("emit hardening oracle objects"
  "${LINKER}" --emit-hardening-objs "${TMP_DIR}")

# 4a: 2 active + 1 passive in 1 object (coalescing shifts passive index 2 -> 1)
run_checked("ycxx link passive single"
  "${LINKER}" --link --no-entry -o "${TMP_DIR}/pas_single.wasm" "${TMP_DIR}/pas_single.o")
run_checked("wasm-validate passive single"
  "${WASM_VALIDATE}" "${TMP_DIR}/pas_single.wasm")
execute_process(
  COMMAND "${WASMTIME}" --invoke run_single "${TMP_DIR}/pas_single.wasm"
  OUTPUT_VARIABLE out_ps
  ERROR_VARIABLE err_ps
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc_ps
)
if(NOT rc_ps EQUAL 0 OR NOT out_ps STREQUAL "42")
  cleanup_and_fail("Scenario 4a run_single expected '42', got '${out_ps}' (rc=${rc_ps}, err=${err_ps})")
endif()

# 4b: 2 objects each with passive data segments (remapped to distinct indices 1 & 2)
run_checked("ycxx link passive two-obj"
  "${LINKER}" --link --no-entry -o "${TMP_DIR}/pas_two.wasm" "${TMP_DIR}/pas_a.o" "${TMP_DIR}/pas_b.o")
run_checked("wasm-validate passive two-obj"
  "${WASM_VALIDATE}" "${TMP_DIR}/pas_two.wasm")
execute_process(
  COMMAND "${WASMTIME}" --invoke run_a "${TMP_DIR}/pas_two.wasm"
  OUTPUT_VARIABLE out_pa
  ERROR_VARIABLE err_pa
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc_pa
)
execute_process(
  COMMAND "${WASMTIME}" --invoke run_b "${TMP_DIR}/pas_two.wasm"
  OUTPUT_VARIABLE out_pb
  ERROR_VARIABLE err_pb
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc_pb
)
if(NOT rc_pa EQUAL 0 OR NOT out_pa STREQUAL "11" OR NOT rc_pb EQUAL 0 OR NOT out_pb STREQUAL "22")
  cleanup_and_fail("Scenario 4b expected run_a=11, run_b=22; got '${out_pa}'/'${out_pb}' (rc=${rc_pa}/${rc_pb})")
endif()

# 4c: Reverse-order [B, A] cross-object defined global init_expr (Wasm 3.0 defined-global global.get;
# validated & executed by wasmtime 48, since wabt 1.0.36 wasm-validate only allows imported globals in init_expr)
run_checked("ycxx link reverse-order globals [B, A]"
  "${LINKER}" --link --no-entry -o "${TMP_DIR}/glob_rev.wasm" "${TMP_DIR}/glob_b.o" "${TMP_DIR}/glob_a.o")
execute_process(
  COMMAND "${WASMTIME}" --invoke run_b "${TMP_DIR}/glob_rev.wasm"
  OUTPUT_VARIABLE out_gr
  ERROR_VARIABLE err_gr
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc_gr
)
if(NOT rc_gr EQUAL 0 OR NOT out_gr STREQUAL "35")
  cleanup_and_fail("Scenario 4c run_b expected '35', got '${out_gr}' (rc=${rc_gr}, err=${err_gr})")
endif()

# ============================================================================
# Scenario 5: Multi-TU -fPIC / -fPIE & mixed ycxx .o + Clang -fPIC (wasm32 & wasm64)
# ============================================================================
file(WRITE "${TMP_DIR}/s5_tu1.cpp" [=[
extern "C" {
  extern int s5_ext_data;
  int s5_ext_fn(int x);
  __attribute__((weak)) extern int s5_weak_missing_data;
  __attribute__((weak)) int s5_weak_missing_fn(int x);
}

extern "C" __attribute__((export_name("s5_run")))
int s5_run(int x) {
  int (*volatile fp)(int) = &s5_ext_fn;
  int (*volatile wfp)(int) = &s5_weak_missing_fn;
  int wd = (&s5_weak_missing_data == nullptr) ? 10 : 0;
  int wf = (wfp == nullptr) ? 20 : 0;
  return fp(x) + s5_ext_data + wd + wf;
}
]=])

file(WRITE "${TMP_DIR}/s5_tu2.cpp" [=[
extern "C" int s5_ext_data = 100;
extern "C" int s5_ext_fn(int x) { return x * 2; }
]=])

foreach(arch IN ITEMS wasm32 wasm64)
  set(TRIPLE "${arch}-unknown-unknown")
  set(VAL_FLAGS "")
  set(WT_FLAGS "")
  set(LLD_FLAGS "")
  if(arch STREQUAL "wasm64")
    set(VAL_FLAGS --enable-memory64)
    set(WT_FLAGS -W memory64=y)
    set(LLD_FLAGS -mwasm64)
  endif()

  foreach(mode IN ITEMS fPIC fPIE)
    run_checked("clang++ ${arch} -${mode} s5_tu1.cpp"
      "${CLANGXX}" --target=${TRIPLE} -std=c++23 -O2 -${mode} -nostdlib -fno-exceptions -fno-rtti
      -c "${TMP_DIR}/s5_tu1.cpp" -o "${TMP_DIR}/s5_tu1_${arch}_${mode}.o")
    run_checked("clang++ ${arch} -${mode} s5_tu2.cpp"
      "${CLANGXX}" --target=${TRIPLE} -std=c++23 -O2 -${mode} -nostdlib -fno-exceptions -fno-rtti
      -c "${TMP_DIR}/s5_tu2.cpp" -o "${TMP_DIR}/s5_tu2_${arch}_${mode}.o")

    run_checked("ycxx link s5 ${arch} -${mode}"
      "${LINKER}" --link --no-entry --export=s5_run -o "${TMP_DIR}/s5_${arch}_${mode}_ycxx.wasm"
      "${TMP_DIR}/s5_tu1_${arch}_${mode}.o" "${TMP_DIR}/s5_tu2_${arch}_${mode}.o")
    run_checked("wasm-ld s5 ${arch} -${mode}"
      "${WASM_LD}" ${LLD_FLAGS} --no-entry --export=s5_run -o "${TMP_DIR}/s5_${arch}_${mode}_lld.wasm"
      "${TMP_DIR}/s5_tu1_${arch}_${mode}.o" "${TMP_DIR}/s5_tu2_${arch}_${mode}.o")

    foreach(tag IN ITEMS ycxx lld)
      run_checked("wasm-validate s5_${arch}_${mode}_${tag}"
        "${WASM_VALIDATE}" ${VAL_FLAGS} "${TMP_DIR}/s5_${arch}_${mode}_${tag}.wasm")
      execute_process(
        COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke s5_run "${TMP_DIR}/s5_${arch}_${mode}_${tag}.wasm" 21
        OUTPUT_VARIABLE out_s5
        ERROR_VARIABLE err_s5
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE rc_s5
      )
      if(NOT rc_s5 EQUAL 0 OR NOT out_s5 STREQUAL "172")
        cleanup_and_fail("Scenario 5 ${arch} -${mode} ${tag} expected '172', got '${out_s5}' (rc=${rc_s5}, err=${err_s5})")
      endif()
    endforeach()
  endforeach()
endforeach()

# Bidirectional mixed ycxx_bi*.o + Clang -fPIC .o via BOTH wasm-ld and ycxx on wasm32 & wasm64
run_checked("clang++ wasm32 -fPIC clang_bi32.cpp"
  "${CLANGXX}" --target=wasm32-unknown-unknown -std=c++23 -O2 -fPIC -nostdlib -fno-exceptions -fno-rtti
  -c "${TMP_DIR}/clang_bi32.cpp" -o "${TMP_DIR}/clang_bi32_pic.o")
run_checked("clang++ wasm64 -fPIC clang_bi64.cpp"
  "${CLANGXX}" --target=wasm64-unknown-unknown -std=c++23 -O2 -fPIC -nostdlib -fno-exceptions -fno-rtti
  -c "${TMP_DIR}/clang_bi64.cpp" -o "${TMP_DIR}/clang_bi64_pic.o")

run_checked("wasm-ld bi32 -fPIC"
  "${WASM_LD}" --no-entry "${TMP_DIR}/clang_bi32_pic.o" "${TMP_DIR}/ycxx_bi32.o" -o "${TMP_DIR}/bi32_pic_lld.wasm")
run_checked("ycxx link bi32 -fPIC"
  "${LINKER}" --link --no-entry "${TMP_DIR}/clang_bi32_pic.o" "${TMP_DIR}/ycxx_bi32.o" -o "${TMP_DIR}/bi32_pic_ycxx.wasm")
run_checked("wasm-ld -mwasm64 bi64 -fPIC"
  "${WASM_LD}" -mwasm64 --no-entry "${TMP_DIR}/clang_bi64_pic.o" "${TMP_DIR}/ycxx_bi64.o" -o "${TMP_DIR}/bi64_pic_lld.wasm")
run_checked("ycxx link bi64 -fPIC"
  "${LINKER}" --link --no-entry "${TMP_DIR}/clang_bi64_pic.o" "${TMP_DIR}/ycxx_bi64.o" -o "${TMP_DIR}/bi64_pic_ycxx.wasm")

foreach(tag IN ITEMS lld ycxx)
  run_checked("wasm-validate bi32_pic_${tag}" "${WASM_VALIDATE}" "${TMP_DIR}/bi32_pic_${tag}.wasm")
  execute_process(
    COMMAND "${WASMTIME}" --invoke bi_run32 "${TMP_DIR}/bi32_pic_${tag}.wasm"
    OUTPUT_VARIABLE op32
    ERROR_VARIABLE ep32
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE rp32
  )
  if(NOT rp32 EQUAL 0 OR NOT op32 STREQUAL "170")
    cleanup_and_fail("bi32_pic_${tag} expected '170', got '${op32}' (rc=${rp32}, err=${ep32})")
  endif()

  run_checked("wasm-validate bi64_pic_${tag}" "${WASM_VALIDATE}" --enable-memory64 "${TMP_DIR}/bi64_pic_${tag}.wasm")
  execute_process(
    COMMAND "${WASMTIME}" -W memory64=y --invoke bi_run64 "${TMP_DIR}/bi64_pic_${tag}.wasm"
    OUTPUT_VARIABLE op64
    ERROR_VARIABLE ep64
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE rp64
  )
  if(NOT rp64 EQUAL 0 OR NOT op64 STREQUAL "8589934762")
    cleanup_and_fail("bi64_pic_${tag} expected '8589934762', got '${op64}' (rc=${rp64}, err=${ep64})")
  endif()
endforeach()

# ============================================================================
# Scenario 6: Clang -mwide-arithmetic (0xFC 19..22) with DataCount (portable probe)
# ============================================================================
file(WRITE "${TMP_DIR}/s6_wide.cpp" [=[
using u64 = unsigned long long;
using i64 = long long;
static u64 g_wa[512] = {1000000000000ULL, 2000000000000ULL, 3, 4};
static u64 g_wb[512];

extern "C" __attribute__((export_name("run_wide_u")))
u64 run_wide_u(u64 a, u64 b, unsigned long n) {
  __builtin_memcpy(g_wb, g_wa, n * sizeof(u64));
  unsigned __int128 x = static_cast<unsigned __int128>(a) * static_cast<unsigned __int128>(b);
  unsigned __int128 y = static_cast<unsigned __int128>(g_wb[0]) + static_cast<unsigned __int128>(g_wb[1]);
  unsigned __int128 z = x + y;
  return static_cast<u64>(z ^ (z >> 64));
}

extern "C" __attribute__((export_name("run_wide_s")))
i64 run_wide_s(i64 a, i64 b) {
  __int128 x = static_cast<__int128>(a) * static_cast<__int128>(b);
  __int128 y = static_cast<__int128>(a) - static_cast<__int128>(b);
  __int128 z = x - y;
  return static_cast<i64>(z ^ (z >> 64));
}
]=])

execute_process(
  COMMAND "${CLANGXX}" --target=wasm32-unknown-unknown -std=c++23 -O2 -mbulk-memory -mwide-arithmetic
          -nostdlib -fno-exceptions -fno-rtti -c "${TMP_DIR}/s6_wide.cpp" -o "${TMP_DIR}/s6_wide_bm.o"
  OUTPUT_QUIET ERROR_QUIET
  RESULT_VARIABLE rc_wide_cc
)
if(rc_wide_cc EQUAL 0)
  run_checked("clang++ wasm32 -mno-bulk-memory -mwide-arithmetic"
    "${CLANGXX}" --target=wasm32-unknown-unknown -std=c++23 -O2 -mno-bulk-memory -mwide-arithmetic
    -nostdlib -fno-exceptions -fno-rtti -c "${TMP_DIR}/s6_wide.cpp" -o "${TMP_DIR}/s6_wide_nobm.o")

  foreach(var IN ITEMS bm nobm)
    run_checked("ycxx link s6 wide ${var}"
      "${LINKER}" --link --no-entry --export=run_wide_u --export=run_wide_s
      -o "${TMP_DIR}/s6_wide_${var}_ycxx.wasm" "${TMP_DIR}/s6_wide_${var}.o")
    run_checked("wasm-ld s6 wide ${var}"
      "${WASM_LD}" --no-entry --export=run_wide_u --export=run_wide_s
      -o "${TMP_DIR}/s6_wide_${var}_lld.wasm" "${TMP_DIR}/s6_wide_${var}.o")
  endforeach()

  # Execute with wasmtime if host wasmtime supports -W wide-arithmetic=y.
  execute_process(
    COMMAND "${WASMTIME}" -W wide-arithmetic=y --invoke run_wide_u "${TMP_DIR}/s6_wide_bm_lld.wasm"
            123456789012345 987654321098765 4
    OUTPUT_VARIABLE wt_wide_probe
    ERROR_QUIET
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE rc_wide_wt
  )
  if(rc_wide_wt EQUAL 0)
    foreach(var IN ITEMS bm nobm)
      execute_process(
        COMMAND "${WASMTIME}" -W wide-arithmetic=y --invoke run_wide_u "${TMP_DIR}/s6_wide_${var}_ycxx.wasm"
                123456789012345 987654321098765 4
        OUTPUT_VARIABLE wu_y ERROR_VARIABLE eu_y OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rcu_y
      )
      execute_process(
        COMMAND "${WASMTIME}" -W wide-arithmetic=y --invoke run_wide_u "${TMP_DIR}/s6_wide_${var}_lld.wasm"
                123456789012345 987654321098765 4
        OUTPUT_VARIABLE wu_l ERROR_VARIABLE eu_l OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rcu_l
      )
      if(NOT rcu_y EQUAL 0 OR NOT rcu_l EQUAL 0 OR NOT wu_y STREQUAL "${wu_l}")
        cleanup_and_fail("Scenario 6 wide_u (${var}) mismatch: ycxx='${wu_y}' (rc=${rcu_y}, ${eu_y}) vs lld='${wu_l}' (rc=${rcu_l}, ${eu_l})")
      endif()

      execute_process(
        COMMAND "${WASMTIME}" -W wide-arithmetic=y --invoke run_wide_s "${TMP_DIR}/s6_wide_${var}_ycxx.wasm"
                -123456789012345 987654321098765
        OUTPUT_VARIABLE ws_y ERROR_VARIABLE es_y OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rcs_y
      )
      execute_process(
        COMMAND "${WASMTIME}" -W wide-arithmetic=y --invoke run_wide_s "${TMP_DIR}/s6_wide_${var}_lld.wasm"
                -123456789012345 987654321098765
        OUTPUT_VARIABLE ws_l ERROR_VARIABLE es_l OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE rcs_l
      )
      if(NOT rcs_y EQUAL 0 OR NOT rcs_l EQUAL 0 OR NOT ws_y STREQUAL "${ws_l}")
        cleanup_and_fail("Scenario 6 wide_s (${var}) mismatch: ycxx='${ws_y}' (rc=${rcs_y}, ${es_y}) vs lld='${ws_l}' (rc=${rcs_l}, ${es_l})")
      endif()
    endforeach()
  endif()
endif()

# ============================================================================
# Scenario 7: [BUG-I4-1] Mut+immut linker-synthesized constant globals (freestanding)
#             and real WASI -fPIC / -fPIC -fvisibility=hidden / -fPIE command & reactor
# ============================================================================
foreach(arch IN ITEMS wasm32 wasm64)
  set(TRIPLE "${arch}-unknown-unknown")
  set(GVT "i32")
  set(VAL_FLAGS "")
  set(WT_FLAGS "")
  set(LLD_FLAGS "")
  if(arch STREQUAL "wasm64")
    set(GVT "i64")
    set(VAL_FLAGS --enable-memory64)
    set(WT_FLAGS -W memory64=y)
    set(LLD_FLAGS -mwasm64)
  endif()

  foreach(gname IN ITEMS __memory_base __table_base __tls_base)
    file(WRITE "${TMP_DIR}/s7_m_${arch}_${gname}.s"
      ".globaltype ${gname}, ${GVT}\n.globl get_m\nget_m:\n  .functype get_m () -> (${GVT})\n  global.get ${gname}\n  end_function\n")
    file(WRITE "${TMP_DIR}/s7_i_${arch}_${gname}.s"
      ".globaltype ${gname}, ${GVT}, immutable\n.globl get_i\nget_i:\n  .functype get_i () -> (${GVT})\n  global.get ${gname}\n  end_function\n")

    run_checked("clang++ assemble ${arch} ${gname} mut"
      "${CLANGXX}" --target=${TRIPLE} -c "${TMP_DIR}/s7_m_${arch}_${gname}.s" -o "${TMP_DIR}/s7_m_${arch}_${gname}.o")
    run_checked("clang++ assemble ${arch} ${gname} immut"
      "${CLANGXX}" --target=${TRIPLE} -c "${TMP_DIR}/s7_i_${arch}_${gname}.s" -o "${TMP_DIR}/s7_i_${arch}_${gname}.o")

    foreach(ord IN ITEMS mi im)
      if(ord STREQUAL "mi")
        set(OBJ1 "${TMP_DIR}/s7_m_${arch}_${gname}.o")
        set(OBJ2 "${TMP_DIR}/s7_i_${arch}_${gname}.o")
      else()
        set(OBJ1 "${TMP_DIR}/s7_i_${arch}_${gname}.o")
        set(OBJ2 "${TMP_DIR}/s7_m_${arch}_${gname}.o")
      endif()

      run_checked("ycxx link s7 ${arch} ${gname} ${ord}"
        "${LINKER}" --link --no-entry --export=get_m --export=get_i
        -o "${TMP_DIR}/s7_${arch}_${gname}_${ord}_ycxx.wasm" "${OBJ1}" "${OBJ2}")
      run_checked("wasm-ld s7 ${arch} ${gname} ${ord}"
        "${WASM_LD}" ${LLD_FLAGS} --no-entry --export=get_m --export=get_i
        -o "${TMP_DIR}/s7_${arch}_${gname}_${ord}_lld.wasm" "${OBJ1}" "${OBJ2}")

      foreach(tag IN ITEMS ycxx lld)
        run_checked("wasm-validate s7_${arch}_${gname}_${ord}_${tag}"
          "${WASM_VALIDATE}" ${VAL_FLAGS} "${TMP_DIR}/s7_${arch}_${gname}_${ord}_${tag}.wasm")
      endforeach()

      foreach(fn IN ITEMS get_m get_i)
        execute_process(
          COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke ${fn} "${TMP_DIR}/s7_${arch}_${gname}_${ord}_ycxx.wasm"
          OUTPUT_VARIABLE s7_y ERROR_VARIABLE s7_ey OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE s7_ry
        )
        execute_process(
          COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke ${fn} "${TMP_DIR}/s7_${arch}_${gname}_${ord}_lld.wasm"
          OUTPUT_VARIABLE s7_l ERROR_VARIABLE s7_el OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE s7_rl
        )
        if(NOT s7_ry EQUAL 0 OR NOT s7_rl EQUAL 0 OR NOT s7_y STREQUAL "${s7_l}")
          cleanup_and_fail("Scenario 7 ${arch} ${gname} (${ord}) ${fn} mismatch: ycxx='${s7_y}' (rc=${s7_ry}, ${s7_ey}) vs lld='${s7_l}' (rc=${s7_rl}, ${s7_el})")
        endif()
      endforeach()
    endforeach()
  endforeach()
endforeach()

if(EXISTS "${WASI_CRT_CMD}" AND EXISTS "${WASI_CRT_REACTOR}" AND EXISTS "${WASI_LIBC}" AND EXISTS "${WASI_BUILTINS}")
  file(WRITE "${TMP_DIR}/s7_wasi_cmd.cpp" [=[
extern "C" {
  int printf(const char* fmt, ...);
  void* malloc(unsigned long size);
  void free(void* ptr);
}

static volatile int g_pic_val = 42;
static int add_bias(int x) { return x + g_pic_val; }
static int (*volatile g_fp)(int) = &add_bias;

struct PicGuard {
  PicGuard() { printf("pic-ctor:%d\n", g_pic_val); }
  ~PicGuard() { printf("pic-dtor:%d\n", g_pic_val); }
};
static PicGuard g_guard;

int main(int argc, char** argv) {
  int* p = static_cast<int*>(malloc(sizeof(int)));
  if (!p) return 2;
  *p = g_fp(argc);
  printf("pic-main:%d:%s\n", *p, argc > 1 ? argv[1] : "<none>");
  free(p);
  return 0;
}
]=])

  foreach(variant IN ITEMS fpic fpic_hidden fpie)
    if(variant STREQUAL "fpic")
      set(VFLAGS -fPIC)
    elseif(variant STREQUAL "fpic_hidden")
      set(VFLAGS -fPIC -fvisibility=hidden)
    else()
      set(VFLAGS -fPIE)
    endif()

    run_checked("clang++ wasm32-wasip1 ${variant} s7_wasi_cmd.cpp"
      "${CLANGXX}" --target=wasm32-wasip1 -nostdlibinc -std=c++23 -O2 ${VFLAGS}
      -fno-exceptions -fno-rtti -c "${TMP_DIR}/s7_wasi_cmd.cpp" -o "${TMP_DIR}/s7_wasi_cmd_${variant}.o")

    set(ORDERS "crt_first")
    if(variant STREQUAL "fpic")
      list(APPEND ORDERS "obj_first")
    endif()

    foreach(ord IN LISTS ORDERS)
      if(ord STREQUAL "crt_first")
        set(IN1 "${WASI_CRT_CMD}")
        set(IN2 "${TMP_DIR}/s7_wasi_cmd_${variant}.o")
      else()
        set(IN1 "${TMP_DIR}/s7_wasi_cmd_${variant}.o")
        set(IN2 "${WASI_CRT_CMD}")
      endif()

      run_checked("ycxx link WASI ${variant} command (${ord})"
        "${LINKER}" --link -o "${TMP_DIR}/s7_wasi_cmd_${variant}_${ord}_ycxx.wasm"
        "${IN1}" "${IN2}" "${WASI_LIBC}" "${WASI_BUILTINS}")
      run_checked("wasm-ld WASI ${variant} command (${ord})"
        "${WASM_LD}" -o "${TMP_DIR}/s7_wasi_cmd_${variant}_${ord}_lld.wasm"
        "${IN1}" "${IN2}" "${WASI_LIBC}" "${WASI_BUILTINS}")

      foreach(tag IN ITEMS ycxx lld)
        run_checked("wasm-validate s7_wasi_cmd_${variant}_${ord}_${tag}"
          "${WASM_VALIDATE}" "${TMP_DIR}/s7_wasi_cmd_${variant}_${ord}_${tag}.wasm")
      endforeach()

      execute_process(
        COMMAND "${WASMTIME}" "${TMP_DIR}/s7_wasi_cmd_${variant}_${ord}_ycxx.wasm" hello
        OUTPUT_VARIABLE c7_y ERROR_VARIABLE c7_ey OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE c7_ry
      )
      execute_process(
        COMMAND "${WASMTIME}" "${TMP_DIR}/s7_wasi_cmd_${variant}_${ord}_lld.wasm" hello
        OUTPUT_VARIABLE c7_l ERROR_VARIABLE c7_el OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE c7_rl
      )
      set(S7_CMD_EXPECTED "pic-ctor:42\npic-main:44:hello\npic-dtor:42")
      if(NOT c7_ry EQUAL 0 OR NOT c7_rl EQUAL 0 OR NOT c7_y STREQUAL "${c7_l}" OR NOT c7_y STREQUAL "${S7_CMD_EXPECTED}")
        cleanup_and_fail("Scenario 7 WASI ${variant} command (${ord}) mismatch: ycxx='${c7_y}' (rc=${c7_ry}, ${c7_ey}) vs lld='${c7_l}' (rc=${c7_rl}, ${c7_el})")
      endif()
    endforeach()
  endforeach()

  # Real WASI Reactor (-fPIC) with crt1-reactor.o in BOTH object orders
  file(WRITE "${TMP_DIR}/s7_wasi_reactor.cpp" [=[
extern "C" int puts(const char* s);
static volatile int g_react_val = 58;
__attribute__((constructor))
static void react_init() {
  puts("pic-reactor-init");
}
extern "C" __attribute__((export_name("get_pic_val")))
int get_pic_val() { return g_react_val; }
]=])

  run_checked("clang++ wasm32-wasip1 -fPIC s7_wasi_reactor.cpp"
    "${CLANGXX}" --target=wasm32-wasip1 -nostdlibinc -std=c++23 -O2 -fPIC
    -fno-exceptions -fno-rtti -c "${TMP_DIR}/s7_wasi_reactor.cpp" -o "${TMP_DIR}/s7_wasi_reactor.o")

  foreach(ord IN ITEMS crt_first obj_first)
    if(ord STREQUAL "crt_first")
      set(IN1 "${WASI_CRT_REACTOR}")
      set(IN2 "${TMP_DIR}/s7_wasi_reactor.o")
    else()
      set(IN1 "${TMP_DIR}/s7_wasi_reactor.o")
      set(IN2 "${WASI_CRT_REACTOR}")
    endif()

    run_checked("ycxx link WASI -fPIC reactor (${ord})"
      "${LINKER}" --link --no-entry -o "${TMP_DIR}/s7_wasi_reactor_${ord}_ycxx.wasm"
      "${IN1}" "${IN2}" "${WASI_LIBC}" "${WASI_BUILTINS}")
    run_checked("wasm-ld WASI -fPIC reactor (${ord})"
      "${WASM_LD}" --no-entry -o "${TMP_DIR}/s7_wasi_reactor_${ord}_lld.wasm"
      "${IN1}" "${IN2}" "${WASI_LIBC}" "${WASI_BUILTINS}")

    foreach(tag IN ITEMS ycxx lld)
      run_checked("wasm-validate s7_wasi_reactor_${ord}_${tag}"
        "${WASM_VALIDATE}" "${TMP_DIR}/s7_wasi_reactor_${ord}_${tag}.wasm")
    endforeach()

    execute_process(
      COMMAND "${WASMTIME}" --invoke get_pic_val "${TMP_DIR}/s7_wasi_reactor_${ord}_ycxx.wasm"
      OUTPUT_VARIABLE r7_y ERROR_VARIABLE r7_ey OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE r7_ry
    )
    execute_process(
      COMMAND "${WASMTIME}" --invoke get_pic_val "${TMP_DIR}/s7_wasi_reactor_${ord}_lld.wasm"
      OUTPUT_VARIABLE r7_l ERROR_VARIABLE r7_el OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE r7_rl
    )
    set(S7_REACT_EXPECTED "pic-reactor-init\n58")
    if(NOT r7_ry EQUAL 0 OR NOT r7_rl EQUAL 0 OR NOT r7_y STREQUAL "${r7_l}" OR NOT r7_y STREQUAL "${S7_REACT_EXPECTED}")
      cleanup_and_fail("Scenario 7 WASI -fPIC reactor (${ord}) mismatch: ycxx='${r7_y}' (rc=${r7_ry}, ${r7_ey}) vs lld='${r7_l}' (rc=${r7_rl}, ${r7_el})")
    endif()
  endforeach()
endif()

# ============================================================================
# Scenario 8: [BUG-T5-I2-A1] Automatic WASM_INIT_FUNCS command-export wrapping
#             on freestanding --no-entry / custom --entry vs wasm-ld
# ============================================================================
file(WRITE "${TMP_DIR}/s8_auto_ctors.cpp" [=[
volatile int g = 0;
volatile int ctor_runs = 0;
struct Init {
  Init() { g += 42; ctor_runs = ctor_runs + 1; }
};
Init init_obj;

extern "C" __attribute__((export_name("my_entry"))) void my_entry() {}
extern "C" __attribute__((export_name("get_g"))) int get_g() { return g; }
extern "C" __attribute__((export_name("fact"))) int fact(int n) {
  if (n <= 1) return ctor_runs;
  return n * fact(n - 1);
}
extern "C" __attribute__((export_name("add_vals"))) long long add_vals(int a, long long b, double c) {
  return (long long)a + b + (long long)c + g;
}
using Fn = int(*)(int);
extern "C" __attribute__((export_name("target"))) int target(int x) { return x + ctor_runs * 10; }
volatile Fn fp = &target;
extern "C" __attribute__((export_name("via_fp"))) int via_fp(int x) { return fp(x); }
]=])

foreach(arch IN ITEMS wasm32 wasm64)
  set(TRIPLE "${arch}-unknown-unknown")
  set(VAL_FLAGS "")
  set(WT_FLAGS "")
  set(LLD_FLAGS "")
  if(arch STREQUAL "wasm64")
    set(VAL_FLAGS --enable-memory64)
    set(WT_FLAGS -W memory64=y)
    set(LLD_FLAGS -mwasm64)
  endif()

  run_checked("clang++ ${arch} s8_auto_ctors.cpp"
    "${CLANGXX}" --target=${TRIPLE} -O0 -fno-exceptions -fno-rtti
    -c "${TMP_DIR}/s8_auto_ctors.cpp" -o "${TMP_DIR}/s8_${arch}.o")

  foreach(mode IN ITEMS no_entry custom_entry optout)
    if(mode STREQUAL "no_entry")
      set(MFLAGS --no-entry)
    elseif(mode STREQUAL "custom_entry")
      set(MFLAGS --entry=my_entry)
    else()
      set(MFLAGS --no-entry --export=__wasm_call_ctors)
    endif()

    run_checked("ycxx link s8 ${arch} ${mode}"
      "${LINKER}" --link ${MFLAGS} -o "${TMP_DIR}/s8_${arch}_${mode}_ycxx.wasm" "${TMP_DIR}/s8_${arch}.o")
    run_checked("wasm-ld s8 ${arch} ${mode}"
      "${WASM_LD}" ${LLD_FLAGS} ${MFLAGS} -o "${TMP_DIR}/s8_${arch}_${mode}_lld.wasm" "${TMP_DIR}/s8_${arch}.o")

    foreach(tag IN ITEMS ycxx lld)
      run_checked("wasm-validate s8_${arch}_${mode}_${tag}"
        "${WASM_VALIDATE}" ${VAL_FLAGS} "${TMP_DIR}/s8_${arch}_${mode}_${tag}.wasm")
    endforeach()

    foreach(case_spec IN ITEMS "get_g" "fact:5" "add_vals:1:2:3.0" "via_fp:5")
      string(REPLACE ":" ";" parts "${case_spec}")
      list(POP_FRONT parts fn_name)
      execute_process(
        COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke "${fn_name}" "${TMP_DIR}/s8_${arch}_${mode}_ycxx.wasm" ${parts}
        OUTPUT_VARIABLE s8_y ERROR_VARIABLE s8_ey OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE s8_ry
      )
      execute_process(
        COMMAND "${WASMTIME}" ${WT_FLAGS} --invoke "${fn_name}" "${TMP_DIR}/s8_${arch}_${mode}_lld.wasm" ${parts}
        OUTPUT_VARIABLE s8_l ERROR_VARIABLE s8_el OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE s8_rl
      )
      if(NOT s8_ry EQUAL 0 OR NOT s8_rl EQUAL 0 OR NOT s8_y STREQUAL "${s8_l}")
        cleanup_and_fail("Scenario 8 ${arch} ${mode} ${fn_name} mismatch: ycxx='${s8_y}' (rc=${s8_ry}, ${s8_ey}) vs lld='${s8_l}' (rc=${s8_rl}, ${s8_el})")
      endif()
    endforeach()
  endforeach()
endforeach()

file(REMOVE_RECURSE "${TMP_DIR}")
