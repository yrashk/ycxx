# External oracle verification for ycxx.target.wasm (wasm32 & wasm64):
# - Emits relocatable .o and link::wasm .wasm modules via unit_wasm --emit-oracle.
# - Validates every .o directly with wasm-validate (NO --enable-memory64 on wasm32; WITH it on wasm64).
# - Links every .o / multi-object COMDAT group with wasm-ld [-mwasm64].
# - Validates BOTH link::wasm .wasm AND wasm-ld .wasm with wasm-validate.
# - Executes BOTH link::wasm .wasm AND wasm-ld .wasm in wasmtime and asserts exact outputs & traps.

set(TMP_DIR "${WORK_DIR}/wasm_codegen_oracle_tmp")
file(REMOVE_RECURSE "${TMP_DIR}")
file(MAKE_DIRECTORY "${TMP_DIR}")

function(cleanup_and_fail msg)
  file(REMOVE_RECURSE "${TMP_DIR}")
  message(FATAL_ERROR "${msg}")
endfunction()

function(run_checked desc)
  execute_process(
    COMMAND ${ARGN}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(NOT rc EQUAL 0)
    cleanup_and_fail("${desc} failed (rc=${rc}):\nstdout: ${out}\nstderr: ${err}")
  endif()
endfunction()

function(validate_wasm arch path)
  if(arch STREQUAL "w64")
    run_checked("wasm-validate (wasm64) ${path}" "${WASM_VALIDATE}" --enable-memory64 "${path}")
  else()
    # NEVER pass --enable-memory64 on wasm32 so accidental 64-bit encodings are caught.
    run_checked("wasm-validate (wasm32) ${path}" "${WASM_VALIDATE}" "${path}")
  endif()
endfunction()

function(expect_invoke arch wasm_file fn expected)
  set(wt_args)
  if(arch STREQUAL "w64")
    list(APPEND wt_args -W memory64=y)
  endif()
  execute_process(
    COMMAND "${WASMTIME}" ${wt_args} --invoke "${fn}" "${wasm_file}" ${ARGN}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(NOT rc EQUAL 0)
    cleanup_and_fail("wasmtime ${arch} ${wasm_file} --invoke ${fn} failed (rc=${rc}):\nstderr: ${err}")
  endif()
  string(STRIP "${out}" got)
  if(NOT got STREQUAL "${expected}")
    cleanup_and_fail("wasmtime ${arch} ${wasm_file} --invoke ${fn} (${ARGN}): expected '${expected}', got '${got}'")
  endif()
endfunction()

function(expect_trap arch wasm_file fn)
  set(wt_args)
  if(arch STREQUAL "w64")
    list(APPEND wt_args -W memory64=y)
  endif()
  execute_process(
    COMMAND "${WASMTIME}" ${wt_args} --invoke "${fn}" "${wasm_file}" ${ARGN}
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(rc EQUAL 0)
    cleanup_and_fail("wasmtime ${arch} ${wasm_file} --invoke ${fn} expected trap, but succeeded with '${out}'")
  endif()
  if(NOT err MATCHES "unreachable|wasm trap")
    cleanup_and_fail("wasmtime ${arch} ${wasm_file} --invoke ${fn} expected unreachable/wasm trap stderr, got:\n${err}")
  endif()
endfunction()

# Emit all .o and link::wasm .wasm test artifacts.
run_checked("unit_wasm --emit-oracle" "${DRIVER}" --emit-oracle "${TMP_DIR}")

foreach(arch IN ITEMS w32 w64)
  set(ld_arch_flags)
  if(arch STREQUAL "w64")
    list(APPEND ld_arch_flags -mwasm64)
  endif()

  # 1. Validate every emitted relocatable .o directly!
  validate_wasm("${arch}" "${TMP_DIR}/${arch}_core.o")
  validate_wasm("${arch}" "${TMP_DIR}/${arch}_comdat_a.o")
  validate_wasm("${arch}" "${TMP_DIR}/${arch}_comdat_b.o")
  validate_wasm("${arch}" "${TMP_DIR}/${arch}_noalloc.o")

  # 2. Link with wasm-ld.
  run_checked("wasm-ld ${arch} core" "${WASM_LD}" ${ld_arch_flags}
    --no-entry --export=aliased_fn
    "${TMP_DIR}/${arch}_core.o"
    -o "${TMP_DIR}/${arch}_core.lld.wasm")

  run_checked("wasm-ld ${arch} comdat" "${WASM_LD}" ${ld_arch_flags}
    --no-entry
    "${TMP_DIR}/${arch}_comdat_a.o" "${TMP_DIR}/${arch}_comdat_b.o"
    -o "${TMP_DIR}/${arch}_comdat.lld.wasm")

  run_checked("wasm-ld ${arch} noalloc" "${WASM_LD}" ${ld_arch_flags}
    --no-entry
    "${TMP_DIR}/${arch}_noalloc.o"
    -o "${TMP_DIR}/${arch}_noalloc.lld.wasm")

  # 3. Validate BOTH native link::wasm AND wasm-ld outputs, then run EVERY check in wasmtime!
  foreach(linker IN ITEMS native lld)
    set(core_wasm "${TMP_DIR}/${arch}_core.${linker}.wasm")
    set(comdat_wasm "${TMP_DIR}/${arch}_comdat.${linker}.wasm")
    set(noalloc_wasm "${TMP_DIR}/${arch}_noalloc.${linker}.wasm")

    validate_wasm("${arch}" "${core_wasm}")
    validate_wasm("${arch}" "${comdat_wasm}")
    validate_wasm("${arch}" "${noalloc_wasm}")

    # Integer arith (i32 & i64)
    # arith_i32(10, 4): v_add=14, v_sub=6, v_mul=42, v_neg=-6, v_sdiv=-3, v_srem=0,
    # v_udiv=5, v_urem=1, v_shl=16, v_lshr=8, v_ashr=-3, v_and=0, v_or=8, v_xor=-11,
    # v_clz=28, v_ctz=2, sel1=-3, sel2=5 -> (-11) + 28 + 2 + (-3) + 5 = 21.
    expect_invoke("${arch}" "${core_wasm}" arith_i32 "21" 10 4)
    # arith_i64(16, 4): clz(16)=59, ctz(4)=2, v_sum=61, v_sub=12, cmp=1 -> 12 + 61 = 73.
    expect_invoke("${arch}" "${core_wasm}" arith_i64 "73" 16 4)

    # Narrow Strategy A (signed -12 arrives as -12, unsigned 240, signed -100)
    expect_invoke("${arch}" "${core_wasm}" narrow_ops "65890" -12 240 -100)

    # Op::umulh exact 64x64->hi64
    expect_invoke("${arch}" "${core_wasm}" test_umulh "-2" -1 -1)
    expect_invoke("${arch}" "${core_wasm}" test_umulh "1" -9223372036854775808 2)
    # 0x123456789ABCDEF0 * 0xFEDCBA9876543210 -> hi64 = 0x121FA00AD77D7422 (1305938385386173474)
    expect_invoke("${arch}" "${core_wasm}" test_umulh "1305938385386173474" 1311768467463790320 -81985529216486896)

    # Floating point, sitofp, bitcast (f32<->i32, f64<->i64), NaN bit preservation, saturating fptosi/fptoui (+inf & NaN)
    expect_invoke("${arch}" "${core_wasm}" test_fp "87")

    # Structured CFG: diamond, nested loop + early exit, cyclic swap, same-target cond_br, irreducible!
    expect_invoke("${arch}" "${core_wasm}" cfg_diamond "15" 5)
    expect_invoke("${arch}" "${core_wasm}" cfg_diamond "25" -5)
    # cfg_nested_loop(10): i=0:0, i=1:1, i=2:6, i=3:18, i=4:40, i=5:75, i=6:126 >= 100 -> breaks at 126
    expect_invoke("${arch}" "${core_wasm}" cfg_nested_loop "126" 10)
    # cfg_cyclic_swap: 5 swaps of (12, 34) -> (34, 12) -> 3412; 4 swaps -> (12, 34) -> 1234
    expect_invoke("${arch}" "${core_wasm}" cfg_cyclic_swap "3412" 5 12 34)
    expect_invoke("${arch}" "${core_wasm}" cfg_cyclic_swap "1234" 4 12 34)
    # cfg_same_target: cond != 0 -> 107; cond == 0 -> 207
    expect_invoke("${arch}" "${core_wasm}" cfg_same_target "107" 1)
    expect_invoke("${arch}" "${core_wasm}" cfg_same_target "207" 0)
    # cfg_irreducible: entry_flag=1, n=5 -> 32; entry_flag=0, n=5 -> 23
    expect_invoke("${arch}" "${core_wasm}" cfg_irreducible "32" 1 5)
    expect_invoke("${arch}" "${core_wasm}" cfg_irreducible "23" 0 5)
    # cfg_merge_loop_header (merge + loop header + inner diamond inside_merge):
    # flag=1, n=5 -> 100 + 10+3+10+3+10 = 136; flag=0, n=4 -> 200 + 10+3+10+3 = 226
    expect_invoke("${arch}" "${core_wasm}" cfg_merge_loop_header "136" 1 5)
    expect_invoke("${arch}" "${core_wasm}" cfg_merge_loop_header "226" 0 4)
    # cfg_trap_nonvoid: MUST trap!
    expect_trap("${arch}" "${core_wasm}" cfg_trap_nonvoid)

    # Shadow stack: alignas(64), nested calls, early returns
    expect_invoke("${arch}" "${core_wasm}" stack_align64 "1120" 5)

    # Call-site narrow sext mask: -7 -> 249 * 1000 + (-7) = 248993
    expect_invoke("${arch}" "${core_wasm}" call_sext_check "248993" -7)

    # Indirect calls (Op::symbol func addr + static data function pointer)
    expect_invoke("${arch}" "${core_wasm}" indirect_dispatch "107" 0 7)
    expect_invoke("${arch}" "${core_wasm}" indirect_dispatch "207" 1 7)

    # Static data, cstring, non-zero data reloc addend, zero-init .bss
    expect_invoke("${arch}" "${core_wasm}" data_and_bss "112")

    # Single-threaded atomics (load/store/all 6 RMW/cmpxchg success & fail non-store/fence across i8..i64)
    expect_invoke("${arch}" "${core_wasm}" run_atomics "4925")

    # WASM_INIT_FUNCS priority ordering: 101 -> 200 -> 65535 -> 123
    expect_invoke("${arch}" "${core_wasm}" run_ctors_check "123")

    # Custom export_name & alias forwarding wrapper: 10 * 3 + 5 = 35
    expect_invoke("${arch}" "${core_wasm}" custom_export_fn "35" 10)
    expect_invoke("${arch}" "${core_wasm}" aliased_fn "35" 10)

    # Intra-TU calls & address-of (Op::symbol + DataReloc) to global alias/export_name,
    # local alias (C1/C2), and data export_name: x=2 -> 4*(11) + 3*(502) + 33 + 33 = 1616
    expect_invoke("${arch}" "${core_wasm}" call_own_aliases "1616" 2)

    # Local binding with export_name == name AND export_name != name (must BOTH export on wasm-ld & link::wasm!)
    expect_invoke("${arch}" "${core_wasm}" loc_export_same "77")
    expect_invoke("${arch}" "${core_wasm}" loc_export_diff_pub "88")

    # Multi-object COMDAT dedup: (10 + 30) + (20 + 30) = 90
    expect_invoke("${arch}" "${comdat_wasm}" comdat_main "90")

    # Pure 0-alloca module: 19 + 23 = 42
    expect_invoke("${arch}" "${noalloc_wasm}" add_pure "42" 19 23)
  endforeach()
endforeach()

file(REMOVE_RECURSE "${TMP_DIR}")
