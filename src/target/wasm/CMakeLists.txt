# ycxx.target.wasm: WebAssembly (wasm32 and wasm64) structured-CFG code generation and assembly.
add_library(ycxxc_wasm ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_wasm PUBLIC FILE_SET CXX_MODULES FILES
  wasm.cppm)
target_sources(ycxxc_wasm PRIVATE
  cfg.cpp
  emit.cpp
  assemble.cpp)
target_link_libraries(ycxxc_wasm PUBLIC ycxxc_lower ycxxc_obj)
