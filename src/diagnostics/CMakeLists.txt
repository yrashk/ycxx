# The shared diagnostic layout sits above lex and below preprocessing and semantic analysis.
add_library(ycxxc_diagnostics ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_diagnostics PUBLIC FILE_SET CXX_MODULES FILES diagnostics.cppm)
target_sources(ycxxc_diagnostics PRIVATE render.cpp)
target_link_libraries(ycxxc_diagnostics PUBLIC ycxxc_lex)
