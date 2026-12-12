ycxxc_unit_test(json_schema schema_test.cpp ycxxc_json)

add_executable(unit_json_conformance conformance_test.cpp)
target_link_libraries(unit_json_conformance PRIVATE ycxxc_unit ycxxc_json)
add_test(NAME unit.json_syntax_vectors
  COMMAND unit_json_conformance syntax ${CMAKE_CURRENT_SOURCE_DIR}/vectors/json)
add_test(NAME unit.json_schema_vectors
  COMMAND unit_json_conformance schema ${CMAKE_CURRENT_SOURCE_DIR}/vectors/schemas)
