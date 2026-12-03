# ycxx.fp: floating-point values in software, for the formats the host has no type for
# (binary128, x87 extended): literal rounding, conversions and arithmetic (#1997).
add_library(ycxxc_fp ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_fp PUBLIC FILE_SET CXX_MODULES FILES fp.cppm)
target_sources(ycxxc_fp PRIVATE fp.cpp)
target_link_libraries(ycxxc_fp PUBLIC ycxxc_options)
