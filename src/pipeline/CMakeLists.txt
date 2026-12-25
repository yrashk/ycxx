# The pipeline (#43, #63): front end, function_ir, lower, codegen, tu and link, as engine queries.

# The libycxx the programs ycxx links take, uninstrumented in a sanitizer build (#3743).
include(${PROJECT_SOURCE_DIR}/cmake/ycxx-program-runtime.cmake)

# The runtime arm64 macOS executables link by default (#842, DECISIONS §1.3): libycxx's static
# archives, the GCC runtime members they call, and the names libycxx's link options force undefined.
# Nothing when libycxx has no static archives or the host is not arm64 Darwin.
set(YCXXC_DARWIN_RUNTIME_ARCHIVES "")
set(YCXXC_DARWIN_RUNTIME_UNDEFINED "")
set(_runtime_undefined)
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" AND NOT CMAKE_CROSSCOMPILING
   AND TARGET ycxx AND TARGET ycxx_abi)
  ycxxc_program_runtime(_libycxx_dir _libycxx_targets _libycxx_archives)
  set(_runtime ${_libycxx_archives})
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC on Darwin lowers `thread_local` to libgcc's emulated TLS (`___emutls_get_address`).
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=libemutls_w.a
                    OUTPUT_VARIABLE _emutls OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT IS_ABSOLUTE "${_emutls}" OR NOT EXISTS "${_emutls}")
      message(FATAL_ERROR "ycxx: ${CMAKE_CXX_COMPILER} does not provide libemutls_w.a, which libycxx needs")
    endif()
    # A copy in the build: an upgrade of the GCC install removes its versioned directory.
    configure_file(${_emutls} ${CMAKE_CURRENT_BINARY_DIR}/libemutls_w.a COPYONLY)
    list(APPEND _runtime "${CMAKE_CURRENT_BINARY_DIR}/libemutls_w.a")

    # Optimized libycxx charconv calls ___ashlti3 and ___lshrti3 (#1130). Take only the
    # corresponding libgcc members so the default link keeps its other runtime providers.
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-libgcc-file-name
                    OUTPUT_VARIABLE _libgcc OUTPUT_STRIP_TRAILING_WHITESPACE
                    COMMAND_ERROR_IS_FATAL ANY)
    if(NOT IS_ABSOLUTE "${_libgcc}" OR NOT EXISTS "${_libgcc}")
      message(FATAL_ERROR "ycxx: ${CMAKE_CXX_COMPILER} does not provide libgcc.a, which libycxx needs")
    endif()
    set(_shift_dir "${CMAKE_CURRENT_BINARY_DIR}/libgcc-int128")
    set(_shift_archive "${CMAKE_CURRENT_BINARY_DIR}/libgcc-int128.a")
    file(MAKE_DIRECTORY "${_shift_dir}")
    file(REMOVE "${_shift_dir}/_ashldi3.o" "${_shift_dir}/_lshrdi3.o" "${_shift_dir}/libgcc-int128.a")
    execute_process(COMMAND ${CMAKE_AR} -x "${_libgcc}" _ashldi3.o _lshrdi3.o
                    WORKING_DIRECTORY "${_shift_dir}" COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND ${CMAKE_AR} -crs libgcc-int128.a _ashldi3.o _lshrdi3.o
                    WORKING_DIRECTORY "${_shift_dir}" COMMAND_ERROR_IS_FATAL ANY)
    file(RENAME "${_shift_dir}/libgcc-int128.a" "${_shift_archive}")
    list(APPEND _runtime "${_shift_archive}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_libgcc}")
  endif()
  foreach(_archive IN LISTS _runtime)
    string(REPLACE "\\" "\\\\" _archive "${_archive}")
    string(REPLACE "\"" "\\\"" _archive "${_archive}")
    string(APPEND YCXXC_DARWIN_RUNTIME_ARCHIVES "\"${_archive}\", ")
  endforeach()
  # libycxx writes its link options for programs one per line (cmake/ycxx-link.cmake).
  file(STRINGS ${_libycxx_dir}/ycxx-link-options _options REGEX "^-Wl,-u,")
  foreach(_option IN LISTS _options)
    string(REGEX REPLACE "^-Wl,-u," "" _name "${_option}")
    list(APPEND _runtime_undefined "${_name}")
    string(APPEND YCXXC_DARWIN_RUNTIME_UNDEFINED "\"${_name}\", ")
  endforeach()
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_libycxx_dir}/ycxx-link-options)
endif()

# The runtime hosted x86-64 Linux executables link (#390): glibc's CRT objects, libc and libm
# (glibc installs these two as linker scripts), libgcc's static unwinder and helpers, all as
# the compiler that builds ycxx finds them, and libycxx's archives. Nothing on other hosts.
set(YCXXC_LINUX_INTERPRETER "")
foreach(_part STARTUP CXX SYSTEM FINISH UNDEFINED EXPORT_DYNAMIC)
  set(YCXXC_LINUX_${_part} "")
endforeach()
set(_linux_runtime_archives)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
   AND NOT CMAKE_CROSSCOMPILING)
  set(YCXXC_LINUX_LOADER "/lib64/ld-linux-x86-64.so.2" CACHE STRING
      "The x86-64 Linux dynamic loader hosted executables name in PT_INTERP")
  set(_linux_ok TRUE)
  function(_ycxxc_linux_file out file)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=${file}
                    OUTPUT_VARIABLE _path OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _status)
    if(NOT _status EQUAL 0 OR NOT IS_ABSOLUTE "${_path}" OR NOT EXISTS "${_path}")
      message(STATUS "ycxx: ${CMAKE_CXX_COMPILER} does not find ${file}; hosted Linux linking is unavailable")
      set(_linux_ok FALSE PARENT_SCOPE)
    endif()
    string(REPLACE "\\" "\\\\" _path "${_path}")
    string(REPLACE "\"" "\\\"" _path "${_path}")
    set(${out} "\"${_path}\", " PARENT_SCOPE)
  endfunction()
  foreach(_file crt1.o crti.o)
    _ycxxc_linux_file(_quoted ${_file})
    string(APPEND YCXXC_LINUX_STARTUP "${_quoted}")
  endforeach()
  foreach(_file libm.so libgcc_eh.a libgcc.a libc.so)
    _ycxxc_linux_file(_quoted ${_file})
    string(APPEND YCXXC_LINUX_SYSTEM "${_quoted}")
  endforeach()
  _ycxxc_linux_file(YCXXC_LINUX_FINISH crtn.o)
  if(_linux_ok)
    set(YCXXC_LINUX_INTERPRETER "${YCXXC_LINUX_LOADER}")
    if(TARGET ycxx AND TARGET ycxx_abi)
      ycxxc_program_runtime(_libycxx_dir _libycxx_targets _libycxx_archives)
      set(_linux_runtime_archives ${_libycxx_archives})
      foreach(_archive IN LISTS _linux_runtime_archives)
        string(APPEND YCXXC_LINUX_CXX "\"${_archive}\", ")
      endforeach()
      # libycxx writes its link options for programs one per line (cmake/ycxx-link.cmake).
      file(STRINGS ${_libycxx_dir}/ycxx-link-options _options)
      foreach(_option IN LISTS _options)
        if(_option MATCHES "^-Wl,-u,(.+)$")
          string(APPEND YCXXC_LINUX_UNDEFINED "\"${CMAKE_MATCH_1}\", ")
        elseif(_option MATCHES "^-Wl,--export-dynamic-symbol=(.+)$")
          string(APPEND YCXXC_LINUX_EXPORT_DYNAMIC "\"${CMAKE_MATCH_1}\", ")
        endif()
      endforeach()
      set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_libycxx_dir}/ycxx-link-options)
    endif()
  endif()
endif()
# The runtime hosted AArch64 Linux executables link (#1991) that ycxx supplies itself, in
# lib/ycxx/aarch64-unknown-linux-gnu/ beside bin/: libycxx's archives and their link options, and
# libgcc's unwinder and helpers from the compiler that built them. ycxx looks for the directory
# relative to its own binary, so a staged prefix carries it (tools/site/playground/image/stage-ycxx);
# glibc's part comes from the system, or from `--sysroot`. Built on arm64 Linux hosts only.
set(_aarch64_linux_runtime_dir "${PROJECT_BINARY_DIR}/lib/ycxx/aarch64-unknown-linux-gnu")
set(_aarch64_linux_runtime FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$"
   AND NOT CMAKE_CROSSCOMPILING AND TARGET ycxx AND TARGET ycxx_abi AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set(_aarch64_linux_runtime TRUE)
  file(MAKE_DIRECTORY "${_aarch64_linux_runtime_dir}")
  foreach(_file libgcc.a libgcc_eh.a)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=${_file}
                    OUTPUT_VARIABLE _path OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT IS_ABSOLUTE "${_path}" OR NOT EXISTS "${_path}")
      message(FATAL_ERROR "ycxx: ${CMAKE_CXX_COMPILER} does not provide ${_file}, which hosted AArch64 Linux links need")
    endif()
    configure_file("${_path}" "${_aarch64_linux_runtime_dir}/${_file}" COPYONLY)
  endforeach()
  ycxxc_program_runtime(_libycxx_dir _libycxx_targets _libycxx_archives)
  configure_file("${_libycxx_dir}/ycxx-link-options" "${_aarch64_linux_runtime_dir}/link-options" COPYONLY)
  add_custom_target(ycxxc_aarch64_linux_runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_libycxx_archives} "${_aarch64_linux_runtime_dir}"
    DEPENDS ${_libycxx_targets}
    COMMENT "libycxx's runtime for hosted AArch64 Linux executables")
endif()

# Also stage libycxx's x86-64 Linux runtime in lib/ycxx/x86_64-pc-linux-gnu/ beside bin/ on
# x86-64 Linux builds so cross-host packaging (e.g. ycxx.org/try's arm64 playground image with
# box64) can carry it for zero-sysroot x86-64 C++ dynamic linking.
set(_x86_64_linux_runtime_dir "${PROJECT_BINARY_DIR}/lib/ycxx/x86_64-pc-linux-gnu")
set(_x86_64_linux_runtime FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$"
   AND NOT CMAKE_CROSSCOMPILING AND TARGET ycxx AND TARGET ycxx_abi AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  set(_x86_64_linux_runtime TRUE)
  file(MAKE_DIRECTORY "${_x86_64_linux_runtime_dir}")
  foreach(_file libgcc.a libgcc_eh.a)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=${_file}
                    OUTPUT_VARIABLE _path OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(EXISTS "${_path}")
      configure_file("${_path}" "${_x86_64_linux_runtime_dir}/${_file}" COPYONLY)
    endif()
  endforeach()
  ycxxc_program_runtime(_libycxx_dir _libycxx_targets _libycxx_archives)
  if(EXISTS "${_libycxx_dir}/ycxx-link-options")
    configure_file("${_libycxx_dir}/ycxx-link-options" "${_x86_64_linux_runtime_dir}/link-options" COPYONLY)
  endif()
  add_custom_target(ycxxc_x86_64_linux_runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_libycxx_archives} "${_x86_64_linux_runtime_dir}"
    DEPENDS ${_libycxx_targets}
    COMMENT "libycxx's runtime for hosted x86-64 Linux executables")
endif()

# Optional prebuilt WASI runtime staging into lib/ycxx/<triple>/ beside bin/ (#2548).
# All variables default to empty so unmodified host builds and CI are unaffected.
set(YCXXC_WASM32_WASIP1_RUNTIME_DIR "" CACHE PATH "Optional prebuilt wasm32-wasip1 libycxx build directory to stage")
set(YCXXC_WASM64_WASIP1_RUNTIME_DIR "" CACHE PATH "Optional prebuilt wasm64-wasip1 libycxx build directory to stage")
set(YCXXC_WASM32_BUILTINS "" CACHE FILEPATH "Optional fallback path to wasm32 libclang_rt.builtins.a")
set(YCXXC_WASM_LIBYCXX_INCLUDE_DIR "" CACHE PATH "Optional libycxx include/ directory to stage for WASI runtimes")
set(YCXXC_WASM32_BUILTINS_ESCAPED "${YCXXC_WASM32_BUILTINS}")
string(REPLACE "\\" "\\\\" YCXXC_WASM32_BUILTINS_ESCAPED "${YCXXC_WASM32_BUILTINS_ESCAPED}")
string(REPLACE "\"" "\\\"" YCXXC_WASM32_BUILTINS_ESCAPED "${YCXXC_WASM32_BUILTINS_ESCAPED}")

function(_ycxxc_stage_wasi_runtime triple src_dir)
  if(NOT src_dir OR NOT EXISTS "${src_dir}")
    return()
  endif()
  set(_dst "${PROJECT_BINARY_DIR}/lib/ycxx/${triple}")
  file(MAKE_DIRECTORY "${_dst}")
  foreach(_file libycxx.a libycxx-abi.a libycxx-wasi-crt.a)
    if(EXISTS "${src_dir}/${_file}")
      configure_file("${src_dir}/${_file}" "${_dst}/${_file}" COPYONLY)
    endif()
  endforeach()
  if(EXISTS "${src_dir}/ycxx-link-options")
    configure_file("${src_dir}/ycxx-link-options" "${_dst}/link-options" COPYONLY)
  elseif(EXISTS "${src_dir}/link-options")
    configure_file("${src_dir}/link-options" "${_dst}/link-options" COPYONLY)
  endif()
  if(EXISTS "${src_dir}/generated/include")
    file(COPY "${src_dir}/generated/include" DESTINATION "${_dst}/generated")
  endif()
  if(triple STREQUAL "wasm32-wasip1" AND YCXXC_WASM32_BUILTINS AND EXISTS "${YCXXC_WASM32_BUILTINS}")
    configure_file("${YCXXC_WASM32_BUILTINS}" "${_dst}/libclang_rt.builtins.a" COPYONLY)
  endif()
  if(YCXXC_WASM_LIBYCXX_INCLUDE_DIR AND EXISTS "${YCXXC_WASM_LIBYCXX_INCLUDE_DIR}")
    file(COPY "${YCXXC_WASM_LIBYCXX_INCLUDE_DIR}/" DESTINATION "${_dst}/include")
  endif()
endfunction()
_ycxxc_stage_wasi_runtime("wasm32-wasip1" "${YCXXC_WASM32_WASIP1_RUNTIME_DIR}")
_ycxxc_stage_wasi_runtime("wasm64-wasip1" "${YCXXC_WASM64_WASIP1_RUNTIME_DIR}")

set(YCXXC_OPENMP_BUILD_ARCHIVE "")
set(YCXXC_OPENMP_INSTALL_ARCHIVE "")
if(TARGET ycxx_openmp_runtime)
  include(GNUInstallDirs)
  get_target_property(_openmp_dir ycxx_openmp_runtime BINARY_DIR)
  set(YCXXC_OPENMP_BUILD_ARCHIVE "${_openmp_dir}/${CMAKE_STATIC_LIBRARY_PREFIX}ycxx-openmp${CMAKE_STATIC_LIBRARY_SUFFIX}")
  file(RELATIVE_PATH _openmp_data "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_DATADIR}")
  if(IS_ABSOLUTE "${CMAKE_INSTALL_DATADIR}" OR IS_ABSOLUTE "${CMAKE_INSTALL_BINDIR}")
    set(_openmp_data "${CMAKE_INSTALL_FULL_DATADIR}")
  endif()
  set(YCXXC_OPENMP_INSTALL_ARCHIVE "${_openmp_data}/ycxx/target/x86_64-unknown-linux-gnu/lib/libycxx-openmp.a")
endif()
configure_file(runtime.cppm.in ${CMAKE_CURRENT_BINARY_DIR}/runtime.cppm @ONLY)

add_library(ycxxc_pipeline ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_pipeline PUBLIC FILE_SET CXX_MODULES
  BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
  FILES
  ${CMAKE_CURRENT_BINARY_DIR}/runtime.cppm
  lines.cppm
  diagnostic.cppm
  module_discovery.cppm
  module_interface.cppm
  module_providers.cppm
  mangle.cppm
  tuning.cppm
  back.cppm
  policy_registry.cppm
  policy_objects.cppm
  front.cppm
  policies.cppm
  executable.cppm
  session.cppm
  pipeline.cppm)
target_sources(ycxxc_pipeline PRIVATE diagnostics.cpp groups.cpp tuning.cpp)
target_link_libraries(ycxxc_pipeline PUBLIC ycxxc_parse ycxxc_irgen ycxxc_aarch64 ycxxc_x86_64 ycxxc_wasm ycxxc_link ycxxc_cm ycxxc_json)
target_link_libraries(ycxxc_pipeline PRIVATE ycxxc_c_frontend)
# The programs ycxx links on x86-64 Linux need the runtime archives built (see above).
if(_linux_runtime_archives)
  add_dependencies(ycxxc_pipeline ${_libycxx_targets})
endif()
# The programs ycxx links on arm64 Linux need the runtime directory filled (see above).
if(_aarch64_linux_runtime)
  add_dependencies(ycxxc_pipeline ycxxc_aarch64_linux_runtime)
endif()
if(_x86_64_linux_runtime)
  add_dependencies(ycxxc_pipeline ycxxc_x86_64_linux_runtime)
endif()
# The programs ycxx links on arm64 macOS need the runtime archives built (see above).
if(YCXXC_DARWIN_RUNTIME_ARCHIVES)
  add_dependencies(ycxxc_pipeline ${_libycxx_targets})
  set_target_properties(ycxxc_pipeline PROPERTIES
    YCXXC_DARWIN_RUNTIME_ARCHIVES "${_runtime}"
    YCXXC_DARWIN_RUNTIME_UNDEFINED "${_runtime_undefined}")
endif()
