find_package(Threads REQUIRED)

add_library(ycxx_openmp_runtime STATIC team.cpp allocator.cpp)
set_target_properties(ycxx_openmp_runtime PROPERTIES
  OUTPUT_NAME ycxx-openmp
  POSITION_INDEPENDENT_CODE ON)
target_compile_features(ycxx_openmp_runtime PRIVATE cxx_std_26)
# The private callback is non-throwing. Keep the archive independent of the C++ unwinder.
target_compile_options(ycxx_openmp_runtime PRIVATE -fno-exceptions)
target_link_libraries(ycxx_openmp_runtime PRIVATE Threads::Threads)

if(YCXXC_INSTALL)
  include(GNUInstallDirs)
  install(TARGETS ycxx_openmp_runtime
    ARCHIVE DESTINATION "${CMAKE_INSTALL_DATADIR}/ycxx/target/x86_64-unknown-linux-gnu/lib")
endif()
