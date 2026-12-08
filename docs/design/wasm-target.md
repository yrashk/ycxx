# WebAssembly targets

[#2548](https://github.com/yrashk/ycxx/issues/2548) adds WebAssembly (`wasm32` and `wasm64`)
targets for both freestanding compilation and hosted WASI Preview 1 execution, paired with the
matching standard library and runtime work in
[yrashk/libycxx#175](https://github.com/yrashk/libycxx/issues/175).
Slice 1 ([#2549](https://github.com/yrashk/ycxx/issues/2549)) establishes this design and adds
front-end support (`-fsyntax-only`, `-E`, and driver target queries); slices 2 through 4 deliver
the relocatable object format and native static linker, the L2 pointer-width generalization and
structured-CFG backend, and hosted WASI runtime integration.

## 1. Targets and triples

Four canonical targets are defined in `src/ast/target.cppm`, covering 32-bit ILP32 and 64-bit
LP64 (Memory64) WebAssembly in freestanding and hosted WASI Preview 1 configurations:

| Target constant | Canonical triple | Aliases | Data model | OS | Multiarch |
|---|---|---|---|---|---|
| `wasm32_unknown` | `wasm32-unknown-unknown` | `wasm32` | ILP32 | `none` | *(empty)* |
| `wasm32_wasip1` | `wasm32-wasip1` | `wasm32-wasi`, `wasm32-unknown-wasip1`, `wasm32-unknown-wasi` | ILP32 | `wasi` | `wasm32-wasip1` |
| `wasm64_unknown` | `wasm64-unknown-unknown` | `wasm64` | LP64 (Memory64) | `none` | *(empty)* |
| `wasm64_wasip1` | `wasm64-wasip1` | `wasm64-wasi`, `wasm64-unknown-wasip1`, `wasm64-unknown-wasi` | LP64 (Memory64) | `wasi` | `wasm64-wasip1` |

Common front-end properties across all four targets:

- `Architecture::wasm32` or `Architecture::wasm64`, `OperatingSystem::none` or
  `OperatingSystem::wasi`, and `ObjectFormat::wasm`.
- `VaList::void_pointer` (`__builtin_va_list` is `void*`).
- `CallTriviality::itanium`, `apple_calls = false`, `always_pic = false`,
  `little_endian_unsigned_integers = true`, `unnamed_bit_field_alignment = false`.
- `default_new_alignment = 16`, `threads = false`, `no_math_errno = true`.
- `native_operations` includes `source_location_descriptor | gnu_atomic8 | gnu_atomic16 | gnu_atomic32 | gnu_atomic64`
  (single-threaded WebAssembly atomics are always lock-free and lower to ordinary loads, stores,
  and read-modify-write operations).
- `code_generation = true`: `-fsyntax-only`, `-E`, `-c`, freestanding `-nostdlib` links, and hosted
  WASI links work across all four targets.

Each target owns a dedicated `sema::World` in `src/pipeline/session.cppm`, indexed in
`Universe` (`src/pipeline/back.cppm`) via `WorldId` so syntax checking, preprocessing, daemon
caching, and `-fcheck-policies` (`src/pipeline/policies.cppm`) keep all seven targets strictly
isolated.

## 2. Predefined macros and include search

Predefined macros in `src/pp/predefined.cppm` match Clang 23's C++26 WebAssembly definitions and
are checked differentially by `tests/own/pp/predefined-target-wasm*.pp.cpp`:

- **Architecture and data model:** `__wasm` and `__wasm__` (`1`) on all four targets; `__wasm32`,
  `__wasm32__`, `_ILP32`, and `__ILP32__` (`1`) on `wasm32`; `__wasm64`, `__wasm64__`, `_LP64`,
  and `__LP64__` (`1`) on `wasm64`.
- **Operating system and environment:** `__wasi__` and `__wasip1__` (`1`) on WASI targets;
  `_GNU_SOURCE` (`1`) and `__NO_MATH_ERRNO__` (`1`) on all four WebAssembly targets; empty
  `__USER_LABEL_PREFIX__`; no `__ELF__`, `__linux__`, `__APPLE__`, or `__STDCPP_THREADS__`.
- **Default WebAssembly target feature macros:** `__wasm_bulk_memory__`,
  `__wasm_bulk_memory_opt__`, `__wasm_multivalue__`, `__wasm_mutable_globals__`,
  `__wasm_nontrapping_fptoint__`, `__wasm_reference_types__`, and `__wasm_sign_ext__` (all `1`).
- **Allocation and atomics:** `__BIGGEST_ALIGNMENT__` is `16`,
  `__STDCPP_DEFAULT_NEW_ALIGNMENT__` is `16UL` (from `Target::default_new_alignment`, avoiding
  `2 * pointer_size` yielding `8UL` on `wasm32`), `__ATOMIC_*` (`0..5`), and all eleven
  `__GCC_ATOMIC_*_LOCK_FREE` macros are `2`.
- **Extended floating-point macros:** `_Float16` and `__bf16` are absent from the WebAssembly
  layout so all `__FLT16_*__` macros remain undefined. `__FLOAT128__` is omitted until `ycxx`
  adds a `__float128` keyword (DECISIONS §1.5). `__cpp_exceptions` is omitted until WebAssembly
  exception handling is implemented.

Include directory resolution (`src/pp/system.cppm.in`):

- WebAssembly targets share `resources/linux/include` followed by `resources/common/include`,
  providing `stddef.h` (with 32-byte, 16-byte-aligned `max_align_t`), `stdarg.h`, `float.h`, and
  `limits.h`.
- When `--sysroot=DIR` is supplied, WASI targets search `DIR/include/<multiarch>` (when
  `multiarch` is non-empty) followed by `DIR/include`, and freestanding targets search
  `DIR/include`. Host `/usr/include` is never added for WebAssembly targets.

## 3. ABI and data layout

### Fundamental types and records

| Type | `wasm32` size / align | `wasm64` size / align | Notes |
|---|---|---|---|
| `bool`, `char`, `signed`/`unsigned char`, `char8_t` | 1 / 1 | 1 / 1 | `char` is signed |
| `short`, `unsigned short`, `char16_t` | 2 / 2 | 2 / 2 | |
| `int`, `unsigned int`, `wchar_t`, `char32_t`, `wint_t` | 4 / 4 | 4 / 4 | `wchar_t` and `wint_t` are signed `int` |
| `long`, `unsigned long`, `T*`, `nullptr_t` | 4 / 4 | 8 / 8 | ILP32 vs LP64; `size_t` = `unsigned long`, `ptrdiff_t` = `intptr_t` = `sig_atomic_t` = `long` |
| `long long`, `unsigned long long` | 8 / 8 | 8 / 8 | `int64_t` and `intmax_t` are `long long` on both `wasm32` and `wasm64` |
| `__int128`, `unsigned __int128` | 16 / 16 | 16 / 16 | |
| `float` / `double` | 4 / 4, 8 / 8 | 4 / 4, 8 / 8 | IEEE-754 binary32 / binary64 |
| `long double` | 16 / 16 | 16 / 16 | IEEE-754 binary128 |
| `_BitInt(65..128)` *(not yet in ycxx)* | 16 / 8 | 16 / 8 | Alignment is 8, distinct from `__int128`'s 16 (`__BITINT_MAXWIDTH__ = 128`) |
| `_Float16`, `__bf16` | unsupported | unsupported | Absent from target layout |
| `va_list` (`__builtin_va_list`) | 4 / 4 | 8 / 8 | Exact type `void*`; `va_arg` accepts binary128 `long double` |
| `max_align_t` | 32 / 16 | 32 / 16 | Provided by `resources/linux/include/stddef.h` |
| Data member pointer `T C::*` | 4 / 4 | 8 / 8 | Null value `-1` |
| Member function pointer `R (C::*)(...)` | 8 / 4 | 16 / 8 | `{ ptr_or_voff, adj }` |

Bit-field rules follow Clang 23's observed behavior on WebAssembly: plain `int` and `char`
bit-fields are signed, unnamed bit-fields do not raise record alignment, and in Clang
compatibility mode `over_width_bit_field_alignment` skips `unsigned __int128` (capping at
8-byte alignment).

### Calling convention and Itanium-like C++ ABI (Slice 3)

Let `P` be `i32` on `wasm32` and `i64` on `wasm64`.

- **Basic C ABI:** Scalar integers, floats, and pointers pass and return directly (`i32`/`i64`/
  `f32`/`f64`, with sub-32-bit integers sign- or zero-extended to `i32`). Empty structs and
  unions are ignored (zero parameters / zero results). Trivially copyable, naturally aligned
  singleton aggregates (including single-element arrays, single-field unions, EBO empty bases,
  `[[no_unique_address]]` empty members, and single-field bit-fields) unwrap recursively to their
  sole scalar. Over-aligned singletons, multi-field aggregates, non-overlapping empty members,
  `_Complex`, and non-trivially-copyable classes pass indirectly by pointer `P` and return via a
  prepended hidden `sret` pointer `P -> ()`. `__int128` and binary128 `long double` pass directly
  as `(i64, i64)` (low, high) and return indirectly via prepended `sret` `P -> ()`. Variadic
  functions receive a trailing `P` pointer to a caller-allocated argument buffer laid out in
  order at natural alignment.
- **Itanium-like C++ ABI:** Member function pointers store the virtual discriminator in `adj & 1`
  and the `this` adjustment in `adj >> 1` (because indirect function table indices are not
  even-aligned); non-virtual `ptr` is a non-zero table index and virtual `ptr` is a vtable byte
  offset. Constructors (`C1`/`C2`) and destructors (`D1`/`D2`) return `this` (`P`). Zero-argument
  `int main()` defines `__original_main: () -> i32`, alias `__main_void: () -> i32`, and a 2-arg
  forwarding thunk `main: (i32, P) -> i32` matching Clang 23, while `int main(int, char**)` defines
  `__main_argc_argv: (i32, P) -> i32`. Single-threaded static local initialization uses inline byte
  guards without calling `__cxa_guard_*`.

## 4. Relocatable object format and archive support (Slice 2)

`src/obj/wasm.cppm` (and its implementation units) will read and write standard WebAssembly 3.0
relocatable `.o` modules (`memory64` and `table64` limits `0x04`/`0x05` on `wasm64`), attached to
`obj::object` alongside `obj::target::{wasm32, wasm64}`:

- **Imports:** `env.__linear_memory`, mutable `env.__stack_pointer` (`i32` or `i64`), optional
  `env.__indirect_function_table` (`table32` on `wasm32`, `table64` on `wasm64`), and external
  functions, globals, and tags.
- **`linking` custom section (version 2):** Emitted after the Data section with subsections
  `WASM_SEGMENT_INFO` (5), `WASM_SYMBOL_TABLE` (8), `WASM_INIT_FUNCS` (6, after the symbol table
  and referencing symbol indices), `WASM_COMDAT_INFO` (7), and `WASM_TARGET_ARCH` (9).
- **Relocations:** `reloc.CODE` and `reloc.DATA` custom sections supporting WebAssembly Tool
  Conventions relocation IDs `0..26`. Every relocatable LEB128/SLEB128 immediate is maximally
  padded (5 bytes for 32-bit, 10 bytes for 64-bit).
- **Feature metadata:** `target_features` custom section encoding used (`+`, `0x2B`) and
  disallowed (`-`, `0x2D`) features.
- **Archives:** `src/obj/archive.cppm` will detect `\0asm` members and index their defined
  non-local symbols in deterministic GNU `ar` archives, interoperating with `llvm-ar` and
  `wasm-ld`.

## 5. Native static linker (Slice 2)

`src/link/wasm.cppm` will statically link WebAssembly relocatable `.o` objects and GNU `.a`
archives into standalone `.wasm` executables for both `wasm32` and `wasm64`:

- **Symbol and COMDAT resolution:** Standard strong/weak/local/common rules, COMDAT group
  deduplication, and on-demand archive member extraction.
- **Memory layout:** `--stack-first` by default with a 64 KiB, 16-byte-aligned shadow stack
  (`0 < __stack_low < __stack_high <= __global_base <= __data_end <= __heap_base`), synthesizing
  `__stack_pointer`, `__stack_low`, `__stack_high`, `__global_base`, `__data_end`, `__heap_base`,
  and `__dso_handle`.
- **Indirect call table and constructors:** Synthesized `__indirect_function_table` starting at
  `--table-base=1` (`table32` for `wasm32`, `table64` for `wasm64`, leaving slot 0 trapping on
  null calls) and synthesized `__wasm_call_ctors` invoking `WASM_INIT_FUNCS` in ascending
  priority order.
- **Interoperability:** Objects emitted by `ycxx` link with Clang 23 objects under `wasm-ld`,
  and Clang 23 objects and archives link with `ycxx` objects under `ycxx`'s native static linker
  on both `wasm32` and `wasm64`.

## 6. L2 pointer-width generalization and backend (Slice 3)

Existing native targets are all LP64, so `src/ir/l2.cppm`, `src/ir/lower.cppm`,
`src/ir/legalize.cppm`, `src/irgen/gen.cppm`, and `src/pipeline/back.cppm` currently assume
8-byte pointers in several places. Slice 3 parameterizes `l2::Function::pointer_bytes` (`4` or
`8`, with `ptr_int(f)` selecting `i32` or `i64`), updates L2 verification, serialization,
legalization, RTTI/vtable/init-function emission, and adds `src/target/wasm/` implementing:

- Structured control-flow reconstruction (`block`, `loop`, `if`/`else`, `br`, `br_if`,
  `br_table`) from L2 CFGs.
- Virtual-register-to-Wasm-local allocation and 16-byte-aligned shadow-stack frame management via
  `env.__stack_pointer`.
- Instruction lowering covering core, sign-extension, saturating-truncation, bulk-memory,
  `memory64`/`table64`, single-threaded atomic, and legalized 128-bit operations.
- Enabling `code_generation = true` for `-c` and freestanding `-nostdlib` links on
  `wasm32-unknown-unknown` and `wasm64-unknown-unknown`, validated with `wasm-validate` and
  executed under `wasmtime`.

## 7. Hosted WASI runtime and libycxx integration (Slice 4, #2816)

Hosted WASI linking builds on [yrashk/libycxx#175](https://github.com/yrashk/libycxx/issues/175),
`src/pipeline/runtime.cppm.in` (`wasi_runtime`), `src/pipeline/executable.cppm`
(`wasm64_reactor_startup`), and `src/client/compile.cppm`:

- **Staged runtime layout:** `lib/ycxx/<triple>/` beside `bin/ycxx` (or directories supplied via
  `-L` / explicit `libycxx.a` operands) holds `libycxx.a`, `libycxx-abi.a`, `link-options`
  (`-Wl,-u,__ycxx_allocation_table_anchor`), optional `include/` and `generated/include/`, and
  (for `wasm64-wasip1`) `libycxx-wasi-crt.a`. Host Linux `generated/include/` is never added on
  WebAssembly targets, and external `-isystem` `libycxx` roots suppress duplicate default includes.
- **`wasm32-wasip1`:** Links WASI sysroot startup (`crt1-command.o` or `crt1-reactor.o` under
  `-mexec-model=reactor`), `libycxx.a` / `libycxx-abi.a` (`YCXX_PAL=wasi`, `YCXX_EXCEPTIONS=OFF`),
  `libc-printscan-long-double.a`, `libm.a`, `libc.a`, and `libclang_rt.builtins.a`. Supports
  `--sysroot`, `-nostdlib++`, `-nostartfiles`, `-nodefaultlibs`, and `-nostdlib`.
- **`wasm64-wasip1`:** Links `libycxx`'s raw `wasi_snapshot_preview1` no-`clib` hosted layers
  (`libycxx.a`, `libycxx-abi.a`, `libycxx-wasi-crt.a`) without requiring a C sysroot. Under
  `-mexec-model=reactor`, `pipeline::wasm64_reactor_startup()` synthesizes a guarded `_initialize`
  entry invoking `__wasm_call_ctors` once and omitting `_start`.
- **Test execution:** `tools/test` normalizes `--emulator wasmtime` (adding `--dir=.`,
  `-W memory64=y` on `wasm64-wasip1`, and `--` unless overridden), gates `run` off on freestanding
  targets, and supports `REQUIRES: wasm` and `REQUIRES: wasi`.

## 8. Deferred follow-ups

The following capabilities are explicitly out of scope for Slices 1–4 and will be tracked as
follow-ups once the four slices land:

- WebAssembly exception handling (`try_table`, `throw`, tags, and `__cpp_exceptions`).
- Multithreaded WebAssembly (`-matomics`, shared memories, TLS segments, and `__STDCPP_THREADS__`).
- SIMD128 vector code generation (`v128`).
- Position-independent WebAssembly modules and dynamic linking (`PIC`, `__memory_base`,
  `__table_base`, and `dylink.0`).
