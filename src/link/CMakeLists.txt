# ycxx.link: signed arm64 macOS (#42), x86-64/AArch64 Linux ELF, and WebAssembly executable images.
add_library(ycxxc_link ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_link PUBLIC FILE_SET CXX_MODULES FILES link.cppm sha256.cppm abi_manifest.cppm elf.cppm elf_shared.cppm elf_hosted.cppm wasm.cppm)
target_sources(ycxxc_link PRIVATE macho_dylib.cpp elf_hosted.cpp wasm.cpp)
target_link_libraries(ycxxc_link PUBLIC ycxxc_obj ycxxc_hash ycxxc_diagnostics)
