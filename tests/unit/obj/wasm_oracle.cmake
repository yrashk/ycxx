# Black-box oracle verification for ycxx.obj.wasm and Wasm GNU archives:
# 1. Validate ycxx-emitted wasm32 & wasm64 .o files with wasm-validate [--enable-memory64].
# 2. Compile small C++ harnesses with Clang, link with ycxx .o and .a via wasm-ld [-mwasm64],
#    validate the linked .wasm, and execute in wasmtime asserting exact return values.
# 3. Parse Clang-compiled wasm32 & wasm64 .o files (and WASI libc.a when present) through
#    unit_wasm_obj --parse (pure black-box binary parse, never disassembling foreign code).

set(TMP_DIR "${WORK_DIR}/wasm_oracle_tmp")
file(REMOVE_RECURSE "${TMP_DIR}")
file(MAKE_DIRECTORY "${TMP_DIR}")

function(cleanup_and_fail msg)
  file(REMOVE_RECURSE "${TMP_DIR}")
  message(FATAL_ERROR "${msg}")
endfunction()

# 1. Emit ycxx wasm32 & wasm64 .o and .a fixtures
execute_process(
  COMMAND "${WRITER}" --emit-oracle "${TMP_DIR}"
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("unit_wasm_obj --emit-oracle failed (${rc})")
endif()

# 2. Validate ycxx-emitted relocatable objects with wasm-validate
execute_process(COMMAND "${WASM_VALIDATE}" "${TMP_DIR}/ycxx_w32.o" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-validate failed on ycxx_w32.o (${rc})")
endif()
execute_process(COMMAND "${WASM_VALIDATE}" --enable-memory64 "${TMP_DIR}/ycxx_w64.o" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-validate --enable-memory64 failed on ycxx_w64.o (${rc})")
endif()

# 3. Write small C++ black-box harnesses for wasm32 and wasm64
file(WRITE "${TMP_DIR}/driver32.cpp" [=[
extern "C" {
  int our_compute(int x);
  int read_ptr();
  int lib_add_ten(int x);
  int ext_fn(int x) { return x * 3 + 1; }
  __attribute__((export_name("run")))
  int run() {
    // ext_fn(7) = 22; our_compute(7) = 22 + 40 = 62; read_ptr() = 40; lib_add_ten(1) = 11 -> 113
    return our_compute(7) + read_ptr() + lib_add_ten(1);
  }
}
]=])

file(WRITE "${TMP_DIR}/driver64.cpp" [=[
using i64 = long long;
extern "C" {
  void __wasm_call_ctors();
  i64 test_all64(i64 x);
  i64 lib_add_hundred64(i64 x);
  i64 ext_inc(i64 x) { return x + 1; }
  __attribute__((export_name("go")))
  i64 go() {
    __wasm_call_ctors();
    // test_all64(0x100000000) = 0x100000000 + 7 + 500 + 1 + 11 + 500 + 1 = 4294968316
    // + lib_add_hundred64(23) (= 123) = 4294968439
    return test_all64(0x100000000LL) + lib_add_hundred64(23);
  }
}
]=])

# Compile harnesses with Clang (black-box)
execute_process(
  COMMAND "${CLANGXX}" --target=wasm32-unknown-unknown -nostdlib -fno-exceptions -fno-rtti
          -c "${TMP_DIR}/driver32.cpp" -o "${TMP_DIR}/driver32.o"
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("clang++ failed to compile driver32.cpp (${rc})")
endif()

execute_process(
  COMMAND "${CLANGXX}" --target=wasm64-unknown-unknown -nostdlib -fno-exceptions -fno-rtti
          -c "${TMP_DIR}/driver64.cpp" -o "${TMP_DIR}/driver64.o"
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("clang++ failed to compile driver64.cpp (${rc})")
endif()

# 4. Link mixed Clang .o + ycxx .o + ycxx .a via wasm-ld
execute_process(
  COMMAND "${WASM_LD}" --no-entry "${TMP_DIR}/driver32.o" "${TMP_DIR}/ycxx_w32.o" "${TMP_DIR}/libycxx_w32.a"
          -o "${TMP_DIR}/linked32.wasm"
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-ld failed on wasm32 mixed link (${rc})")
endif()

execute_process(
  COMMAND "${WASM_LD}" -mwasm64 --no-entry "${TMP_DIR}/driver64.o" "${TMP_DIR}/ycxx_w64.o" "${TMP_DIR}/libycxx_w64.a"
          -o "${TMP_DIR}/linked64.wasm"
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-ld -mwasm64 failed on wasm64 mixed link (${rc})")
endif()

# Validate linked modules
execute_process(COMMAND "${WASM_VALIDATE}" "${TMP_DIR}/linked32.wasm" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-validate failed on linked32.wasm (${rc})")
endif()
execute_process(COMMAND "${WASM_VALIDATE}" --enable-memory64 "${TMP_DIR}/linked64.wasm" RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  cleanup_and_fail("wasm-validate --enable-memory64 failed on linked64.wasm (${rc})")
endif()

# 5. Execute linked modules in wasmtime and verify exact return values
execute_process(
  COMMAND "${WASMTIME}" --invoke run "${TMP_DIR}/linked32.wasm"
  OUTPUT_VARIABLE out32
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0 OR NOT out32 STREQUAL "113")
  cleanup_and_fail("wasmtime wasm32 expected '113', got '${out32}' (rc=${rc})")
endif()

execute_process(
  COMMAND "${WASMTIME}" -W memory64=y --invoke go "${TMP_DIR}/linked64.wasm"
  OUTPUT_VARIABLE out64
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0 OR NOT out64 STREQUAL "4294968439")
  cleanup_and_fail("wasmtime wasm64 expected '4294968439', got '${out64}' (rc=${rc})")
endif()

# 6. Black-box parse of Clang-compiled wasm32/wasm64 .o files (+ WASI libc.a when present)
set(PARSE_FILES "${TMP_DIR}/driver32.o" "${TMP_DIR}/driver64.o" "${TMP_DIR}/libycxx_w32.a" "${TMP_DIR}/libycxx_w64.a")
if(WASI_LIBC AND EXISTS "${WASI_LIBC}")
  list(APPEND PARSE_FILES "${WASI_LIBC}")
endif()
execute_process(
  COMMAND "${WRITER}" --parse ${PARSE_FILES}
  RESULT_VARIABLE rc
)
if(NOT rc EQUAL 0)
  cleanup_and_fail("unit_wasm_obj --parse failed (${rc})")
endif()

file(REMOVE_RECURSE "${TMP_DIR}")
