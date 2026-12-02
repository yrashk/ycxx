# ycxx

**An independent, resident C++26 compiler.** [ycxx.org](https://ycxx.org) · its standard library: [libycxx.org](https://libycxx.org)

ycxx is being built to compile C++26 from source to linked executables by itself: preprocessor,
front end, constant evaluator, code generator, object writer and linker. It is designed not to
run once per translation unit and exit, but to stay resident, hold the whole program's analysis
in memory, and, when a file changes (reported by a file-system watcher, an editor or a build
tool), recompute only what that change can affect.

## Watch mode demo

Vim edits trigger live rebuilds in ycxx's interactive trace. The demo follows a function through
L1 IR, lowered L2 IR, and codegen byte and relocation counts. A source error shows its file,
line and column. After recovery, objdump shows the emitted x86-64 instructions and the Linux
executable passes its self-check.

![Vim and ycxx watch mode showing a live error and recovery, L1 and L2 IR, and x86-64 instructions](docs/media/ycxx-watch-ir-codegen.gif)

[View the GIF at full size](docs/media/ycxx-watch-ir-codegen.gif)

## Status

**Pre-0.1** (as of 2026-12-02). ycxx compiles a substantial subset of C++ (C-like code, classes,
templates and constant evaluation) on macOS arm64, from source to a signed, running executable,
with no external compiler, assembler or linker. It also builds static executables from a
freestanding C++ subset for x86-64 Linux. On macOS arm64, `<iostream>` hello
(`std::cout << "hello " << 42 << '\n'`) compiles, links with libycxx and runs, an output stream
tests as bool (`if (std::cout << x)`), and `std::cin >> x` reads an `int`. Most of the standard
library is still out of reach, and on Linux `<iostream>` does not build yet
([#1905](https://github.com/yrashk/ycxx/issues/1905)); the gaps are mapped in
[#776](https://github.com/yrashk/ycxx/issues/776). The plan is in
[DECISIONS.md](DECISIONS.md), the details of the code in [STATUS.md](STATUS.md), and the work in
[GitHub issues](https://github.com/yrashk/ycxx/issues) and the
[roadmap](https://github.com/yrashk/ycxx/issues/12).

The [C++26 feature map](https://github.com/yrashk/ycxx/issues/282) lists every language feature
with its status on `main`, ranked by how much real code uses it. Its map, below, sizes each
feature by that use and colors it from missing (red) to done (blue); click it for the table.

<p align="center">
<a href="https://github.com/yrashk/ycxx/issues/282">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-dark.svg">
  <img width="640" alt="The C++26 feature map: every feature sized by its use in real code and colored by how complete it is in ycxx" src="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-light.svg">
</picture>
</a>
</p>

### What you can do today

Each area's detail is in its user guide in [`docs/guide/`](docs/guide/), also published at
[ycxx.org/guides](https://ycxx.org/guides/). A change to what ycxx can do updates its guide
(DECISIONS §6.8).

- **Compile and run programs.** `ycxx cxx a.cpp -o a` builds an executable with ycxx's own front
  end, IR, code generator and linker: Mach-O on arm64 macOS, ELF on x86-64 Linux, freestanding
  with `-nostdlib` or hosted against glibc, and freestanding ELF on AArch64 Linux.
  [Get started](docs/guide/get-started.md)
- **The language.** C-like code, classes with inheritance and virtual functions, templates with
  deduction, constant evaluation on ycxx's own interpreter, and all of preprocessing. The
  [feature map](https://ycxx.org/features/) says feature by feature what is done.
  [Types, declarations, expressions](docs/guide/language.md) ·
  [Classes](docs/guide/classes.md) · [Templates](docs/guide/templates.md)
- **Build projects.** `ycxx build app` builds the targets a `build.ycxx` workspace declares,
  with generators and host tools, and `ycxx show` explains the plan.
  [Build projects](docs/guide/projects.md)
- **Link and mix objects.** Static and dynamic links, `ycxx archive`, leaf shared libraries, and
  objects that call, unwind and dispatch together with GCC- and Clang-built code.
  [Objects, linking and the ABI](docs/guide/linking.md)
- **Stay resident.** A per-project daemon keeps the analysis between builds and re-runs only what
  an edit affects; `--watch` rebuilds on change and `--trace-engine` shows every query.
  [Resident and incremental](docs/guide/resident.md)
- **Choose a dialect.** `-fcompat=spec|gcc|clang` selects the draft's, GCC's or Clang's behavior
  where they differ, and `-fproposal=p2688r6` turns on C++29 pattern matching.
  [Compatibility modes and proposals](docs/guide/modes.md)
- **Editors and policies.** `ycxx lsp` reports errors as you type and goes to definitions;
  `-fcheck-policies` checks YCXX Policies.
  [Editors and policies](docs/guide/editors.md)
- **Embed it.** The query engine and the compiler build as static or shared libraries.
  [Embedding](docs/guide/embedding.md)

### Not yet

- The standard library and its headers. On macOS, C headers such as `<stdio.h>` compile without
  warnings and `printf` runs. libycxx's `<cstdio>` is still tracked under [#133](https://github.com/yrashk/ycxx/issues/133).
  `<cmath>` (which `<math.h>` includes) does not compile yet. [#349](https://github.com/yrashk/ycxx/issues/349)
- Native code generation for member-pointer values and general member-pointer expressions.
  [#411](https://github.com/yrashk/ycxx/issues/411)
- 128-bit integers through an ellipsis ([#1247](https://github.com/yrashk/ycxx/issues/1247)),
  and enumerations with a 128-bit underlying type or initializer ([#1176](https://github.com/yrashk/ycxx/issues/1176)).
- Lambdas in default member initializers and default arguments
  ([#338](https://github.com/yrashk/ycxx/issues/338)),
  tuple-like structured bindings, structured bindings to bit-fields or inherited members,
  and inheriting constructors.
- Broader native construction, virtual dispatch and table emission, constructing classes with
  virtual bases ([#1780](https://github.com/yrashk/ycxx/issues/1780)),
  `typeid`, other `dynamic_cast` forms, and virtual destruction for other class shapes.
  [#309](https://github.com/yrashk/ycxx/issues/309) · [#310](https://github.com/yrashk/ycxx/issues/310) ·
  [#294](https://github.com/yrashk/ycxx/issues/294) · [#136](https://github.com/yrashk/ycxx/issues/136)
- Member class templates, and constraints on class
  templates outside the directly named primary case and constraints on members.
- Native throwing beyond the Linux `int` slice, typed and multiple handlers, cleanup during
  source-level unwinding, and unwind discovery in ycxx-linked programs.
  [#89](https://github.com/yrashk/ycxx/issues/89) · [#558](https://github.com/yrashk/ycxx/issues/558)
- Optimization (`-O`) and the extended floating-point types (`std::float16_t`, …).
- Automatic Linux CRT and library selection and general-purpose ELF object interoperability.
  [#390](https://github.com/yrashk/ycxx/issues/390)
- Namespace-scope destruction for x86-64 Linux. [#400](https://github.com/yrashk/ycxx/issues/400)
- Parity between the two native back ends. x86-64 Linux does not yet pass classes with
  floating members by value, trivially copyable classes over 16 bytes as arguments, or x87
  `long double` through an ellipsis. AArch64 macOS does not yet have native `int` throws, unwinding through ycxx
  frames or native array `new`, which x86-64 has. The
  full table is [#639](https://github.com/yrashk/ycxx/issues/639).

### In progress

- Optimizer groundwork includes the bounded linear constraint model, FlatZinc export, and
  reproducible solver builds. The [optimizer experiments](docs/BUILDING.md#optimizer-experiments)
  cover a solver round trip, extraction comparisons, and export timing. Other C++26 projects
  can install or vendor the [YCXX Bench package](packages/ycxx-bench/README.md).
- On x86-64 Linux, `-fycxx-optimize=heuristic` enables unsigned power-of-two division
  rewrites. `-fycxx-optimize=solver` also enables quotient/remainder fusion.
  [Model, validation and tracing](docs/design/optimization.md#93-unsigned-division-on-x86-64).
- Standard headers, starting with `<cstdio>` ([#133](https://github.com/yrashk/ycxx/issues/133)).
  The pinned library work includes scalar type traits in class-template bases and variable
  templates, including triviality and POD queries for non-record types, narrow-character object
  representations, and supported reference-temporary queries
  ([#218](https://github.com/yrashk/ycxx/issues/218), [#1318](https://github.com/yrashk/ycxx/issues/1318)).
- ι: statements and declarations, the C++98/11 core: default arguments, block-scope statics,
  casts and arrays ([#337](https://github.com/yrashk/ycxx/issues/337)).
- `auto` and lambdas ([#278](https://github.com/yrashk/ycxx/issues/278)): placeholder types,
  lambdas, generic lambdas and constexpr lambdas are done; captures by reference in constant
  evaluation wait on the interpreter ([#262](https://github.com/yrashk/ycxx/issues/262)).

- x86-64 ↔ AArch64 back-end parity ([#639](https://github.com/yrashk/ycxx/issues/639)), one
  gap per PR in priority order.
- AArch64 Linux, for the [ycxx.org](https://ycxx.org) playground
  ([#1991](https://github.com/yrashk/ycxx/issues/1991)): ycxx builds on arm64 Linux and compiles
  for `aarch64-unknown-linux-gnu` into freestanding static executables (`-nostdlib`); hosted links
  against glibc come next.

Next come exceptions ([#89](https://github.com/yrashk/ycxx/issues/89)).

## Goals

- **The C++26 working draft as the specification.** Core language ([lex] through [except]),
  preprocessing ([cpp]) and the resolutions of the Core Working Group's issues list.
- **Resident and incremental.** A query-based engine with recorded dependencies, early cutoff
  and futures: an edit costs work proportional to what it changes, not to the size of the
  translation units that include it. Template instantiations, parsed headers and module
  interfaces are shared across translation units.
- **Highly parallel, still deterministic.** Output (objects, diagnostics, their order) is
  bit-identical regardless of thread count or scheduling.
- **The whole loop in one program.** No external assembler, linker or archiver. Targets in order:
  AArch64 Mach-O (macOS), x86-64 ELF (Linux), then AArch64 ELF.
- **Optimization by search, measured against the competition.** Optimized forms are memoized
  and improved while the compiler is idle. The optimizer uses equality saturation, solver-backed
  instruction selection, register allocation and scheduling, and cost models measured on real
  hardware. Every result is verified before use, and builds stay reproducible. A benchmark corpus
  tracks ycxx against Clang and GCC on every commit.
- **Itanium C++ ABI compatible.** Objects link and interoperate with those of Clang and GCC.
- **A drop-in `c++` front.** A thin client accepts the usual command-line interface and forwards
  to the resident compiler, so existing build systems and test suites can drive it. An LSP server
  sits on the same engine.

## Relationship to libycxx

ycxx is written in C++26 against [libycxx](https://github.com/yrashk/libycxx), an independent
C++26 standard library built the same way. libycxx is a git submodule at
[`deps/libycxx`](deps/libycxx). It is also the standard library ycxx ships for the programs it
compiles. Until ycxx can compile itself, it is built with GCC 16 (with reflection and
contracts enabled) and libycxx, and uses as much of C++20–26 as that compiler allows.

## How it is written

ycxx is implemented by AI agents (Claude, directed by the author) from the C++ working draft,
the CWG issues list, WG21 papers, the Itanium C++ ABI, the target architectures' and object
formats' published specifications (Arm and Intel architecture manuals, AAPCS64, the System V
psABI, ELF, Mach-O, DWARF) and cppreference.com. During development the agents have no access to
the sources of other C++ compilers, assemblers or linkers (Clang/LLVM, GCC/binutils, MSVC, EDG,
lld, mold, ld64, Zig's compiler) and do not read their generated code. Compilers are used as
black-box oracles: their outputs and accept/reject behaviour are compared with ycxx's. Their
conformance test suites may be run unmodified as external oracles, and their *test* files read
to triage failures. Nothing from them is copied into this repository.

This is not a clean-room claim in the legal sense. The models the agents run on were trained on
public code that very likely includes those compilers, so no separation from them can be shown,
only that no implementation source was consulted while ycxx was written. A similarity analysis
in the style of libycxx's (`deps/libycxx/docs/similarity/METHOD.md`) is planned. See
[DECISIONS.md §2](DECISIONS.md#2-provenance).

## License

ycxx is licensed under the **Apache License 2.0 with LLVM Exceptions**
(`Apache-2.0 WITH LLVM-exception`). See [LICENSE](LICENSE).
