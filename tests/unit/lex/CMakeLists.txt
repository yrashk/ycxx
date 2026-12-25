ycxxc_unit_test(lex lex_test.cpp ycxxc_pp)
ycxxc_unit_test(lex_source_splicing source_splicing_test.cpp ycxxc_lex)
add_test(NAME unit.lex_source_splicing_snapshot
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/source_splicing_snapshot.py $<TARGET_FILE:unit_lex_source_splicing>)

# Lexing throughput. Not a test: run it from an optimized build (YCXX_BUILD_TYPE=Release).
add_executable(lex_bench bench.cpp)
target_link_libraries(lex_bench PRIVATE ycxxc_pp)
