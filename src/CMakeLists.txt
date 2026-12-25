# One binary, many fronts (DECISIONS §4.7): the daemon and its clients are modules of one
# executable. src/driver picks the front from the command line; src/daemon and src/client hold
# the fronts themselves.
# Libraries, lowest first.
add_subdirectory(execution)
add_subdirectory(memory)
add_subdirectory(hash)
add_subdirectory(annotations)
add_subdirectory(json)
add_subdirectory(fp)
add_subdirectory(cm)
add_subdirectory(stack)
add_subdirectory(ast)
add_subdirectory(engine)
add_subdirectory(trace)
add_subdirectory(lex)
add_subdirectory(diagnostics)
add_subdirectory(proposals)
add_subdirectory(pp)
add_subdirectory(ir)
add_subdirectory(items)
add_subdirectory(irgen)
add_subdirectory(interp)
add_subdirectory(obj)
add_subdirectory(link)
add_subdirectory(sema)
add_subdirectory(parse)
add_subdirectory(c_frontend)
add_subdirectory(target/aarch64)
add_subdirectory(target/x86_64)
add_subdirectory(target/wasm)
add_subdirectory(pipeline)
add_subdirectory(project_build)
add_subdirectory(lsp)
add_subdirectory(client)
add_subdirectory(daemon)


add_library(ycxx::annotations ALIAS ycxxc_annotations)
set_target_properties(ycxxc_annotations PROPERTIES EXPORT_NAME annotations)
add_library(ycxx::engine ALIAS ycxxc_engine)
set_target_properties(ycxxc_engine PROPERTIES EXPORT_NAME engine)
add_library(ycxx::json ALIAS ycxxc_json)
set_target_properties(ycxxc_json PROPERTIES EXPORT_NAME json)
add_library(ycxx::preprocessor ALIAS ycxxc_pp)
set_target_properties(ycxxc_pp PROPERTIES EXPORT_NAME preprocessor)
add_library(ycxx::frontend ALIAS ycxxc_parse)
set_target_properties(ycxxc_parse PROPERTIES EXPORT_NAME frontend)
add_library(ycxx::ir ALIAS ycxxc_ir)
set_target_properties(ycxxc_ir PROPERTIES EXPORT_NAME ir)
add_library(ycxx::object ALIAS ycxxc_obj)
set_target_properties(ycxxc_obj PROPERTIES EXPORT_NAME object)
add_library(ycxx::linker ALIAS ycxxc_link)
set_target_properties(ycxxc_link PROPERTIES EXPORT_NAME linker)
add_library(ycxx::compiler ALIAS ycxxc_pipeline)
set_target_properties(ycxxc_pipeline PROPERTIES EXPORT_NAME compiler)
add_library(ycxx::project_build ALIAS ycxxc_project_build)
set_target_properties(ycxxc_project_build PROPERTIES EXPORT_NAME project_build)

# The version module, rewritten on every build when the git revision changes (#2455); written at
# configure time too, so that it exists before the first build scans the modules.
find_package(Git QUIET)
set(_ycxx_version_script
  -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/version.cppm.in -DOUT=${CMAKE_CURRENT_BINARY_DIR}/version.cppm
  -DVERSION=${PROJECT_VERSION} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DGIT=${GIT_EXECUTABLE}
  -P ${PROJECT_SOURCE_DIR}/cmake/ycxx-version.cmake)
execute_process(COMMAND ${CMAKE_COMMAND} ${_ycxx_version_script} COMMAND_ERROR_IS_FATAL ANY)
add_custom_target(ycxxc_version
  COMMAND ${CMAKE_COMMAND} ${_ycxx_version_script}
  BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/version.cppm
  VERBATIM)

add_library(ycxxc_lib ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_lib PUBLIC FILE_SET CXX_MODULES
  BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
  FILES
    ${CMAKE_CURRENT_BINARY_DIR}/version.cppm
    driver/driver.cppm
    driver/archive.cppm
    driver/rewrite.cppm
    driver/runtime.cppm
    client/client.cppm)
target_link_libraries(ycxxc_lib PUBLIC ycxxc_options ycxxc_daemon ycxxc_obj)
add_dependencies(ycxxc_lib ycxxc_version)

add_executable(ycxxc main.cpp)
set_target_properties(ycxxc PROPERTIES OUTPUT_NAME ycxx RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)
target_link_libraries(ycxxc PRIVATE ycxxc_lib ycxxc_new)
if(TARGET ycxx_openmp_runtime)
  add_dependencies(ycxxc ycxx_openmp_runtime)
endif()

# Mach-O executables export their weak definitions. dyld then resolves each one by name at every
# launch: ~41k template and inline instantiations, ~135 ms per Debug ycxx process (#1729). The
# tests launch ycxx thousands of times. An ELF executable exports none of them. So export only main
# and the allocation table, which a later-loaded image coalesces to (deps/libycxx/cmake/
# ycxx-link.cmake; ELF exports it with --export-dynamic-symbol). Other images bind to the
# executable's definitions in the shared-component, system-library and sanitizer builds, which
# keep the default exports.
if(APPLE AND NOT YCXXC_BUILD_SHARED_LIBS AND YCXXC_STDLIB STREQUAL "libycxx" AND NOT YCXXC_SANITIZE)
  target_link_options(ycxxc PRIVATE
    "LINKER:-exported_symbol,_main" "LINKER:-exported_symbol,___ycxx_allocation_functions")
endif()

if(YCXXC_STDLIB STREQUAL "system")
  # Rule workers start this executable with a sanitized environment, even when GCC is installed
  # outside the system loader's search directories.
  execute_process(COMMAND "${CMAKE_CXX_COMPILER}" "-print-file-name=libstdc++${CMAKE_SHARED_LIBRARY_SUFFIX}"
    OUTPUT_VARIABLE stock_runtime OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
  if(IS_ABSOLUTE "${stock_runtime}" AND EXISTS "${stock_runtime}")
    file(REAL_PATH "${stock_runtime}" stock_runtime)
    cmake_path(GET stock_runtime PARENT_PATH stock_runtime_directory)
    set_property(TARGET ycxxc APPEND PROPERTY BUILD_RPATH "${stock_runtime_directory}")
  endif()
endif()
