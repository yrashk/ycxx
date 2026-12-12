# C23 variably modified types

WG14 N3220 §6.7.7.3p4, *Array declarators*, makes variable length arrays
with automatic storage duration conditional. §6.10.10.4p1, *Conditional
feature macros*, gives `__STDC_NO_VLA__` that meaning and explicitly
requires adjusted array parameter declarations. Variably modified types,
including typedefs and pointers to VLAs, remain required. The two
required run cases create no automatic VLA object.
[WG14 N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

| Fixture | Facility | Requirement and N3220 clause |
| --- | --- | --- |
| `adjusted-matrix-parameter.run.c` | Required | *Array declarators* §6.7.7.3p4–5 and *Function declarators* §6.7.7.4p6,p11,p14 permit `[*]` in the prototype and adjust the definition's outer qualified `static` array parameter to a pointer. Both arguments provide the promised row extent. *Function definitions* §6.9.2p11 and *The sizeof and alignof operators* §6.5.4.4p2 provide the dynamic row size. The two fixed backing matrices yield totals 41 and 156 through *Array subscripting* §6.5.3.2p2. |
| `typedef-bound-evaluation.run.c` | Required | *Type definitions* §6.7.9p3 evaluates the bound each time execution reaches the typedef. *Array declarators* §6.7.7.3p2,p5 permits a static pointer to that array type and preserves the declared bound. *The sizeof and alignof operators* §6.5.4.4p2–3 distinguishes a size-affecting `sizeof` bound evaluation from the unevaluated `alignof` bound. |
| `file-scope-vm-pointer.reject.c` | Required | *Array declarators* §6.7.7.3p2 restricts variably modified identifiers to block or function prototype scope with no linkage. Diagnose the declared pointer at file scope. |
| `goto-into-vm-typedef.reject.c` | Required | *The goto statement* §6.8.7.2p1 prohibits a jump into the scope of an identifier with variably modified type, including the typedef in this fixture. Diagnose the jump. |
| `static-vla-object.reject.c` | Required | *Array declarators* §6.7.7.3p2 prohibits a VLA object with static storage duration. Diagnose the array declaration. |
| `vm-record-member.reject.c` | Required | *Structure and union specifiers* §6.7.3.2p11 prohibits a variably modified member type. Diagnose the pointer member. |
| `automatic-vla-scope-exits.run.c` | Conditional | *Storage durations of objects* §6.2.4p7 starts the VLA lifetime at its declaration and ends it on leaving its scope. Inner arrays leave scope through `continue`, `break`, and an outward `goto`. The outer array stays live across those exits and calls. See *The goto statement* §6.8.7.2p1, *The continue statement* §6.8.7.3p2, and *The break statement* §6.8.7.4p2. |

The runtime bounds are positive and small. Each accessed array element
has an initialized value and is read during its lifetime. The `sizeof`
check uses a bound that changes the result. The scope fixture observes
values and control flow. Measurements of stack use belong to [#3422].

## Measurements

On x86-64 Linux, GCC 16.2.0 and Clang 23.1.6 each reported seven passes
through the C23 runner in [#3434]. Each passed the three runs and diagnosed
the marked lines of all four rejects under `-std=c23 -pedantic-errors`.
Both predefined `__STDC_VERSION__` as `202311L` and left `__STDC_NO_VLA__`
undefined. Both also rejected the otherwise valid typedef-bound fixture
at line 3 under strict C++26, where [dcl.array] requires a constant bound.
The macro and C++ controls have separate observations from the seven
C23 fixture results.

Existing YCXX reports all seven cases unsupported, with four awaiting
`c23-syntax` and three awaiting `c23-run`. When the applicable native
stages are implemented, automatic VLA storage requires its own capability
decision in [#3422]. The optional fixture demands that facility instead of
returning success under `__STDC_NO_VLA__`.

Run the scoped corpus after activating the pinned toolchains.

```sh
tools/test --cxx gcc --require-oracles --no-state -j 1 core own/c23/variably-modified
tools/test --cxx clang --require-oracles --no-state -j 1 core own/c23/variably-modified
tools/test --cxx ycxx --no-state -j 1 core own/c23/variably-modified
```

[#3422]: https://github.com/yrashk/ycxx/issues/3422
[#3434]: https://github.com/yrashk/ycxx/issues/3434
