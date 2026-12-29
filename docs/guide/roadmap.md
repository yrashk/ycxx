# Not yet, and in progress

What ycxx does not do yet, and the slices being worked on. What works is in the other guides and
[STATUS.md](../../STATUS.md); the order of the work is the [roadmap](https://github.com/yrashk/ycxx/issues/12).

## Not yet

- The standard library and its headers. On macOS, C headers such as `<stdio.h>` compile without
  warnings and `printf` runs. libycxx's `<cstdio>` is still tracked under [#133](https://github.com/yrashk/ycxx/issues/133).
  `<cmath>` (which `<math.h>` includes) does not compile yet. [#349](https://github.com/yrashk/ycxx/issues/349)
- Native code generation for member-pointer values and general member-pointer expressions.
  [#411](https://github.com/yrashk/ycxx/issues/411)
- 128-bit integers through an ellipsis ([#1247](https://github.com/yrashk/ycxx/issues/1247)),
  and enumerations with a 128-bit underlying type or initializer ([#1176](https://github.com/yrashk/ycxx/issues/1176)).
- Lambdas in default member initializers, in default arguments involving templates, and in
  default arguments added to out-of-class definitions
  ([#338](https://github.com/yrashk/ycxx/issues/338)),
  structured bindings to bit-fields,
  and inheriting constructors.
- Broader native construction, virtual dispatch and table emission, constructing classes with
  virtual bases ([#1780](https://github.com/yrashk/ycxx/issues/1780)),
  `typeid` of pointers to incomplete classes and to member functions
  ([#3846](https://github.com/yrashk/ycxx/issues/3846)), typed `dynamic_cast` on
  AArch64 ([#2071](https://github.com/yrashk/ycxx/issues/2071)), and virtual destruction for other
  class shapes.
  [#309](https://github.com/yrashk/ycxx/issues/309) · [#310](https://github.com/yrashk/ycxx/issues/310) ·
  [#294](https://github.com/yrashk/ycxx/issues/294) · [#136](https://github.com/yrashk/ycxx/issues/136)
- Overload selection for braced assignment with user-defined or introduced assignment operators.
  [#329](https://github.com/yrashk/ycxx/issues/329)
- Member class templates, and constraints on class
  templates outside the directly named primary case and constraints on members.
- Native throwing beyond the Linux `int` slice, typed and multiple handlers, cleanup during
  source-level unwinding, and unwind discovery in ycxx-linked programs.
  [#89](https://github.com/yrashk/ycxx/issues/89) · [#558](https://github.com/yrashk/ycxx/issues/558)
- Optimization (`-O`) and the optional extended binary16, bfloat16, and binary128 floating-point types.
- Automatic Linux CRT and library selection and general-purpose ELF object interoperability.
  [#390](https://github.com/yrashk/ycxx/issues/390)
- Parity between the two native back ends. x86-64 Linux does not yet pass classes with
  floating members by value, trivially copyable classes over 16 bytes as arguments, or x87
  `long double` through an ellipsis. AArch64 macOS does not yet have native `int` throws, unwinding through ycxx
  frames or native array `new`, which x86-64 has. The
  full table is [#639](https://github.com/yrashk/ycxx/issues/639).

## In progress

- Named modules. Import-free interfaces and partitions can emit native objects. An ordinary
  translation unit can import supported namespace functions from a configured primary interface.
  That subset can also load a separately built native interface from the command line or
  a project's configured module files. Compiled primary interfaces support ordinary dependencies
  in the same subset.
  An ordinary implementation unit implicitly loads its configured source primary or a compiled
  primary whose implicit bindings fit the supported ordinary function projection.
  Configured source primaries can import and transitively re-export supported namespace functions.
  General reachability follows in [#319](https://github.com/yrashk/ycxx/issues/319).
  Interfaces can export ordinary namespace concepts from global-fragment headers with using-declarations.
  Loading those concepts in importers follows in [#2893](https://github.com/yrashk/ycxx/issues/2893).
  Header-unit preprocessing imports macro state. Clang mode compares active function-like macros
  using token spelling or parameter position at expansion. Header declarations, compiled header
  units and the standard library modules follow in [#320](https://github.com/yrashk/ycxx/issues/320).
  Member alias folds used by the pinned execution headers are supported. Dependent member-call folds
  continue in [#209](https://github.com/yrashk/ycxx/issues/209), and native library module integration
  continues in [#2899](https://github.com/yrashk/ycxx/issues/2899).

- [Experimental C23](c23.md) builds small native executables and mixed C/C++ programs
  on x86-64 Linux. The [procedural milestone](https://github.com/yrashk/ycxx/issues/4082)
  extends declarations, expressions, loops, pointers and arrays. The
  [C23 epic](https://github.com/yrashk/ycxx/issues/3414) also tracks advanced types,
  library and ABI integration, independent tests, external suites and real projects.

- OpenMP 6.1 for C++. On hosted x86-64 Linux, compile and link with `-fopenmp=experimental`
  to use the supported CPU parallel regions, static loop reductions, and `<omp.h>` team queries.
  CPU conformance precedes `omp target` device offload.
  [Experimental CPU support](../design/openmp-cpu.md) · [#2720](https://github.com/yrashk/ycxx/issues/2720)

- Compiler diagnostics across parsing, preprocessing, templates, constant evaluation and the
  driver. The rollout tracks representative reports and their regressions.
  [#2196](https://github.com/yrashk/ycxx/issues/2196)

- Optimizer groundwork includes the bounded linear constraint model, FlatZinc export, and
  reproducible solver builds. The [optimizer experiments](../../docs/BUILDING.md#optimizer-experiments)
  cover a solver round trip, extraction comparisons, and export timing. Other C++26 projects
  can install or vendor the [YCXX Bench package](../../packages/ycxx-bench/README.md).
- On x86-64 Linux, `-fycxx-optimize=heuristic` enables unsigned power-of-two division
  rewrites. `-fycxx-optimize=solver` also enables quotient/remainder fusion.
  [Model, validation and tracing](../../docs/design/optimization.md#93-unsigned-division-on-x86-64).
- Standard headers, starting with `<cstdio>` ([#133](https://github.com/yrashk/ycxx/issues/133)).
  The pinned library work includes scalar type traits in class-template bases and variable
  templates, including triviality and POD queries for non-record types, narrow-character object
  representations, and supported reference-temporary queries
  ([#218](https://github.com/yrashk/ycxx/issues/218), [#1318](https://github.com/yrashk/ycxx/issues/1318)).
- ι: statements and declarations, the C++98/11 core: default arguments, block-scope statics,
  casts and arrays ([#337](https://github.com/yrashk/ycxx/issues/337)).
- `auto` and lambdas ([#278](https://github.com/yrashk/ycxx/issues/278)): placeholder types,
  generic and constexpr lambdas, and declaration-scope assertions with lambdas are available.
  Captures by reference in constant evaluation wait on the interpreter
  ([#262](https://github.com/yrashk/ycxx/issues/262)).

- x86-64 ↔ AArch64 back-end parity ([#639](https://github.com/yrashk/ycxx/issues/639)), one
  gap per PR in priority order.
- AArch64 Linux, for the [ycxx.org](https://ycxx.org) playground
  ([#1991](https://github.com/yrashk/ycxx/issues/1991)): ycxx builds on arm64 Linux and links
  hosted and freestanding executables for `aarch64-unknown-linux-gnu`, and its own test suite
  runs there.
- WebAssembly targets ([#2548](https://github.com/yrashk/ycxx/issues/2548)): Slices 1–4
  ([#2549](https://github.com/yrashk/ycxx/issues/2549),
  [#2604](https://github.com/yrashk/ycxx/issues/2604),
  [#2670](https://github.com/yrashk/ycxx/issues/2670),
  [#2816](https://github.com/yrashk/ycxx/issues/2816)) implement `wasm32` and `wasm64`
  (freestanding and WASI Preview 1) front-end targets, relocatable `.o` / GNU archives / native
  static linker, structured-CFG code generation with bidirectional Clang 23 / `wasm-ld`
  interoperability, and hosted WASI linking with `libycxx` and `tools/test --emulator wasmtime`.
  WebAssembly exception handling, `-matomics`, SIMD128, and PIC/dynamic linking remain deferred.

Next come exceptions ([#89](https://github.com/yrashk/ycxx/issues/89)).
