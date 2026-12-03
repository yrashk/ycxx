# Compatibility modes and proposals

This guide covers how to select a compatibility mode for a translation unit and how to try
proposals ahead of the draft, such as C++29 pattern matching.

## Select a compatibility mode

Pass `ycxx cxx -fcompat=spec|gcc|clang` when compiling a translation unit, or put the flag in its
`compile_commands.json` entry for editor checks.

- `spec`: the default mode. It follows the pinned C++26 draft and published ABI.
- `gcc`: selects the implemented GCC 16 behaviors.
- `clang`: selects the implemented upstream Clang 23 behaviors.

Documented extensions remain available in each mode for system and libycxx headers. Use
consistent modes when exchanging objects that depend on these ABI differences.

The [compatibility table](../compatibility.toml) tracks support for each divergence by mode.

## Try C++29 pattern matching

`-fproposal=p2688r6` accepts these forms from [P2688R6](https://wg21.link/p2688r6):

- `match` selections
- `match(x, case P)` tests
- `if (case P = x)` conditions

ycxx itself compiles:

- value patterns
- declaration patterns
- wildcard patterns
- or-patterns
- guards
- conditions

### Rewrite to C++26

`ycxx rewrite -fproposal=p2688r6 file.cpp` turns the whole proposal into C++26 that GCC 16 and
Clang 23 build. Use `-I "$(ycxx rewrite --print-support-dir)"`, and with GCC add `-freflection`.

Each original construct is kept in a comment, and `ycxx rewrite --restore` gives the source back.

See the [design](../design/p2688-match.md).

## Modes and proposals in `ycxx build`

In `ycxx build`, a C++ target takes `compat = "gcc"` (or `"spec"`, `"clang"`) and
`proposals = ["p2688r6"]`. A library's `public_proposals` also applies to its dependents.
