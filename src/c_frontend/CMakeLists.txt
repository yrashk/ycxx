add_library(ycxxc_c_frontend ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_c_frontend PUBLIC FILE_SET CXX_MODULES FILES
  builtin_specifiers.cppm direct_prototype.cppm function_declarations.cppm
  int_expression.cppm direct_int_call.cppm int_return_body.cppm translation_unit.cppm)
target_sources(ycxxc_c_frontend PRIVATE
  builtin_specifiers.cpp direct_prototype.cpp function_declarations.cpp
  int_expression.cpp direct_int_call.cpp int_return_body.cpp translation_unit.cpp)
target_link_libraries(ycxxc_c_frontend PUBLIC ycxxc_ast ycxxc_diagnostics ycxxc_lex ycxxc_pp ycxxc_sema ycxxc_stack)
