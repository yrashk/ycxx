# The libycxx the programs ycxx links take as their runtime (#3743).
#
# Ordinarily that is the build's own libycxx (deps/libycxx): its static archives and the link
# options it writes for programs (ycxx-link-options). A sanitizer build (YCXXC_SANITIZE) instruments
# that libycxx for the compiler's sake, and a program ycxx links has no sanitizer runtime, so it
# would fail on undefined `__tsan_*` (or `__asan_*`, `__ubsan_*`) symbols. Such a build therefore
# also configures an uninstrumented libycxx of the same source, compilers and build type in
# <build>/deps/libycxx-programs, and builds its two archives before ycxx's pipeline; the programs
# ycxx links then link what they link in an ordinary build.
#
#   ycxxc_program_runtime(<dir-var> <targets-var> <archives-var>)
#
# sets <dir-var> to the directory holding libycxx.a, libycxx-abi.a and ycxx-link-options,
# <targets-var> to the targets that build them, and <archives-var> to the two archives' paths. Call it only when the targets ycxx and ycxx_abi
# exist.
function(ycxxc_program_runtime dir_var targets_var archives_var)
  macro(_ycxxc_program_runtime_archives dir)
    set(${archives_var}
      "${dir}/${CMAKE_STATIC_LIBRARY_PREFIX}ycxx${CMAKE_STATIC_LIBRARY_SUFFIX}"
      "${dir}/${CMAKE_STATIC_LIBRARY_PREFIX}ycxx-abi${CMAKE_STATIC_LIBRARY_SUFFIX}" PARENT_SCOPE)
  endmacro()
  if(NOT YCXXC_SANITIZE)
    get_target_property(dir ycxx BINARY_DIR)
    set(${dir_var} "${dir}" PARENT_SCOPE)
    set(${targets_var} ycxx ycxx_abi PARENT_SCOPE)
    _ycxxc_program_runtime_archives("${dir}")
    return()
  endif()
  if(TARGET ycxxc_program_libycxx)
    get_target_property(dir ycxxc_program_libycxx YCXXC_PROGRAM_RUNTIME_DIR)
    set(${dir_var} "${dir}" PARENT_SCOPE)
    set(${targets_var} ycxxc_program_libycxx PARENT_SCOPE)
    _ycxxc_program_runtime_archives("${dir}")
    return()
  endif()

  set(dir "${PROJECT_BINARY_DIR}/deps/libycxx-programs")
  # The settings ycxx gives deps/libycxx (the top-level CMakeLists.txt), without the sanitizer.
  set(args
    -G "${CMAKE_GENERATOR}"
    "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}"
    "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}"
    "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    "-DCMAKE_AR=${CMAKE_AR}"
    "-DCMAKE_RANLIB=${CMAKE_RANLIB}"
    "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}"
    "-DCMAKE_C_FLAGS=${CMAKE_C_FLAGS}"
    "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}"
    -DYCXX_SANITIZE=
    -DYCXX_MODULES=ON
    -DYCXX_SOURCE_MODULES=OFF
    -DYCXX_WERROR=OFF
    -DYCXX_INSTALL=OFF)
  if(CMAKE_BUILD_TYPE)
    string(TOUPPER "${CMAKE_BUILD_TYPE}" config)
    list(APPEND args
      "-DCMAKE_C_FLAGS_${config}=${CMAKE_C_FLAGS_${config}}"
      "-DCMAKE_CXX_FLAGS_${config}=${CMAKE_CXX_FLAGS_${config}}")
  endif()
  if(CMAKE_TOOLCHAIN_FILE)
    list(APPEND args "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
  endif()
  foreach(var IN ITEMS YCXX_TOOLCHAINS YCXX_COMPILER YCXX_GCC_INSTALL_DIR)
    if(DEFINED ${var})
      list(APPEND args "-D${var}=${${var}}")
    endif()
  endforeach()
  # Configured with ycxx (cheap when nothing changed), so its link options exist when the pipeline
  # reads them below; built as a step of ycxx's build.
  message(STATUS "ycxx: an uninstrumented libycxx for the programs ycxx links, in ${dir}")
  execute_process(COMMAND ${CMAKE_COMMAND} -S "${YCXXC_LIBYCXX_SOURCE_DIR}" -B "${dir}" ${args}
                  RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE out)
  if(NOT status EQUAL 0)
    message(FATAL_ERROR "ycxx: configuring the programs' libycxx in ${dir} failed:\n${out}")
  endif()
  set(archives
    "${dir}/${CMAKE_STATIC_LIBRARY_PREFIX}ycxx${CMAKE_STATIC_LIBRARY_SUFFIX}"
    "${dir}/${CMAKE_STATIC_LIBRARY_PREFIX}ycxx-abi${CMAKE_STATIC_LIBRARY_SUFFIX}")
  # Always run: the nested build decides what is out of date.
  add_custom_target(ycxxc_program_libycxx
    COMMAND ${CMAKE_COMMAND} --build "${dir}" --target ycxx ycxx_abi
    BYPRODUCTS ${archives}
    USES_TERMINAL
    COMMENT "libycxx, uninstrumented, for the programs ycxx links"
    VERBATIM)
  set_target_properties(ycxxc_program_libycxx PROPERTIES YCXXC_PROGRAM_RUNTIME_DIR "${dir}")
  set(${dir_var} "${dir}" PARENT_SCOPE)
  set(${targets_var} ycxxc_program_libycxx PARENT_SCOPE)
  _ycxxc_program_runtime_archives("${dir}")
endfunction()
