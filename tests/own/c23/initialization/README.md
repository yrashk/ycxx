# C23 initialization

ISO/IEC 9899:2024 is the conformance target. These fixtures use the overlapping rules in
WG14 N3096 §6.7.10 and N3220 §6.7.11. N3220 is the early C2y cross-reference used for the
clause numbers below. Published text reconciliation is tracked in [#3425].
[ISO/IEC 9899:2024](https://www.iso.org/standard/82075.html) · [WG14 N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) · [WG14 N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

The N3096 PDF SHA-256 is `a1262b7d5d2ab0e496e94cb0fe6fab7ec511f29e6aeee669b2d1b16020f30fe4`.
The N3220 PDF SHA-256 is `bccd974cd9d0227c282c9557e12e29c90df115b403ea4269f58d69661acfc113`.

| Fixture | Requirement and N3220 clause |
| --- | --- |
| `empty-initializer.run.c` | *Initialization* §6.7.11p1–2,p11–12 permits `{}` and applies recursive default initialization to scalar, pointer, array, and record objects. Check arithmetic zero and null pointer values in automatic and static objects through their declared types. |
| `array-designators.run.c` | §6.7.11p7,p18–20,p22 permits a constant subscript within the array. The positional initializer after `[3]` initializes element 4. The later `[1]` starts a separate designation, and omitted elements are zero. |
| `aggregate-designators.run.c` | §6.7.11p5,p8,p18–22 resolves a nested member and array designation from its current object, resumes with the next nested member, and default-initializes omitted subobjects. *Constant expressions* §6.6p9,p11 permits the address of the static object. The program checks that link before using it to write the object. |
| `empty-incomplete-array.reject.c` | §6.7.11p4 disallows an empty initializer for an array of unknown size. A separate control designates element 2 in a nonempty list, completing the size as 3 under §6.7.11p23. |
| `nonconstant-array-designator.reject.c` | §6.7.11p7 requires an integer constant expression for the subscript. The automatic array has fixed size, and the subscript names a function parameter. |
| `out-of-bounds-designator.reject.c` | §6.7.11p3 excludes initializers for objects outside the entity. The constant subscript equals the declared bound. |
| `unknown-member-designator.reject.c` | §6.7.11p8 requires a member of the current structure or union type. |

All execution fixtures have fixed, bounded arrays and observe declared values. *Diagnostics*
§5.1.1.3p1 requires at least one diagnostic for a translation unit with a syntax or constraint
violation. Each rejection fixture isolates one constraint. §6.7.11p4 restricts variable length
array initializers to `{}`. An unknown-size array uses a nonempty initializer to infer a bound.
Automatic VLA availability and native VLA initialization are tracked in [#3422].

## Measurements

On x86-64 Linux GCC 16.2.0 and Clang 23.1.6 each passed all seven cases under
`-std=c23 -pedantic-errors`. All three executable checks also passed at `-O2` on each peer.
Four matching syntax controls accepted an inferred bound, constant local subscript,
in-bounds subscript, and valid member name. Changing the positional destination expectation,
the nested member expectation, or a zero-initialized value made both peer executables fail.

Both peers accept the empty unknown-size array as a zero-length array extension with
`-std=c23` or `-std=gnu23` without `-pedantic-errors`. In strict C23 GCC points to the
declarator and Clang points to the initializer on the same marked line. Separate probes
showed both accept an empty initializer for a VLA and diagnose a nonempty designated
initializer. Both diagnose the empty initializer fixture in strict C17. Both execute it
in strict C++26 and diagnose the nested designators there. These probes have a separate
denominator from the seven corpus cases.

YCXX `27e36fa69` reports four syntax cases and three execution cases unsupported. Native
initialization is tracked in [#3421], and the C fixture runner in [#3434].

```sh
tools/test --cxx gcc --require-oracles --no-state -j 1 core own/c23/initialization
tools/test --cxx clang --require-oracles --no-state -j 1 core own/c23/initialization
tools/test --cxx ycxx --no-state -j 1 core own/c23/initialization
```

[#3421]: https://github.com/yrashk/ycxx/issues/3421
[#3422]: https://github.com/yrashk/ycxx/issues/3422
[#3425]: https://github.com/yrashk/ycxx/issues/3425
[#3434]: https://github.com/yrashk/ycxx/issues/3434
