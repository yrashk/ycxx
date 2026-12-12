# The c++-compatible request handler (ycxx.compile), shared by the daemon and the in-process path.
set(YCXXC_TUNING_IMAGE_IS_COMPILER true)
if(YCXXC_BUILD_SHARED_LIBS)
  set(YCXXC_TUNING_IMAGE_IS_COMPILER false)
endif()
set(YCXXC_TUNING_USE_PROCFS false)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(YCXXC_TUNING_USE_PROCFS true)
endif()
configure_file(compile_host.cppm.in ${CMAKE_CURRENT_BINARY_DIR}/compile_host.cppm @ONLY)
add_library(ycxxc_compile ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_compile PUBLIC FILE_SET CXX_MODULES
  BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
  FILES compile.cppm ${CMAKE_CURRENT_BINARY_DIR}/compile_host.cppm)
target_link_libraries(ycxxc_compile PUBLIC ycxxc_pipeline)
