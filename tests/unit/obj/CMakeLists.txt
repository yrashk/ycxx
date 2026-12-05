ycxxc_unit_test(elf elf_test.cpp ycxxc_obj ycxxc_hash)
ycxxc_unit_test(elf_aarch64 elf_aarch64_test.cpp ycxxc_obj)
ycxxc_unit_test(macho_obj macho_test.cpp ycxxc_obj)
ycxxc_unit_test(wasm_obj wasm_test.cpp ycxxc_obj ycxxc_hash ycxxc_engine)
find_program(YCXX_WASM_VALIDATE wasm-validate)
find_program(YCXX_WASM_LD wasm-ld)
find_program(YCXX_WASMTIME wasmtime)
find_program(YCXX_WASM_CLANGXX NAMES clang++-23 clang++)
set(YCXX_WASI_SYSROOT "" CACHE PATH "Optional path to WASI sysroot for WebAssembly oracle archive tests")
set(_wasm_clang_ok FALSE)
if(YCXX_WASM_CLANGXX)
  execute_process(
    COMMAND ${YCXX_WASM_CLANGXX} --target=wasm64-unknown-unknown -dM -E -x c++ /dev/null
    RESULT_VARIABLE _wasm_clang_rc
    OUTPUT_QUIET ERROR_QUIET)
  if(_wasm_clang_rc EQUAL 0)
    set(_wasm_clang_ok TRUE)
  endif()
endif()
if(YCXX_WASM_VALIDATE AND YCXX_WASM_LD AND YCXX_WASMTIME AND _wasm_clang_ok)
  if(YCXX_WASI_SYSROOT)
    set(_wasi_libc "${YCXX_WASI_SYSROOT}/lib/wasm32-wasip1/libc.a")
  else()
    set(_wasi_libc "${PROJECT_SOURCE_DIR}/../.cache/wasi-sdk/wasi-sysroot-34.0/lib/wasm32-wasip1/libc.a")
  endif()
  add_test(NAME unit.wasm_obj_oracle
    COMMAND ${CMAKE_COMMAND}
      -DWRITER=$<TARGET_FILE:unit_wasm_obj>
      -DWASM_VALIDATE=${YCXX_WASM_VALIDATE}
      -DWASM_LD=${YCXX_WASM_LD}
      -DWASMTIME=${YCXX_WASMTIME}
      -DCLANGXX=${YCXX_WASM_CLANGXX}
      -DWASI_LIBC=${_wasi_libc}
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/wasm_oracle.cmake)
endif()
# PARITY: by design: links its ELF output with the host's C compiler and runs it
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME unit.elf_consumer
    COMMAND ${CMAKE_COMMAND} -DWRITER=$<TARGET_FILE:unit_elf> -DCC=${CMAKE_C_COMPILER}
            -DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/elf_consumer.c
            -P ${CMAKE_CURRENT_SOURCE_DIR}/elf_consumer.cmake)
endif()
