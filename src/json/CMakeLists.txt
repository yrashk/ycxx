add_library(ycxxc_json ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_json PUBLIC FILE_SET CXX_MODULES FILES json.cppm schema.cppm)
target_sources(ycxxc_json PRIVATE json.cpp schema.cpp)
target_link_libraries(ycxxc_json PUBLIC ycxxc_options PRIVATE ycxxc_lex)
