# ycxx.annotations: annotated spans for rendered L1, L2, and ASM outputs (#3712).
add_library(ycxxc_annotations ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_annotations PUBLIC FILE_SET CXX_MODULES FILES annotations.cppm)
target_link_libraries(ycxxc_annotations PUBLIC ycxxc_options)
