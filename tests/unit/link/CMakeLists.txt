# On arm64 macOS the test also writes, signs, checks and runs executables, and links an object
# compiled by the bootstrap compiler as a black-box input (DECISIONS §2.3).
add_executable(unit_link link_test.cpp)
target_link_libraries(unit_link PRIVATE ycxxc_unit ycxxc_link)
# PARITY: by design: runs the arm64 Mach-O executables it links, which only macOS can
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
  add_test(NAME unit.link COMMAND unit_link --run ${CMAKE_CURRENT_BINARY_DIR}/run --cc ${CMAKE_CXX_COMPILER})
else()
  add_test(NAME unit.link COMMAND unit_link)
endif()

ycxxc_unit_test(elf_link elf_test.cpp ycxxc_link)
ycxxc_unit_test(elf_shared elf_shared_test.cpp ycxxc_link)
# PARITY: by design: runs x86-64 ELF executables, which only Linux can
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   AND NOT CMAKE_CROSSCOMPILING)
  find_program(YCXXC_READELF NAMES readelf llvm-readelf)
  add_test(NAME unit.elf_link_exec
    COMMAND ${CMAKE_COMMAND} -DLINKER=$<TARGET_FILE:unit_elf_link> -DREADELF=${YCXXC_READELF}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/elf_exec.cmake)
endif()
ycxxc_unit_test(elf_aarch64_link elf_aarch64_test.cpp ycxxc_link)
ycxxc_unit_test(abi_manifest abi_manifest_test.cpp ycxxc_link)
ycxxc_unit_test(wasm_link wasm_test.cpp ycxxc_link)

find_program(YCXX_WASM_VALIDATE wasm-validate)
find_program(YCXX_WASM_LD wasm-ld)
find_program(YCXX_WASMTIME wasmtime)
find_program(YCXX_WASM_CLANGXX NAMES clang++-23 clang++)
set(YCXX_WASI_SYSROOT "" CACHE PATH "Optional path to WASI sysroot for WebAssembly oracle tests")
set(YCXX_WASI_BUILTINS "" CACHE FILEPATH "Optional path to libclang_rt.builtins.a for WASI oracle tests")
set(_wasm_link_clang_ok FALSE)
if(YCXX_WASM_CLANGXX)
  execute_process(
    COMMAND ${YCXX_WASM_CLANGXX} --target=wasm64-unknown-unknown -dM -E -x c++ /dev/null
    RESULT_VARIABLE _wasm_link_clang_rc
    OUTPUT_QUIET ERROR_QUIET)
  if(_wasm_link_clang_rc EQUAL 0)
    set(_wasm_link_clang_ok TRUE)
  endif()
endif()
if(YCXX_WASM_VALIDATE AND YCXX_WASM_LD AND YCXX_WASMTIME AND _wasm_link_clang_ok)
  if(YCXX_WASI_SYSROOT)
    set(_wasi_sysroot "${YCXX_WASI_SYSROOT}")
  else()
    set(_wasi_sysroot "${PROJECT_SOURCE_DIR}/../.cache/wasi-sdk/wasi-sysroot-34.0")
  endif()
  if(YCXX_WASI_BUILTINS)
    set(_wasi_builtins "${YCXX_WASI_BUILTINS}")
  else()
    set(_wasi_builtins "${_wasi_sysroot}/../libclang_rt-34.0/wasm32-unknown-wasip1/libclang_rt.builtins.a")
  endif()
  add_test(NAME unit.wasm_link_oracle
    COMMAND ${CMAKE_COMMAND}
      -DLINKER=$<TARGET_FILE:unit_wasm_link>
      -DWASM_VALIDATE=${YCXX_WASM_VALIDATE}
      -DWASM_LD=${YCXX_WASM_LD}
      -DWASMTIME=${YCXX_WASMTIME}
      -DCLANGXX=${YCXX_WASM_CLANGXX}
      -DWASI_SYSROOT=${_wasi_sysroot}
      -DWASI_BUILTINS=${_wasi_builtins}
      -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/wasm_oracle.cmake)
endif()
