add_library(ycxxc_c_frontend ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_c_frontend PUBLIC FILE_SET CXX_MODULES FILES
  builtin_specifiers.cppm direct_prototype.cppm function_declarations.cppm)
target_sources(ycxxc_c_frontend PRIVATE
  builtin_specifiers.cpp direct_prototype.cpp function_declarations.cpp)
target_link_libraries(ycxxc_c_frontend PUBLIC ycxxc_ast ycxxc_lex ycxxc_sema)
