# C23 atomic types and operations

ISO/IEC 9899:2024 is the conformance target. The fixtures exercise rules common to WG14
N3096 and N3220. The clause numbers below use N3220, WG14's early C2y cross-reference.
The published text reconciliation is tracked in [#3425].
[ISO/IEC 9899:2024](https://www.iso.org/standard/82075.html) · [WG14 N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) · [WG14 N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

| Public draft | SHA-256 |
| --- | --- |
| N3096 | `a1262b7d5d2ab0e496e94cb0fe6fab7ec511f29e6aeee669b2d1b16020f30fe4` |
| N3220 | `bccd974cd9d0227c282c9557e12e29c90df115b403ea4269f58d69661acfc113` |

Atomics are conditional. `__STDC_NO_ATOMICS__` covers atomic types, the `_Atomic` qualifier,
and `<stdatomic.h>` under *Conditional feature macros* §6.10.10.4p1, *Atomic type specifiers*
§6.7.3.5p2, *Type qualifiers* §6.7.4.1p3, and *Atomics* §7.17.1p2. The required semantic
and diagnostic rules below apply on configurations that support atomic types. Check that
precondition before counting negative results. The core fixtures are header-free.
The hosted fixture exercises `<stdatomic.h>`, which is outside the freestanding minimum
in *Conformance* §4p7.

| Fixture | Requirement and N3220 clause |
| --- | --- |
| `atomic-types.accept.c` | *Types* §6.2.5p32, *Atomic type specifiers* §6.7.3.5p4 and *Type qualifiers* §6.7.4.1p6 give the specifier and qualifier forms compatible atomic types and preserve `const volatile` on the atomic type. *Lvalues, arrays, and function designators* §6.3.2.1p2 and *Generic selection* §6.5.2.1p2–3 observe the non-atomic loaded type without evaluating the expression. *Typeof specifiers* §6.7.3.6p4–5 distinguishes the preserved and stripped types. |
| `array-specifier.reject.c` | *Atomic type specifiers* §6.7.3.5p3 forbids an array operand, even via a typedef. |
| `function-specifier.reject.c` | §6.7.3.5p3 forbids a function type operand, even via a typedef. |
| `qualified-specifier.reject.c` | §6.7.3.5p3 forbids a qualified operand. `atomic-types.accept.c` separately qualifies the resulting atomic type. |
| `nested-specifier.reject.c` | §6.7.3.5p3 forbids an already atomic operand hidden by a typedef. |
| `core-operations.run.c` | *Initialization* §6.7.11p9 and §7.17.2p3 establish valid initial states. *Lvalues, arrays, and function designators* §6.3.2.1p2 loads the value used to initialize the second object. *Representations of types* §6.2.6.1p9, *Simple assignment* §6.5.17.2p1, *Compound assignment* §6.5.17.3p4 and *Postfix increment and decrement operators* §6.5.3.5p2 govern the stores and read-modify-write operations. The increments are in range, and the snapshot of the first load stays independent of the source object. |
| `hosted-operations.run.c` | §7.17.2.1p2 and §7.17.6p1 give initialization and the `atomic_uint` type. §7.17.7.1p2, §7.17.7.2p2–3, §7.17.7.3p2–3 and §7.17.7.5p3–4 govern the stored and returned values for load, store, exchange and fetch-add with valid explicit orders. §7.17.8p4, §7.17.8.1p2–3 and §7.17.8.2p2 give the flag's initial, set and cleared states. |

*Diagnostics* §5.1.1.3p1 requires at least one diagnostic for a translation unit with a syntax
or constraint violation. Each rejection fixture isolates one constraint. The runtime checks
test observable values in one thread. Ordering, lock-free, object representation and
cross-compiler ABI measurements remain in [#3423].

## Measurements

On x86-64 Linux both GCC 16.2.0 and Clang 23.1.6 pass all seven cases in strict C23 mode.
Each accepts one syntax case, diagnoses the four marked declarations, and builds and runs
both execution cases. Both executions also return zero at `-O2` on each peer. With
`-ffreestanding -fsyntax-only`, both accept the two header-free positive sources and diagnose
the four constraints. Both report `__STDC_HOSTED__` as `0` in that profile.

Neither hosted peer defines `__STDC_NO_ATOMICS__`. With `<stdatomic.h>` included in strict C23
mode, GCC reports `__STDC_VERSION_STDATOMIC_H__` as `202311L` and Clang leaves it undefined
in the tested toolchain. §7.17.1p3 specifies that macro. The hosted fixture checks operations
separately from the header version. Library integration is tracked in [#3424].

In a separate strict C++26 witness both peers diagnose
`std::atomic<unsigned int> snapshot = source;` for an atomic `source` because its copy
constructor is deleted. Both accept `std::atomic<unsigned int> snapshot = source.load();`.
The C fixture loads `source` through lvalue conversion when it initializes `snapshot`.

The existing YCXX build `ebc3a61ed` reports five syntax cases and two execution cases
unsupported. Native implementation and verification are tracked in [#3423]. Eligibility
in the shared test runner is tracked in [#3434].

```sh
tools/test --cxx gcc --require-oracles --no-state -j 1 core own/c23/atomic
tools/test --cxx clang --require-oracles --no-state -j 1 core own/c23/atomic
tools/test --cxx ycxx --no-state -j 1 core own/c23/atomic
```

[#3423]: https://github.com/yrashk/ycxx/issues/3423
[#3424]: https://github.com/yrashk/ycxx/issues/3424
[#3425]: https://github.com/yrashk/ycxx/issues/3425
[#3434]: https://github.com/yrashk/ycxx/issues/3434
