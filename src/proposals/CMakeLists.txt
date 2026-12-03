# ycxx.proposals: lowerings of proposals implemented ahead of adoption (`-fproposal=`), and the
# rewriter behind `ycxx rewrite` (docs/design/p2688-match.md).
add_library(ycxxc_proposals ${YCXXC_COMPONENT_TYPE})
target_sources(ycxxc_proposals PUBLIC FILE_SET CXX_MODULES FILES proposals.cppm)
target_sources(ycxxc_proposals PRIVATE proposals.cpp p2688.cpp)
target_link_libraries(ycxxc_proposals PUBLIC ycxxc_lex)
