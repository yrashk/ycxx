# Process-level daemon tests (docs/design/daemon.md §8.2). #98 grows this suite.
set(_daemon_python python3)
# PARITY: by design: Linux subreaping protects PID namespaces with a non-reaping PID 1.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
  list(PREPEND _daemon_python python3 -B "${CMAKE_CURRENT_SOURCE_DIR}/supervise.py")
  add_test(NAME daemon.supervisor COMMAND ${_daemon_python} -B
    "${CMAKE_CURRENT_SOURCE_DIR}/supervise_test.py")
endif()

add_test(NAME daemon.runtime_dir
  COMMAND ${_daemon_python} -B -X utf8 ${CMAKE_CURRENT_SOURCE_DIR}/runtime_dir_test.py)
add_test(NAME daemon.auto_var_init
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/auto_var_init.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.constant_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/constant_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.c23_row_fields
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_row_fields.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_row_fields PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_returned_members
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_returned_members.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_returned_members PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_record_pointer_groups
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_record_pointer_groups.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_record_pointer_groups PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_record_objects
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_record_objects.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_record_objects PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_enum_redefinitions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_enum_redefinitions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_enum_redefinitions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_fixed_aliases
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_fixed_aliases.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_fixed_aliases PROPERTIES LABELS "daemon;compat")

add_test(NAME daemon.c23_short_enum_calls
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_short_enum_calls.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_short_enum_calls PROPERTIES LABELS "daemon;compat")

add_test(NAME daemon.c23_enum_arguments
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_enum_arguments.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_enum_arguments PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_enum_definitions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_enum_definitions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_enum_definitions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_enum_objects
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_enum_objects.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_enum_objects PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_controller_types
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_controller_types.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_controller_types PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_pointer_fields
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_pointer_fields.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_pointer_fields PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_copy_overrides
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_copy_overrides.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_copy_overrides PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_record_arrays
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_record_arrays.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_record_arrays PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_nested_initializers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_nested_initializers.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_nested_initializers PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_ordered_records
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_ordered_records.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_ordered_records PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_body_linkage
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_body_linkage.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_body_linkage PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_arrays
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_arrays.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_arrays PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_scalar_conversions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_scalar_conversions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_scalar_conversions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_enumerators
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_enumerators.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_enumerators PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_double_addresses
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_double_addresses.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_double_addresses PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_member_boundaries
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_member_boundaries.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_member_boundaries PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_double_elements
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_double_elements.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_double_elements PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_record_allocation
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_record_allocation.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_record_allocation PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_flexible_copy
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_flexible_copy.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_flexible_copy PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_flexible_index
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_flexible_index.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_flexible_index PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_flexible_local
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_flexible_local.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_flexible_local PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_flexible_static
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_flexible_static.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_flexible_static PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_callback_storage
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_callback_storage.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_callback_storage PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_member_alignment
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_member_alignment.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_member_alignment PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_file_literals
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_file_literals.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_file_literals PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_block_literals
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_block_literals.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_block_literals PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_record_literals
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_record_literals.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_record_literals PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_literal_pointer_init
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_literal_pointer_init.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_literal_pointer_init PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_nested_literal_storage
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_nested_literal_storage.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_nested_literal_storage PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_scalar_literal_init
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_scalar_literal_init.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_scalar_literal_init PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_literal_address
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_literal_address.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_literal_address PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_structure_literal
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_structure_literal.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_structure_literal PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_literal_reads
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_literal_reads.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_literal_reads PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_literal_stores
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_literal_stores.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_literal_stores PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_recursive_compat
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_recursive_compat.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_recursive_compat PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_compatible_pointers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_compatible_pointers.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_compatible_pointers PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_compatible_copies
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_compatible_copies.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_compatible_copies PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_record_typedefs
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_record_typedefs.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_record_typedefs PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_pointer_tags
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_pointer_tags.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_pointer_tags PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_tagless_records
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_tagless_records.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_tagless_records PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_record_definitions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_record_definitions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_record_definitions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_tag_controllers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_tag_controllers.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_tag_controllers PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_block_tag_forwards
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_block_tag_forwards.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_block_tag_forwards PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_union_parameters
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_union_parameters.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_union_parameters PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_nested_anonymous
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_nested_anonymous.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_nested_anonymous PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_promoted_initializers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_promoted_initializers.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_promoted_initializers PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_promoted_initializers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_promoted_initializers.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_promoted_initializers PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_local_union_storage
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_local_union_storage.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_local_union_storage PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_union_designators
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_union_designators.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_union_designators PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_common_initial
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_common_initial.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_common_initial PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_union_designators
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_union_designators.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_union_designators PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_file_unions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_file_unions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_file_unions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_automatic_unions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_automatic_unions.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_automatic_unions PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_automatic_array_paths
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_automatic_array_paths.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_automatic_array_paths PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_automatic_array_members
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_automatic_array_members.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_automatic_array_members PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_record_integer_clauses
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_record_integer_clauses.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_record_integer_clauses PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_local_records
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_local_records.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_local_records PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_nested_record_members
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_nested_record_members.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_nested_record_members PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_scalar_array_members
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_scalar_array_members.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_scalar_array_members PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_qualified_records
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_qualified_records.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_qualified_records PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_record_object_aliases
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_record_object_aliases.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_record_object_aliases PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_callback_parameter_bounds
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_callback_parameter_bounds.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_callback_parameter_bounds PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_returned_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_returned_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_returned_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_direct_callback_tables
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_direct_callback_tables.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_direct_callback_tables PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_direct_auto_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_direct_auto_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_direct_auto_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_direct_callback_objects
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_direct_callback_objects.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_direct_callback_objects PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_linked_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_linked_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_linked_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_adjusted_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_adjusted_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_adjusted_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_callback_tables
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_callback_tables.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_callback_tables PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_linked_record_values
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_linked_record_values.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_linked_record_values PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_mixed_prototypes
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_mixed_prototypes.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_mixed_prototypes PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_zero_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_zero_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_zero_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_callback_factories
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_callback_factories.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_callback_factories PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_static_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_static_callbacks.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_static_callbacks PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_post_store_guards
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_post_store_guards.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_post_store_guards PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_tagless_definition_formals
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_tagless_definition_formals.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_tagless_definition_formals PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_number_char_boundary
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_number_char_boundary.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_number_char_boundary PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_conditional_suffix
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_conditional_suffix.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_conditional_suffix PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_pp_comma_warnings
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_pp_comma_warnings.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_pp_comma_warnings PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.c23_macro_spacing
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_macro_spacing.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_macro_spacing PROPERTIES LABELS "daemon;compat")
# PARITY: by design: #4707 checks the native Linux glibc assert.h diagnostic.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_test(NAME daemon.c23_hosted_assert
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_hosted_assert.py $<TARGET_FILE:ycxxc>)
  set_tests_properties(daemon.c23_hosted_assert PROPERTIES LABELS "daemon;compat")
endif()
add_test(NAME daemon.embed_dir
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/embed_dir.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.embed_dir PROPERTIES LABELS "daemon;compat")
foreach(_compat_group IN ITEMS
  general_core general_lambdas general_templates general_syntax
  abi_calls abi_layout
  constraints_lambdas constraints_folds constraints_packs)
  add_test(NAME daemon.compatibility_${_compat_group}
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/compatibility.py $<TARGET_FILE:ycxxc>
            "${CMAKE_CXX_COMPILER}" ${_compat_group})
  set_tests_properties(daemon.compatibility_${_compat_group} PROPERTIES
    COST 300
    LABELS "daemon;compat;heavy")
endforeach()
add_test(NAME daemon.compare COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/compare.py $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/tests/own)
# Overlap the comparison with other tests even before CTest has timing history (#1230).
set_tests_properties(daemon.compare PROPERTIES COST 400 LABELS "daemon;heavy")
add_test(NAME daemon.no_rtti
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/no_rtti.py
          $<TARGET_FILE:ycxxc> "${YCXXC_LIBYCXX_SOURCE_DIR}" "${CMAKE_CXX_COMPILER}")
add_executable(ycxxc_daemon_process process_driver.cpp)
target_link_libraries(ycxxc_daemon_process PRIVATE ycxxc_lib ycxxc_new)
add_test(NAME daemon.process COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/process.py $<TARGET_FILE:ycxxc> $<TARGET_FILE:ycxxc_daemon_process>)
add_test(NAME daemon.freestanding
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/freestanding.py
          $<TARGET_FILE:ycxxc> "${YCXXC_LIBYCXX_SOURCE_DIR}")
add_test(NAME daemon.aggregate_alignment
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/aggregate_alignment.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.c23_scalar_alignment
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_scalar_alignment.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_scalar_alignment PROPERTIES LABELS "daemon;compat")
add_test(NAME daemon.pic
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/pic.py $<TARGET_FILE:ycxxc>
          "${YCXXC_LIBYCXX_SOURCE_DIR}" "${CMAKE_CXX_COMPILER}" "${CMAKE_LINKER}")
add_test(NAME daemon.lsp COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/lsp.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.diagnostics COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.deduction_guide_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.py $<TARGET_FILE:ycxxc> deduction-guides)
add_test(NAME daemon.function_deduction_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/diagnostics.py $<TARGET_FILE:ycxxc> function-deduction)
add_test(NAME daemon.link_input_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/link_input_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.undefined_symbol_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/undefined_symbol_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.trace COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/trace.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.trace_tui COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/trace_tui.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.frontend_trace_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/frontend_trace_callbacks.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.backend_link_trace_callbacks
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/backend_link_trace_callbacks.py $<TARGET_FILE:ycxxc>)
# PARITY: by design: Linux RLIMIT_AS reliably rejects worker stack reservations, rather than
# depending on thread quotas or exhausting resources shared by the machine.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT YCXXC_SANITIZE)
  add_test(NAME daemon.worker_startup_diagnostics
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/worker_startup_diagnostics.py $<TARGET_FILE:ycxxc>)
endif()
add_test(NAME daemon.macro_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/macro_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.optimization COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/optimization.py
  $<TARGET_FILE:ycxxc> $<BOOL:${YCXXC_BUILD_SHARED_LIBS}>)
# PARITY: #2723. The first OpenMP runtime is available on hosted x86-64 Linux.
if(TARGET ycxx_openmp_runtime)
  add_test(NAME daemon.openmp_cpu
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/openmp_cpu.py
            $<TARGET_FILE:ycxxc> "${CMAKE_CXX_COMPILER}")
endif()
add_test(NAME daemon.system_includes
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/system_includes.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.nostdincxx
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/nostdincxx.py
          $<TARGET_FILE:ycxxc> "${YCXXC_LIBYCXX_SOURCE_DIR}")
add_test(NAME daemon.nostdinc
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/nostdinc.py
          $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/resources/linux/include)
if(CMAKE_GENERATOR MATCHES "^Ninja")
  set(YCXX_DEPFILE_TEST_NINJA "${CMAKE_MAKE_PROGRAM}")
else()
  find_program(YCXX_DEPFILE_TEST_NINJA NAMES ninja ninja-build)
endif()
add_test(NAME daemon.depfiles
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/depfiles.py
          $<TARGET_FILE:ycxxc> "${YCXX_DEPFILE_TEST_NINJA}")
add_test(NAME daemon.no_exceptions
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/no_exceptions.py
          $<TARGET_FILE:ycxxc> "${YCXXC_LIBYCXX_SOURCE_DIR}" "${CMAKE_READELF}")

# PARITY: by design: checks x86-64 ELF relocation metadata and runs native mixed objects.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME daemon.weak_undefined_object
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/weak_undefined_object.py
            $<TARGET_FILE:ycxxc> "${YCXXC_LIBYCXX_SOURCE_DIR}"
            "${CMAKE_CXX_COMPILER}" "${CMAKE_READELF}" "${CMAKE_AR}")
  add_test(NAME daemon.derived_virtual_destructor
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/derived_virtual_destructor.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME daemon.derived_virtual_destructor_alignment
    COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/derived_virtual_destructor_alignment.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
endif()

add_test(NAME daemon.warning_options
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/warning_options.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.member_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/member_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.policy_link_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/policy_link_diagnostics.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.policy_registry_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/policy_registry_diagnostics.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.policy_default_effect_arguments
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/policy_default_effect_arguments.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.engine_snapshot
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/engine_snapshot.py
          $<TARGET_FILE:ycxxc> $<TARGET_FILE:unit_engine_snapshot>)

add_test(NAME daemon.project_build COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/project_build.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_build_watch COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/project_build_watch.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.project_library_cycle
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_library_cycle.py $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
add_test(NAME daemon.project_source_path
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_source_path.py $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})

add_test(NAME daemon.project_targets
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_targets.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_action_target
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_action_target.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.staged_output_diagnostics
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/staged_output_diagnostics.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_module_discovery
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_module_discovery.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_module_providers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_module_providers.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_module_graph
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_module_graph.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_configured_module_import
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_configured_module_import.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.module_dependency_cycle
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_dependency_cycle.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_primary_reexports
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_primary_reexports.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.module_interface_producer
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_interface_producer.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.module_interface_loader
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_interface_loader.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.module_interface_dependency
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_interface_dependency.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.module_import_inclusion
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_import_inclusion.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.module_import_inclusion PROPERTIES LABELS "compat;daemon")

add_test(NAME daemon.c23_cpp_attribute_probe
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/c23_cpp_attribute_probe.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.c23_cpp_attribute_probe PROPERTIES LABELS "daemon;compat")

add_test(NAME daemon.module_function_linkage_edits
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_function_linkage_edits.py $<TARGET_FILE:ycxxc>)
set_tests_properties(daemon.module_function_linkage_edits PROPERTIES LABELS "compat;daemon")

add_test(NAME daemon.module_interface_pairing
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/module_interface_pairing.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.project_module_artifacts
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_module_artifacts.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.project_link_inputs
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_link_inputs.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.project_host_static_archive_inputs
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_static_archive_inputs.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.project_host_library_static_archive_inputs
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_library_static_archive_inputs.py $<TARGET_FILE:ycxxc> "${CMAKE_AR}")

add_test(NAME daemon.project_archive_consumer_bindings
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_archive_consumer_bindings.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_foreign_make
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_foreign_make.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_staged_tool
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_staged_tool.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_native_host_tool
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_native_host_tool.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_cxx_libraries
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_cxx_libraries.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_library_generated_headers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_library_generated_headers.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_role_bound_library_headers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_role_bound_library_headers.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_library_generated_sources
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_library_generated_sources.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_role_bound_library_sources
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_role_bound_library_sources.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_generated_headers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_generated_headers.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.project_host_generated_sources
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_generated_sources.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_native_host_witness
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_native_host_witness.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_producer_witness
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_producer_witness.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_host_planning_inputs
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_host_planning_inputs.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_staged_witness
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_staged_witness.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_witness_helpers
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_witness_helpers.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_runtime_assets
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_runtime_assets.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_inspection COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/project_inspection.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.project_language_settings
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_language_settings.py $<TARGET_FILE:ycxxc>)
add_test(NAME daemon.project_graph_target_identity
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_graph_target_identity.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_rule_package COMMAND ${_daemon_python} ${CMAKE_CURRENT_SOURCE_DIR}/project_rule_package.py $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})

add_test(NAME daemon.project_toolchain_probe
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_toolchain_probe.py
          $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})

add_test(NAME daemon.project_native_rule_probe
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_native_rule_probe.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_capability_header
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_capability_header.py
          $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})

add_test(NAME daemon.project_package_probe
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_package_probe.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_shader_bundle
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_shader_bundle.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_generated_inventory
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_generated_inventory.py $<TARGET_FILE:ycxxc>)

add_test(NAME daemon.project_shader_reflection
  COMMAND ${_daemon_python} -B ${CMAKE_CURRENT_SOURCE_DIR}/project_shader_reflection.py $<TARGET_FILE:ycxxc>)

get_directory_property(_daemon_tests TESTS)
foreach(_t IN LISTS _daemon_tests)
  set_property(TEST "${_t}" APPEND PROPERTY LABELS daemon)
  # PARITY: by design: allow the Linux supervisor to drain after a CTest timeout.
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    set_tests_properties("${_t}" PROPERTIES
      TIMEOUT_SIGNAL_NAME SIGTERM TIMEOUT_SIGNAL_GRACE_PERIOD 25)
  endif()
  if(_t MATCHES "^daemon\\.project_")
    set_property(TEST "${_t}" APPEND PROPERTY LABELS project)
  endif()
endforeach()
