# The in-memory object, its Mach-O, ELF64, and WebAssembly readers and writers, and archive containers.
add_library(ycxxc_obj ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_obj PUBLIC FILE_SET CXX_MODULES FILES
  wasm_types.cppm obj.cppm macho.cppm elf.cppm wasm.cppm archive.cppm)
target_sources(ycxxc_obj PRIVATE module_pairings.cpp wasm_write.cpp wasm_read.cpp)
target_link_libraries(ycxxc_obj PUBLIC ycxxc_options ycxxc_hash ycxxc_engine)
