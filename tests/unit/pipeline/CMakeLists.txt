# The pipeline (#43). On arm64 macOS, unit.pipeline also links and runs what it compiles.
add_executable(unit_pipeline pipeline_test.cpp)
target_link_libraries(unit_pipeline PRIVATE ycxxc_unit ycxxc_pipeline)
# PARITY: by design: runs the arm64 Mach-O executables it links, which only macOS can
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
  add_test(NAME unit.pipeline COMMAND unit_pipeline --run ${CMAKE_CURRENT_BINARY_DIR}/run)
else()
  add_test(NAME unit.pipeline COMMAND unit_pipeline)
endif()

# The pipeline's cells (#63): what a second build and an edit re-execute, and incremental == cold.
ycxxc_unit_test(pipeline_incremental incremental_test.cpp ycxxc_pipeline)
ycxxc_unit_test(pipeline_zero_fill zero_fill_test.cpp ycxxc_pipeline ycxxc_trace ycxxc_new)
add_test(NAME unit.tuning_profile_schema
  COMMAND python3 -B ${PROJECT_SOURCE_DIR}/tools/gen-tuning-profile-schema --check)

ycxxc_unit_test(pipeline_elf_executable elf_executable_test.cpp ycxxc_pipeline)
ycxxc_unit_test(pipeline_aarch64_runtime aarch64_runtime_test.cpp ycxxc_pipeline)
ycxxc_unit_test(pipeline_c23_array_prototype c23_array_prototype_test.cpp ycxxc_pipeline ycxxc_trace)
ycxxc_unit_test(pipeline_c23_gnu_printf_format c23_gnu_printf_format_test.cpp ycxxc_pipeline ycxxc_trace)
ycxxc_unit_test(pipeline_c23_address_call c23_address_call_test.cpp ycxxc_pipeline)
ycxxc_unit_test(pipeline_c23_static_assertion c23_static_assertion_test.cpp ycxxc_pipeline)
ycxxc_unit_test(pipeline_c23_tentative_object c23_tentative_object_test.cpp ycxxc_pipeline ycxxc_trace)
ycxxc_unit_test(pipeline_c23_typedef_chain c23_typedef_chain_test.cpp ycxxc_pipeline)
target_compile_definitions(unit_pipeline_c23_typedef_chain PRIVATE
  YCXX_C23_COMMON_INCLUDE="${PROJECT_SOURCE_DIR}/resources/common/include")
ycxxc_unit_test(pipeline_c23_while_assignment c23_while_assignment_test.cpp ycxxc_pipeline)
add_test(NAME unit.linux_ycxx_static
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_ycxx_static.py $<TARGET_FILE:ycxxc>)
set_tests_properties(unit.linux_ycxx_static PROPERTIES LABELS "unit;area:pipeline")
add_test(NAME unit.linux_cross_hosted_elf
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_cross_hosted_elf.py $<TARGET_FILE:ycxxc>)
set_tests_properties(unit.linux_cross_hosted_elf PROPERTIES LABELS "unit;area:pipeline")
set(ownership_include ${PROJECT_SOURCE_DIR}/packages/ycxx-policies/include)
add_test(NAME unit.policies_ownership
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_ownership.py
          $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/examples/affine ${ownership_include} --target=arm64-apple-darwin)
# It compiles without running, so the AArch64 Linux target's world is checked on every host (#1991).
add_test(NAME unit.policies_ownership_aarch64_linux
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_ownership.py
          $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/examples/affine ${ownership_include}
          --target=aarch64-unknown-linux-gnu)
add_test(NAME unit.policies_contracts
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_contracts.py
          $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${ownership_include} ${PROJECT_SOURCE_DIR}/examples/affine)
add_test(NAME unit.policies_variants
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_variants.py
          $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${ownership_include})
add_test(NAME unit.policies_effects
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_effects.py
          $<TARGET_FILE:ycxxc> ${ownership_include})
add_test(NAME unit.policies_grades
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_grades.py
          $<TARGET_FILE:ycxxc> ${ownership_include})
add_test(NAME unit.policies_package
  COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_package.py
          ${CMAKE_COMMAND} ${CMAKE_CXX_COMPILER} ${PROJECT_SOURCE_DIR}/packages/ycxx-policies)
add_test(NAME unit.dependent_fabsl
  COMMAND ${CMAKE_COMMAND} -DYCXX=$<TARGET_FILE:ycxxc>
          -P ${CMAKE_CURRENT_SOURCE_DIR}/dependent_fabsl.cmake)
# Both targets' objects, on every host: the string builtins' C symbols appear once (#248).
add_test(NAME unit.string_builtin_symbols
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/string_builtin_symbols.py $<TARGET_FILE:ycxxc>)
add_test(NAME unit.named_module_interface
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/named_module_interface.py $<TARGET_FILE:ycxxc>)
set_tests_properties(unit.named_module_interface PROPERTIES LABELS "unit;compat;area:pipeline")
add_test(NAME unit.checked_unsigned_overflow
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/checked_unsigned_overflow.py $<TARGET_FILE:ycxxc>)
# PARITY: by design: all hosts check the emitted and linked arm64 Mach-O records.
# Only an arm64 macOS host can run the Mach-O exception propagation test.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" AND NOT CMAKE_CROSSCOMPILING)
  set(darwin_unwind_host ${CMAKE_CXX_COMPILER})
endif()
add_test(NAME unit.darwin_cleanup_free_unwind
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_cleanup_free_unwind.py
          $<TARGET_FILE:ycxxc> ${darwin_unwind_host})
add_test(NAME unit.darwin_local_unwind
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_local_unwind.py
          $<TARGET_FILE:ycxxc> ${darwin_unwind_host})
# PARITY: by design: all hosts check Mach-O dylib bytes. The platform linker,
# signature verification, and the arm64 Darwin loader run on native macOS.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" AND NOT CMAKE_CROSSCOMPILING)
  set(darwin_shared_host /usr/bin/cc /usr/bin/codesign)
endif()
add_test(NAME unit.darwin_shared_output
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_shared_output.py
          $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/resources/rules ${darwin_shared_host})
add_test(NAME unit.darwin_dylib_input
  COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_dylib_input.py
          $<TARGET_FILE:ycxxc> ${darwin_shared_host})
# PARITY: by design: runs what it links with the host's linker; the Linux block registers its own
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$" AND NOT CMAKE_CROSSCOMPILING)
  # The Mach-O counterpart of unit.linux_inline (#124).
  find_program(YCXXC_NM NAMES nm REQUIRED)
  add_test(NAME unit.darwin_inline
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/darwin_inline.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${YCXXC_NM} ${CMAKE_AR})
  # The Mach-O counterpart of unit.linux_vague_linkage (#1928, #2051).
  add_test(NAME unit.darwin_vague_linkage
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_vague_linkage.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${YCXXC_NM})
  # The Mach-O counterpart of unit.linux_inline_dynamic_init (#368).
  add_test(NAME unit.darwin_inline_dynamic_init
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_inline_dynamic_init.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${YCXXC_NM})
  add_test(NAME unit.tu_local_parameter_symbols
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tu_local_parameter_symbols.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} darwin)
  # Two units sharing a nested class's inline static members (#306); unit.linux_nested_classes
  # checks the same on Linux.
  add_test(NAME unit.darwin_nested_classes
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/nested_classes.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} darwin)
  # Two units sharing the closures of static members, variable templates and inline variables
  # (#338); unit.linux_lambda_declarations checks the same on Linux.
  add_test(NAME unit.darwin_lambda_declarations
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/lambda_declarations.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} darwin)
  # Two units sharing defaulted special members (#157); unit.linux_defaulted_members checks the same
  # on Linux.
  add_test(NAME unit.darwin_defaulted_members
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/defaulted_members.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${YCXXC_NM} darwin)
  # The Darwin counterpart of unit.linux_archive (#842), checked against the system linker.
  add_test(NAME unit.darwin_archive
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_archive.py
            $<TARGET_FILE:ycxxc> ${CMAKE_AR} ${CMAKE_C_COMPILER})
  # libycxx's runtime in a default link, and -nostdlib++ without it (#842).
  add_test(NAME unit.darwin_runtime
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_runtime.py $<TARGET_FILE:ycxxc> ${YCXXC_NM})
  # The Mach-O counterpart of the linux_* virtual tests, over their fixtures (#650). Its peers
  # are Clang's, whose libc++ and RTTI conventions are the platform's C++ ABI.
  find_program(YCXXC_CLANGXX NAMES clang++ REQUIRED)
  add_test(NAME unit.darwin_virtual
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_virtual.py
            $<TARGET_FILE:ycxxc> ${YCXXC_CLANGXX} ${YCXXC_NM})
  # The Mach-O counterpart of unit.linux_namespace_visibility and linux_inline's weak providers,
  # checked against Clang's symbol tables.
  add_test(NAME unit.darwin_weak_visibility
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/darwin_weak_visibility.py
            $<TARGET_FILE:ycxxc> ${YCXXC_CLANGXX} ${YCXXC_NM})
  # Class template static data members defined outside the class, weak in each unit that uses
  # them and linked with Clang's (#256); unit.linux_static_member_definitions checks the same on Linux.
  add_test(NAME unit.darwin_static_member_definitions
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/static_member_definitions.py
            $<TARGET_FILE:ycxxc> ${YCXXC_CLANGXX} ${YCXXC_NM} darwin)
endif()
# PARITY: #647 for the Darwin counterpart of unit.linux_variadic_definitions; that of
# unit.linux_array_delete is tests/own/array-allocation-bounds (#649); the rest by design: they
# run x86-64 ELF executables, which only Linux can. unit.darwin_virtual runs the virtual tests' fixtures on Mach-O (#650).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$"
   AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME unit.policies_ownership_linux
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/policies_ownership.py
            $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/examples/affine ${ownership_include} --target=x86_64-linux-gnu)
  add_test(NAME unit.linux_compile
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_compile.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_READELF} ${CMAKE_AR}
            "${YCXXC_LIBYCXX_SOURCE_DIR}")
  # PARITY: by design: checks native x86-64 ELF linkage and symbols. Darwin runs tests/own.
  add_test(NAME unit.linux_deduced_callback
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_deduced_callback.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME unit.linux_array_delete
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_array_delete.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # The Darwin runs of the same sources are tests/own/class-allocation in the core suite.
  add_test(NAME unit.linux_class_new
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_class_new.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # The Darwin counterpart is unit.darwin_static_member_definitions (#256).
  add_test(NAME unit.linux_static_member_definitions
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/static_member_definitions.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_NM} linux)
  # The Darwin runs of the same sources are tests/own/classes/nested in the core suite (#306).
  add_test(NAME unit.linux_nested_classes
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/nested_classes.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} linux)
  # The Darwin runs of the same sources are tests/own/lambda-declarations in the core suite (#338).
  add_test(NAME unit.linux_lambda_declarations
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/lambda_declarations.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} linux)
  # The Darwin runs of the same sources are tests/own/classes/defaulted-special-members in the core
  # suite (#157).
  add_test(NAME unit.linux_defaulted_members
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/defaulted_members.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_NM} linux)
  if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
    add_test(NAME unit.linux_fixed_array_new
      COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_fixed_array_new.py
              $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  endif()
  add_test(NAME unit.linux_variadic_definitions
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_variadic_definitions.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} "${YCXXC_LIBYCXX_SOURCE_DIR}")
  add_test(NAME unit.linux_defaulted_copy
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_defaulted_copy.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.linux_stack_probe
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_stack_probe.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER})
  # PARITY: by design: checks ELF symbols and links with a native x86-64 peer.
  add_test(NAME unit.linux_single_linkage_const
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_single_linkage_const.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME unit.linux_nontrivial_result
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_nontrivial_result.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  # PARITY: by design: exchanges empty result objects with native System V AMD64 peers.
  add_test(NAME unit.linux_empty_record_transport
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_empty_record_transport.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.linux_scalar_sse
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_scalar_sse.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} "${YCXXC_LIBYCXX_SOURCE_DIR}")
  # PARITY: by design: x86-64 Linux's x87 long double (#645); Apple arm64's is binary64, which
  # tests/own/floating covers.
  add_test(NAME unit.linux_x87
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_x87.py $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  # PARITY: by design: exercises the System V AMD64 argument convention with native Linux peers.
  add_test(NAME unit.linux_sysv_reference_fields
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_sysv_reference_fields.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} "${YCXXC_LIBYCXX_SOURCE_DIR}")
  # PARITY: by design: exchanges System V AMD64 records with native Linux peers.
  add_test(NAME unit.linux_sysv_enum_fields
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_sysv_enum_fields.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  # PARITY: by design: own/int128 on x86-64 ELF, with native peers; the driver runs it on macOS.
  add_test(NAME unit.linux_int128
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_int128.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${PROJECT_SOURCE_DIR}/tests/own/int128)
  # PARITY: by design: links x86-64 ELF objects against the host Itanium C++ ABI runtime.
  add_test(NAME unit.linux_borrowed_typed_downcast
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_borrowed_typed_downcast.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME unit.linux_virtual_consumer
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_virtual_consumer.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: #294 for the Darwin borrowed cast-to-void counterpart.
  add_test(NAME unit.linux_dynamic_cast_void
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_dynamic_cast_void.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: links maker objects with native x86-64 ELF peers.
  add_test(NAME unit.linux_peer_root_default_construction
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_peer_root_default_construction.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: links a derived maker object with native x86-64 ELF peers.
  add_test(NAME unit.linux_peer_derived_default_construction
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_peer_derived_default_construction.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME unit.linux_owned_derived_vtable
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_owned_derived_vtable.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_LINKER})
  add_test(NAME unit.linux_function_addresses
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_function_addresses.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: runs the freestanding ELF counterparts of the own GNU atomic run tests,
  # which run on Darwin (#646 brings the own run suite to Linux).
  add_test(NAME unit.linux_gnu_atomics
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_gnu_atomics.py
            $<TARGET_FILE:ycxxc>
            ${PROJECT_SOURCE_DIR}/tests/own/builtins/gnu-atomics-word.run.cpp
            ${PROJECT_SOURCE_DIR}/tests/own/builtins/gnu-atomics-narrow.run.cpp
            ${PROJECT_SOURCE_DIR}/tests/own/builtins/gnu-atomics-doubleword.run.cpp)
  # PARITY: by design: checks x86-64 ELF symbols and links with the Linux host compiler.
  add_test(NAME unit.linux_builtin_acosf
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_builtin_acosf.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: runs the freestanding ELF counterpart of builtin-line.run.cpp.
  add_test(NAME unit.linux_builtin_line
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_builtin_line.py
            $<TARGET_FILE:ycxxc> ${PROJECT_SOURCE_DIR}/tests/own/builtins/builtin-line.run.cpp)
  # PARITY: by design: the own run test covers Darwin. This links its x86-64 ELF object
  # with the native Linux driver (#327).
  add_test(NAME unit.linux_source_location_descriptor
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_source_location_descriptor.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} "${YCXXC_LIBYCXX_SOURCE_DIR}"
            ${PROJECT_SOURCE_DIR}/tests/own/headers/source-location-descriptor.run.cpp)
  # PARITY: by design: links and runs x86-64 ELF objects with native peers.
  add_test(NAME unit.linux_virtual_member_final
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_virtual_member_final.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.tu_local_parameter_symbols
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tu_local_parameter_symbols.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} linux ${CMAKE_READELF})
  add_test(NAME unit.linux_executable
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_executable.py
            $<TARGET_FILE:ycxxc> ${CMAKE_READELF})
  # PARITY: by design: execute x86-64 Linux images and reap private daemon descendants.
  set(_c23_python python3 -B "${PROJECT_SOURCE_DIR}/tests/daemon/supervise.py" python3 -B)
  add_test(NAME unit.linux_c23_native
    COMMAND ${_c23_python} ${PROJECT_SOURCE_DIR}/tests/daemon/c23_native_activation.py
            $<TARGET_FILE:ycxxc> $<TARGET_FILE:unit_pipeline_c23_address_call>)
  add_test(NAME unit.linux_c23_peers
    COMMAND ${_c23_python} ${PROJECT_SOURCE_DIR}/tests/daemon/c23_native_peers.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_READELF})
  set_tests_properties(unit.linux_c23_native unit.linux_c23_peers PROPERTIES
    TIMEOUT_SIGNAL_NAME SIGTERM TIMEOUT_SIGNAL_GRACE_PERIOD 25)
  # Namespace-scope destruction and guards, hosted and freestanding (#400, #655). unit.aarch64_linux
  # runs its programs through the AArch64 startup; macOS takes both from libSystem and libc++abi.
  add_test(NAME unit.linux_exit_runtime
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_exit_runtime.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  # PARITY: by design: checks ELF visibility and runs the Linux x86-64 link. Its Mach-O counterpart
  # is unit.darwin_weak_visibility.
  add_test(NAME unit.linux_namespace_visibility
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_namespace_visibility.py
            $<TARGET_FILE:ycxxc> ${CMAKE_READELF} "${YCXXC_LIBYCXX_SOURCE_DIR}")
  add_test(NAME unit.linux_cleanup_free_unwind
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_cleanup_free_unwind.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF} ${CMAKE_OBJDUMP})
  add_test(NAME unit.linux_native_int_throw
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_native_int_throw.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: #648 tracks the Darwin native exception counterpart.
  add_test(NAME unit.linux_native_class_throw
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_native_class_throw.py
            --ycxx $<TARGET_FILE:ycxxc> --peer ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.linux_local_unwind
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_local_unwind.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_test(NAME unit.linux_union_constructor_unwind
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_union_constructor_unwind.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: links the ELF base and complete object entries with native peers.
  add_test(NAME unit.linux_base_object_variants
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_base_object_variants.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: the run suite runs the same tests on macOS; this links them with native
  # x86-64 ELF compilers and runtimes.
  add_test(NAME unit.linux_virtual_dispatch
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_virtual_dispatch.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: links virtual destructor entries with native x86-64 ELF peers.
  add_test(NAME unit.linux_root_virtual_destructor
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_root_virtual_destructor.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  add_executable(unit_linux_hosted_catch_all_object linux_hosted_catch_all_object.cpp)
  target_link_libraries(unit_linux_hosted_catch_all_object PRIVATE ycxxc_x86_64 ycxxc_obj)
  add_test(NAME unit.linux_hosted_catch_all_object
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_hosted_catch_all.py
            $<TARGET_FILE:unit_linux_hosted_catch_all_object> $<TARGET_FILE:ycxxc>
            ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: #648 for the Darwin typed-handler counterpart.
  add_test(NAME unit.linux_hosted_int_catch
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_hosted_int_catch.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.linux_namespace_lambda
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_namespace_lambda.py
            $<TARGET_FILE:ycxxc> ${CMAKE_READELF})
  add_test(NAME unit.linux_archive
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_archive.py
            $<TARGET_FILE:ycxxc> ${CMAKE_AR})
  # PARITY: by design: runs native Linux x86-64 executables and checks GNU ELF properties (#1367).
  add_test(NAME unit.linux_elf_gnu_property
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_elf_gnu_property.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_AR} ${CMAKE_READELF})
  add_test(NAME unit.linux_archive_output
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_archive_output.py
            $<TARGET_FILE:ycxxc> ${CMAKE_AR} ${CMAKE_NM} ${CMAKE_LINKER} ${CMAKE_C_COMPILER})
  # PARITY: by design: .hidden is the ELF spelling. Mach-O uses .private_extern.
  add_test(NAME unit.linux_constant_asm
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_constant_asm.py
            $<TARGET_FILE:ycxxc> ${CMAKE_READELF})
  add_test(NAME unit.linux_inline
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_inline.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF} ${CMAKE_AR}
            "${YCXXC_LIBYCXX_SOURCE_DIR}")
  # Vague linkage across objects (#1928, #2051); unit.darwin_vague_linkage is the Mach-O side.
  add_test(NAME unit.linux_vague_linkage
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_vague_linkage.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # Guarded dynamic initialization of those variables (#368); unit.darwin_inline_dynamic_init is
  # the Mach-O side.
  add_test(NAME unit.linux_inline_dynamic_init
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_inline_dynamic_init.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: checks ELF symbols and runs the x86-64 Linux executable.
  add_test(NAME unit.linux_immediate_functions
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_immediate_functions.py
            $<TARGET_FILE:ycxxc> ${CMAKE_READELF})
  # PARITY: by design: examines and links native x86-64 ELF objects.
  add_test(NAME unit.linux_immediate_template_link
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_immediate_template_link.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: checks x86-64 ELF symbol tables and runs the native link.
  add_test(NAME unit.linux_consteval_private_inline
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_consteval_private_inline.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: checks native x86-64 ELF symbols and uses the Linux host linker.
  # The same syntax fixtures and the scalar run fixture are in tests/own for Darwin.
  add_test(NAME unit.linux_if_consteval_template_closure
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_if_consteval_template_closure.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF}
            ${PROJECT_SOURCE_DIR}/tests/own/consteval/if-consteval-template-closure)
  add_test(NAME unit.linux_elf_comdat
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_elf_comdat.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_AR})
  # PARITY: by design: links and runs x86-64 ELF virtual calls with native peers.
  add_test(NAME unit.linux_pure_virtual_dispatch
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_pure_virtual_dispatch.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF})
  # PARITY: by design: checks x86-64 INT3 and Linux SIGTRAP delivery.
  add_test(NAME unit.linux_basic_asm
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_basic_asm.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_OBJDUMP})
  add_test(NAME unit.linux_std_mangling
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_std_mangling.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER} ${CMAKE_READELF}
            "${YCXXC_LIBYCXX_SOURCE_DIR}")
  add_test(NAME unit.linux_dynamic
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_dynamic.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_READELF})
  # The hosted glibc link with libycxx's runtime (#390); unit.darwin_runtime is its Mach-O peer.
  add_test(NAME unit.linux_hosted
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_hosted.py $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER}
            ${CMAKE_READELF})
  # PARITY: #393 for native Mach-O shared output; this test exercises ELF metadata and loading.
  add_test(NAME unit.linux_shared_output
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_shared_output.py
            $<TARGET_FILE:ycxxc> ${CMAKE_C_COMPILER} ${CMAKE_READELF})
  # PARITY: #294 for the Darwin borrowed typed downcast counterpart.
  add_test(NAME unit.linux_keyless_base_rtti
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/linux_keyless_base_rtti.py
            $<TARGET_FILE:ycxxc> ${CMAKE_CXX_COMPILER})
  add_test(NAME unit.linux_stdarg
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/linux_stdarg.py $<TARGET_FILE:ycxxc>)
  add_test(NAME unit.pipeline_elf_run
    COMMAND ${CMAKE_COMMAND} -DPIPELINE=$<TARGET_FILE:unit_pipeline_elf_executable>
            -P ${CMAKE_CURRENT_SOURCE_DIR}/elf_executable_run.cmake)
endif()

# AArch64 Linux executables (#1991), run natively on an arm64 Linux host and under qemu-aarch64 on
# another Linux host; with a GCC for the target they also link with its objects both ways. Hosted
# ones need libycxx's runtime for the target beside ycxx (an arm64 build makes it) and, under the
# emulator, a target root file system as YCXX_AARCH64_LINUX_SYSROOT.
# PARITY: by design: runs Linux executables, which macOS cannot; its build checks run everywhere.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
  set(aarch64_linux_args)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
      list(APPEND aarch64_linux_args --peer ${CMAKE_CXX_COMPILER})
    endif()
    set(aarch64_linux_runs TRUE)
  else()
    find_program(YCXX_QEMU_AARCH64 qemu-aarch64)
    find_program(YCXX_AARCH64_LINUX_GXX aarch64-linux-gnu-g++)
    set(aarch64_linux_runs FALSE)
    set(YCXX_AARCH64_LINUX_SYSROOT "" CACHE PATH "An aarch64 Linux root file system for hosted cross tests")
    if(YCXX_QEMU_AARCH64)
      list(APPEND aarch64_linux_args --emulator ${YCXX_QEMU_AARCH64})
      if(YCXX_AARCH64_LINUX_SYSROOT)
        list(APPEND aarch64_linux_args --sysroot ${YCXX_AARCH64_LINUX_SYSROOT})
      endif()
      set(aarch64_linux_runs TRUE)
      if(YCXX_AARCH64_LINUX_GXX)
        list(APPEND aarch64_linux_args --peer ${YCXX_AARCH64_LINUX_GXX})
      endif()
    endif()
  endif()
  if(aarch64_linux_runs)
    add_test(NAME unit.aarch64_linux
      COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/aarch64_linux.py $<TARGET_FILE:ycxxc>
              ${CMAKE_CURRENT_SOURCE_DIR}/aarch64_linux ${aarch64_linux_args})
    # Shared objects and dynamic links (#1991, #2022), with the same emulator, sysroot and peer.
    add_test(NAME unit.aarch64_linux_shared
      COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/aarch64_linux_shared.py $<TARGET_FILE:ycxxc>
              ${CMAKE_CURRENT_SOURCE_DIR}/aarch64_linux_shared ${CMAKE_READELF} ${aarch64_linux_args})
  endif()
endif()

# WebAssembly freestanding execution and bidirectional Clang 23 ABI oracle tests (wasm32 & wasm64).
find_program(YCXX_WASM_VALIDATE wasm-validate)
find_program(YCXX_WASM_LD wasm-ld)
find_program(YCXX_WASMTIME wasmtime)
find_program(YCXX_WASM_CLANGXX NAMES clang++-23 clang++)
find_program(YCXX_WASM_AR NAMES ar llvm-ar-23 llvm-ar)
if(YCXX_WASM_VALIDATE AND YCXX_WASMTIME AND YCXX_WASM_AR)
  set(_wasm_fs_ld_args)
  if(YCXX_WASM_LD)
    set(_wasm_fs_ld_args --wasm-ld ${YCXX_WASM_LD})
  endif()
  add_test(NAME unit.wasm_freestanding
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/wasm_freestanding.py
            --ycxx $<TARGET_FILE:ycxxc> --ar ${YCXX_WASM_AR}
            --wasm-validate ${YCXX_WASM_VALIDATE} --wasmtime ${YCXX_WASMTIME}
            ${_wasm_fs_ld_args})
  set_tests_properties(unit.wasm_freestanding PROPERTIES LABELS "unit;area:pipeline")
endif()
set(_wasm_pipe_clang_ok FALSE)
if(YCXX_WASM_CLANGXX)
  execute_process(
    COMMAND ${YCXX_WASM_CLANGXX} --target=wasm64-unknown-unknown -dM -E -x c++ /dev/null
    RESULT_VARIABLE _wasm_pipe_clang_rc
    OUTPUT_QUIET ERROR_QUIET)
  if(_wasm_pipe_clang_rc EQUAL 0)
    set(_wasm_pipe_clang_ok TRUE)
  endif()
endif()
if(YCXX_WASM_VALIDATE AND YCXX_WASM_LD AND YCXX_WASMTIME AND _wasm_pipe_clang_ok AND YCXX_WASM_AR)
  add_test(NAME unit.wasm_clang_abi_oracle
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/wasm_clang_oracle.py
            $<TARGET_FILE:ycxxc> ${YCXX_WASM_CLANGXX}
            ${YCXX_WASM_VALIDATE} ${YCXX_WASM_LD}
            ${YCXX_WASMTIME} ${YCXX_WASM_AR})
  set_tests_properties(unit.wasm_clang_abi_oracle PROPERTIES LABELS "unit;area:pipeline")
endif()

# Hosted WebAssembly WASI integration tests (wasm32-wasip1 & wasm64-wasip1).
set(YCXX_WASI_SYSROOT "" CACHE PATH "Optional path to WASI sysroot for hosted WebAssembly tests")
set(YCXX_WASI_BUILTINS "" CACHE FILEPATH "Optional path to libclang_rt.builtins.a for hosted WebAssembly tests")
set(YCXX_WASI_LIBYCXX_WASM32 "" CACHE PATH "Optional path to wasm32-wasip1 libycxx build directory")
set(YCXX_WASI_LIBYCXX_WASM64 "" CACHE PATH "Optional path to wasm64-wasip1 libycxx build directory")
set(YCXX_WASI_LIBYCXX_SOURCE "" CACHE PATH "Optional path to libycxx source directory for hosted WASI headers")
if(YCXX_WASM_VALIDATE AND YCXX_WASMTIME)
  if(YCXX_WASI_SYSROOT)
    set(_wasi_sysroot "${YCXX_WASI_SYSROOT}")
  else()
    set(_wasi_sysroot "${PROJECT_SOURCE_DIR}/../.cache/wasi-sdk/wasi-sysroot-34.0")
  endif()
  if(YCXX_WASI_BUILTINS)
    set(_wasi_builtins "${YCXX_WASI_BUILTINS}")
  elseif(YCXXC_WASM32_BUILTINS)
    set(_wasi_builtins "${YCXXC_WASM32_BUILTINS}")
  else()
    set(_wasi_builtins "${_wasi_sysroot}/../libclang_rt-34.0/wasm32-unknown-wasip1/libclang_rt.builtins.a")
  endif()
  set(_wasi_lib32 "${YCXX_WASI_LIBYCXX_WASM32}")
  if(NOT _wasi_lib32 AND YCXXC_WASM32_WASIP1_RUNTIME_DIR)
    set(_wasi_lib32 "${YCXXC_WASM32_WASIP1_RUNTIME_DIR}")
  endif()
  set(_wasi_lib64 "${YCXX_WASI_LIBYCXX_WASM64}")
  if(NOT _wasi_lib64 AND YCXXC_WASM64_WASIP1_RUNTIME_DIR)
    set(_wasi_lib64 "${YCXXC_WASM64_WASIP1_RUNTIME_DIR}")
  endif()
  set(_wasi_src "${YCXX_WASI_LIBYCXX_SOURCE}")
  if(NOT _wasi_src AND YCXXC_WASM_LIBYCXX_INCLUDE_DIR)
    set(_wasi_src "${YCXXC_WASM_LIBYCXX_INCLUDE_DIR}")
  endif()
  add_test(NAME unit.wasm_wasi_hosted
    COMMAND python3 -B ${CMAKE_CURRENT_SOURCE_DIR}/wasm_wasi_hosted.py
            --ycxx $<TARGET_FILE:ycxxc>
            --wasm-validate ${YCXX_WASM_VALIDATE}
            --wasmtime ${YCXX_WASMTIME}
            --wasi-sysroot "${_wasi_sysroot}"
            --wasi-builtins "${_wasi_builtins}"
            --libycxx-wasm32 "${_wasi_lib32}"
            --libycxx-wasm64 "${_wasi_lib64}"
            --libycxx-source "${_wasi_src}")
  set_tests_properties(unit.wasm_wasi_hosted PROPERTIES LABELS "unit;area:pipeline")
endif()
