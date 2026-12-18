# ycxx

**An independent, resident C++26 compiler with [experimental C23 support](docs/guide/c23.md).** [ycxx.org](https://ycxx.org) · its standard library: [libycxx.org](https://libycxx.org)

ycxx is being built to compile C++26 from source to linked executables by itself: preprocessor,
front end, constant evaluator, code generator, object writer and linker. It is designed not to
run once per translation unit and exit, but to stay resident, hold the whole program's analysis
in memory, and, when a file changes (reported by a file-system watcher, an editor or a build
tool), recompute only what that change can affect.

See the reporting style, examples, and contributor expectations in the [diagnostics guide](docs/guide/diagnostics.md).

## Watch mode demo

Vim edits trigger live rebuilds in ycxx's interactive trace. The demo follows a function through
L1 IR, lowered L2 IR, and codegen byte and relocation counts. A source error shows its file,
line and column. After recovery, objdump shows the emitted x86-64 instructions and the Linux
executable passes its self-check.

![Vim and ycxx watch mode showing a live error and recovery, L1 and L2 IR, and x86-64 instructions](docs/media/ycxx-watch-ir-codegen.gif)

[View the GIF at full size](docs/media/ycxx-watch-ir-codegen.gif)

## Status

**Pre-0.1.** See [STATUS.md](STATUS.md) for what works today. CI publishes the
[C++26 feature map](https://github.com/yrashk/ycxx/issues/282) with measured case totals.
The [interactive map](https://ycxx.org/features/) shows the named results behind each feature.
See [C23 test results](https://ycxx.org/c23/) for the separate C measurements.

<p align="center">
<a href="https://github.com/yrashk/ycxx/issues/282">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-dark.svg">
  <img width="640" alt="The C++26 feature map: every feature sized by its use in real code and colored by how complete it is in ycxx" src="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-light.svg">
</picture>
</a>
</p>

## Goals

- **The C++26 working draft as the specification.** Core language ([lex] through [except]),
  preprocessing ([cpp]) and the resolutions of the Core Working Group's issues list.
- **Native C23** under ISO/IEC 9899:2024, sharing semantic operations and native code
  generation with C++26. [C23 roadmap](https://github.com/yrashk/ycxx/issues/3414)
- **Resident and incremental.** A query-based engine with recorded dependencies, early cutoff
  and futures: an edit costs work proportional to what it changes, not to the size of the
  translation units that include it. Template instantiations, parsed headers and module
  interfaces are shared across translation units.
- **Highly parallel, still deterministic.** Output (objects, diagnostics, their order) is
  bit-identical regardless of thread count or scheduling.
- **The whole loop in one program.** No external assembler, linker or archiver. Targets:
  AArch64 Mach-O (macOS), x86-64 ELF (Linux), AArch64 ELF (Linux), and WebAssembly
  (`wasm32` and `wasm64`, freestanding and WASI Preview 1).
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

ycxx is implemented by AI coding agents directed by the author. It uses whichever frontier agents
deliver results; so far these are Claude (Opus, Fable), Codex (Sol, Astra) and Gemini (Nano,
Carbon). The agents work from the C++ working draft, the CWG issues list, WG21 papers, the Itanium
C++ ABI, the target architectures' and object formats' published specifications (Arm and Intel
architecture manuals, AAPCS64, the System V psABI, ELF, Mach-O, DWARF, WebAssembly 3.0 and WASI
Preview 1) and cppreference.com. During
development the agents have no access to the sources of other C++ compilers, assemblers or linkers
(Clang/LLVM, GCC/binutils, MSVC, EDG, lld, mold, ld64, Zig's compiler) and do not read their
generated code. Compilers are used as black-box oracles: their outputs and accept/reject behaviour
are compared with ycxx's. Their conformance test suites may be run unmodified as external oracles,
and their *test* files read to triage failures. Nothing from them is copied into this repository.

This is not a clean-room claim in the legal sense. The models the agents run on were trained on
public code that very likely includes those compilers, so no separation from them can be shown,
only that no implementation source was consulted while ycxx was written. A similarity analysis
in the style of libycxx's (`deps/libycxx/docs/similarity/METHOD.md`) is planned. See
[DECISIONS.md §2](DECISIONS.md#2-provenance).

## License

ycxx is licensed under the **Apache License 2.0 with LLVM Exceptions**
(`Apache-2.0 WITH LLVM-exception`). See [LICENSE](LICENSE).
