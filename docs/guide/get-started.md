# Compile and run programs

This guide covers compiling and running programs with `ycxx cxx` on arm64 macOS and x86-64 Linux,
the language and runtime switches, and the driver options.

To build ycxx itself, see [Building ycxx](../BUILDING.md).

## Build ycxx and run a program

```sh
tools/build
build/bin/ycxx cxx hello.cpp -o hello && ./hello
```

### Release builds

`tools/build` builds ycxx in Debug. A Release build
(`YCXX_BUILD_TYPE=Release YCXX_BUILD_DIR=build-release tools/build`,
[docs/BUILDING.md](../BUILDING.md#release-builds)) builds and passes its tests on both hosts.

A Release build compiles a 40,000-statement function in 0.4 s instead of Debug's 5.3 s on an
M-series Mac ([#726](https://github.com/yrashk/ycxx/issues/726)).

### Which ycxx this is

`ycxx --version` names the version, and for a build of any commit other than the tagged release,
its git revision and commit date: `ycxx 0.0.1 (git 0d09d4813, 2026-12-05)`. `-dirty` marks
uncommitted changes to tracked files
([#2455](https://github.com/yrashk/ycxx/issues/2455)).

## Compile and run programs on macOS

`ycxx cxx a.cpp -o a` builds an executable with ycxx's own front end, IR, AArch64 code generator
and Mach-O linker on arm64 macOS, where `arm64-apple-darwin` is the default target.

`ycxx cxx` also accepts:

- `-c`
- `-fsyntax-only`
- `-E`
- `-I`
- `-D`
- `-std=c++26`
- `-fclass-call-abi=apple`, to pass classes as Apple Clang does

It also links object files from Clang or GCC, and static archives (`.a`) made by the system `ar`.

Programs link libycxx's runtime by default, so `<cstdio>` works. `-nostdlib++` leaves it out
([#842](https://github.com/yrashk/ycxx/issues/842)).

## Compile for x86-64 Linux

A ycxx build for x86-64 Linux defaults to `x86_64-pc-linux-gnu` and uses the System V AMD64
backend. `--target` overrides either host default. A build with no supported host default
requires an explicit target.

### Static executables with `-nostdlib`

Use `-c` to write an ELF object or `-nostdlib` to link C++ sources, ycxx-generated `.o` files, or
a mixture into a static executable.

The startup runs namespace-scope initializers, then calls `int main()` or `int main(int, char**)`
and passes its return value to Linux as the exit status. A program without such initializers can
supply its own `_start`.

Given `example.cpp` containing `int main() { return 0; }`, run the following on x86-64 Linux.

```sh
build/bin/ycxx cxx -c example.cpp
build/bin/ycxx cxx -nostdlib example.o -o example
./example
```

The same works for AArch64 Linux with `--target=aarch64-unknown-linux-gnu`, on any host; run the
result under `qemu-aarch64` where the host is not arm64 Linux.

### Hosted executables

Without `-nostdlib`, a ycxx built on x86-64 Linux links a hosted executable against glibc and
libycxx's runtime, so `build/bin/ycxx cxx example.cpp -o example` works there too.

The C library, `new`, guarded statics and exceptions work at run time. `<iostream>` output
and `std::cin` input compile, link with libycxx and run; most other standard library headers are
still out of reach. [#1905](https://github.com/yrashk/ycxx/issues/1905) [#776](https://github.com/yrashk/ycxx/issues/776)
[#390](https://github.com/yrashk/ycxx/issues/390)

## AArch64 Linux

`--target=aarch64-unknown-linux-gnu` (or `aarch64-linux-gnu`) compiles for arm64 Linux, and a
ycxx built on arm64 Linux uses it by default
([#1991](https://github.com/yrashk/ycxx/issues/1991)):

- `-fsyntax-only`, `-E` and the target queries work, with the target's types: unsigned `char`,
  binary128 `long double` and AAPCS64's `va_list`.
- `ycxx cxx hello.cpp -o hello` links a hosted executable against glibc and libycxx's runtime,
  as on x86-64 Linux, so `std::cout` and `printf` work. The executable is dynamically linked and
  runs on 4, 16 and 64 KiB page kernels. A ycxx built on arm64 Linux finds the runtime it needs in
  `lib/ycxx/aarch64-unknown-linux-gnu/` beside its `bin/`, so an installed prefix works wherever
  it is put.
- From another host, `--sysroot=DIR` names an aarch64 Linux root file system: its C library
  headers, CRT objects, libc and libm. The target runtime package comes from an arm64 build.
  For a hosted `-nostdlib++` link, the packaged `libgcc.a` and `libgcc_eh.a` are sufficient
  alongside the glibc sysroot. Run the result with `qemu-aarch64 -L DIR`.
  [#3475](https://github.com/yrashk/ycxx/issues/3475)
- `-c` writes an AArch64 ELF object, and `-nostdlib` links sources, ycxx's objects and GCC's
  freestanding objects into a static executable, with the startup described in
  [Static executables with `-nostdlib`](#static-executables-with--nostdlib).
- Calls follow AAPCS64 as Linux has it, so objects exchange calls with GCC's both ways: 8-byte
  stack slots, the even register pair of `__int128`, variable arguments placed as named ones and
  read through AAPCS64's `va_list`, and empty classes passed in a register.
- Binary128 `long double` works at run time: it passes in Q registers, and its arithmetic,
  comparisons and conversions call libgcc's routines. In constant expressions, `ycxx.fp`
  computes it ([#1997](https://github.com/yrashk/ycxx/issues/1997),
  [#2025](https://github.com/yrashk/ycxx/issues/2025)).
- Exceptions work as on x86-64 Linux (see
  [Exceptions and unwinding with hosted code](linking.md#exceptions-and-unwinding-with-hosted-code)),
  and ycxx's functions have unwind information, so GCC's exceptions pass through ycxx's frames and
  ycxx's through GCC's. An exception that reaches a noexcept function or a destructor calls
  `std::terminate`, as does one that reaches a constructor calling a throwing function, whose
  frame has no unwind information yet. A `-nostdlib` link has no
  unwinder, so build freestanding code that destroys objects when a call throws with
  `-fno-exceptions` ([#1991](https://github.com/yrashk/ycxx/issues/1991)).
- `-shared -nostdlib -fPIC` writes a shared object, and executables link against ycxx's, GCC's
  and the system's shared objects, as described in
  [Shared libraries (AArch64 Linux)](linking.md#shared-libraries-aarch64-linux).
- Not yet: `try`/`catch` beyond that subset (as on x86-64 Linux,
  [#89](https://github.com/yrashk/ycxx/issues/89)), and explicitly aligned classes passed by
  value.
- ycxx's own test suite runs for this target, and fails only where x86-64 Linux does, except
  that `dynamic_cast` to `void*` is x86-64 Linux's only so far.
- The GNU `__atomic_*` built-ins and their macros are accepted as on the other targets
  ([#2004](https://github.com/yrashk/ycxx/issues/2004)). The C++ standard library's headers that
  fail there fail for the reasons they fail on x86-64 Linux.

## WebAssembly (`wasm32` and `wasm64`)

`ycxx` targets both 32-bit ILP32 and 64-bit LP64 (Memory64 / Table64) WebAssembly
([#2548](https://github.com/yrashk/ycxx/issues/2548),
[#2816](https://github.com/yrashk/ycxx/issues/2816)):

- **Targets:** `wasm32-unknown-unknown` (`wasm32`), `wasm32-wasip1` (`wasm32-wasi`),
  `wasm64-unknown-unknown` (`wasm64`), and `wasm64-wasip1` (`wasm64-wasi`).
- **Freestanding:** `-c` emits a standard WebAssembly 3.0 relocatable object (`linking` v2 /
  `reloc.CODE` / `reloc.DATA` / `target_features`), and `-nostdlib -Wl,--no-entry` links a
  freestanding `.wasm` module:
  ```sh
  build/bin/ycxx cxx --target=wasm32-unknown-unknown -nostdlib -Wl,--no-entry \
    -Wl,--export=compute lib.cpp -o lib.wasm
  wasmtime --invoke compute lib.wasm 21
  ```
- **Hosted `wasm32-wasip1`:** pass `--sysroot=DIR` pointing to a WASI Preview 1 sysroot; with
  `libycxx`'s WASI runtime staged under `lib/ycxx/wasm32-wasip1/` (or passed via `-L`), `ycxx`
  links `crt1-command.o`, `libycxx.a`, `libycxx-abi.a`, `libc.a`, `libm.a`, and
  `libclang_rt.builtins.a`:
  ```sh
  build/bin/ycxx cxx --target=wasm32-wasip1 --sysroot=WASI_SYSROOT app.cpp -o app.wasm
  wasmtime --dir=. -- app.wasm
  ```
  Use `-mexec-model=reactor` to build a reactor module exporting `_initialize`, or `-nostdlib++`
  to omit `libycxx`.
- **Hosted `wasm64-wasip1`:** links `libycxx`'s raw `wasi_snapshot_preview1` no-`clib` runtime
  (`lib/ycxx/wasm64-wasip1/`, including `libycxx-wasi-crt.a`) without requiring a C sysroot, and
  synthesizes a guarded `_initialize` entry under `-mexec-model=reactor`:
  ```sh
  build/bin/ycxx cxx --target=wasm64-wasip1 -fno-exceptions app.cpp -o app64.wasm
  wasmtime -- app64.wasm
  ```
- **Not yet implemented:** WebAssembly exception handling (`try_table`/`throw`), multithreaded
  WebAssembly (`-matomics`), SIMD128, and PIC/dynamic linking (see
  [WebAssembly targets design](../design/wasm-target.md)).

## Language and runtime switches

### `-ffreestanding`

`-ffreestanding` defines `__STDC_HOSTED__` as `0` for runtime and library builds. Objects may omit
an entry point. On Linux, `-nostdlib` selects the existing executable startup convention
described in [Static executables with `-nostdlib`](#static-executables-with--nostdlib).
[#973](https://github.com/yrashk/ycxx/issues/973)

### `-fno-exceptions`

`-fno-exceptions` diagnoses active `throw` and block `try` constructs. Native objects retain
ordinary destruction and eligible plain unwind frames.
[#980](https://github.com/yrashk/ycxx/issues/980)

With exceptions on, ycxx defines `__cpp_exceptions` as `199711L` on Linux, as GCC and Clang do,
so the C++ library's headers throw their exceptions. `-fno-exceptions` leaves it undefined. On
arm64 macOS it stays undefined for now, and the headers take their no-exceptions paths
([#2050](https://github.com/yrashk/ycxx/issues/2050), [#1930](https://github.com/yrashk/ycxx/issues/1930)).

### `-fno-rtti`

`-fno-rtti` disables `typeid` and RTTI-dependent casts. Owned Itanium vtables keep virtual dispatch
and use a zero typeinfo word. `-frtti` restores the default mode, and the last RTTI flag takes
effect. [#982](https://github.com/yrashk/ycxx/issues/982)

With RTTI on, ycxx defines `__cpp_rtti` as `199711L` and `__GXX_RTTI` as `1` on every target, as
GCC and Clang do, so the C++ library's headers take their RTTI paths (`std::any::type`,
`std::function::target_type`). `-fno-rtti` leaves both undefined.
[#3748](https://github.com/yrashk/ycxx/issues/3748)

### Variadic functions

Variadic functions can be defined with `<cstdarg>` or `<stdarg.h>` on both macOS and Linux
([#647](https://github.com/yrashk/ycxx/issues/647)).

### `std::source_location`

With the pinned libycxx headers, ordinary `std::source_location::current()` calls on Linux x86-64
capture the presumed filename, line, byte column and enclosing function. The recorded location
remains available after the call returns. [#327](https://github.com/yrashk/ycxx/issues/327)

## Driver options

### Warnings

The driver and editor recognize:

- `-Wall`
- `-Wextra`
- the sized-deallocation and attribute warning controls used by freestanding libycxx

`-Wno-multichar` suppresses the multicharacter-literal warning. `-pedantic` is an alias for
`-Wpedantic`. In C mode with `-fcompat=gcc` or `-fcompat=clang`, either spelling warns about
an evaluated comma in `#if (0, 1)`. Use `-Wno-pedantic` to suppress that warning. In specification
mode the evaluated comma is a constraint violation. [#1014](https://github.com/yrashk/ycxx/issues/1014) ·
[#1172](https://github.com/yrashk/ycxx/issues/1172)

### Errors and diagnostics

Errors and warnings start with `file:line:col`. Source excerpts, related notes and fix suggestions
follow when the compiler has that information. Terminal output highlights the severity and source
underlines in color. Use `-fno-color-diagnostics` or set `NO_COLOR` to turn off color, and use
`-fdiagnostics-plain-output` for one line per diagnostic.
For annotated reports, editor fixes, and trace views, see [Compiler diagnostics](diagnostics.md).

When a primary source file can't be read, the compiler and the engine's build trace both show
the input path as it was passed on the command line. [#2220](https://github.com/yrashk/ycxx/issues/2220)

Errors during replay of a written default member initializer point to the initializer. [#806](https://github.com/yrashk/ycxx/issues/806)
A failed immediate invocation underlines the call and gives the constant-evaluation cause.
When the interpreter has the operation's location, a note points to it in the function body.
[#2204](https://github.com/yrashk/ycxx/issues/2204)

When overload resolution fails at an ordinary call, member call, or overloaded call operator,
candidate notes can show the declarations and why deduction, constraints, or conversions failed.
[#2200](https://github.com/yrashk/ycxx/issues/2200)

`ycxx cxx` reports the text of `#error` and `#warning` directives in source files and included
headers. [#172](https://github.com/yrashk/ycxx/issues/172)

A macro argument-count error names the macro and gives the expected and supplied counts.
The compiler can also point to the macro's written definition. [#2207](https://github.com/yrashk/ycxx/issues/2207)

### Target queries

- `ycxx -dumpmachine` prints the selected target triple.
- `ycxx -print-file-name=include` prints its compiler resource include directory.

Both accept `--target` and run without a project. [#970](https://github.com/yrashk/ycxx/issues/970)

### Automatic-variable initialization

`-ftrivial-auto-var-init=uninitialized` explicitly selects the default automatic-variable
initialization behavior. [#1015](https://github.com/yrashk/ycxx/issues/1015)
