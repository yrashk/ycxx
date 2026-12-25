# C23 bit-precise integers

The fixtures use C23 rules shared by N3096 and the N3220 early C2y
cross-reference. The type constraint in §6.7.3.1p4 requires widths of at
least 2 for signed `_BitInt` and at least
1 for unsigned `_BitInt`. §5.2.5.3.2p1, *Characteristics of integer types
`<limits.h>`*, requires that `BITINT_MAXWIDTH` be at least `ULLONG_WIDTH`.
The advertised maximum is implementation-defined. The limit tests use the
target's C23 `<limits.h>` and probe syntax with pointer declarations.
[WG14 N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) · [WG14 N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

| Fixture | Requirement and N3220 clause |
| --- | --- |
| `minimum-widths.run.c` | *Types* §6.2.5p5,p8,p11 and *Type specifiers* §6.7.3.1p4 give distinct minimum-width signed and unsigned types. *Integer types* §6.2.6.2p2 gives the signed minimum value. The signed result stays in range and the one-bit unsigned sum wraps to zero. |
| `literal-suffix-type.accept.c` | *Integer constants* §6.4.4.2p1,p6 determines the smallest fitting width, including a sign bit for `wb` and `WB`. The checks cover decimal, hexadecimal and binary spellings, and an unsigned marker on either side of the bit-precise suffix. |
| `promotions-and-conversions.run.c` | *Boolean, characters, and integers* §6.3.1.1p1–2 and *Unary arithmetic operators* §6.5.4.3p2,p4 preserve the bit-precise type, while the `signed char` control promotes to `int`. *Bitwise shift operators* §6.5.8p3 preserves the left operand's bit-precise type. *Usual arithmetic conversions* §6.3.1.8p1 chooses the common type in mixed-width, mixed-signedness and ordinary `int` operations. *Signed and unsigned integers* §6.3.1.3p2 and *Types* §6.2.5p11 give the unsigned conversion and wrapping results. |
| `advertised-limit.accept.c` | *Characteristics of integer types `<limits.h>`* §5.2.5.3.2p1 and *Type specifiers* §6.7.3.1p4 permit both `ULLONG_WIDTH` and `BITINT_MAXWIDTH`. *Boolean, characters, and integers* §6.3.1.1p1 gives an equal-width standard integer greater rank. Under *Usual arithmetic conversions* §6.3.1.8p1, `int` and an equal-width unsigned `_BitInt` use `unsigned int` as their common type. |
| `signed-width-one.reject.c` and `unsigned-width-zero.reject.c` | *Type specifiers* §6.7.3.1p4 disallows the respective width below the minimum. |
| `nonconstant-width.reject.c` | *Type specifiers* §6.7.3.1p4 requires an integer constant expression for the width. |
| `above-advertised-limit.reject.c` | *Type specifiers* §6.7.3.1p4 disallows a width above the implementation's maximum. The test derives that bound from `<limits.h>`. |

The `_Generic` controls observe exact result types without evaluating the
controlling expressions under *Generic selection* §6.5.2.1p2–3. Runtime
checks separately exercise representable signed results and unsigned
modular arithmetic. *Diagnostics* §5.1.1.3p1 requires a diagnostic for each
invalid translation unit used here.

## Measurements

GCC 16.2.0 and Clang 23.1.6 each pass all eight cases with
`-std=c23 -pedantic-errors` on x86-64 Linux. Each accepts two syntax
cases, diagnoses four constraint violations on the marked lines, and
builds and runs two cases with exit zero. The peers select different
columns for the width diagnostics. Existing YCXX reports six cases
unsupported for `c23-syntax` and two unsupported for `c23-run`.

Separate macro probes expanded `INT_WIDTH` to 32 and `ULLONG_WIDTH` to 64
on each peer. GCC advertised `BITINT_MAXWIDTH` 65535 and Clang advertised
8388608. Both accepted their own maximum and diagnosed that width plus
one. These observations describe syntax on the tested target and compiler
configurations.

Both peers diagnosed a separate `_BitInt(3)` type probe in strict C++26.
Clang identified it as a C++ extension and accepted it without
`-pedantic-errors`. GCC expected a type specifier in both invocations.
YCXX's C++29 proposal is tracked in [#1966]. Native C23 type, arithmetic
and target measurements remain under [#3423]. C23 limits-header integration
is tracked in [#3424], and the shared C fixture runner in [#3434].

```sh
tools/test --cxx gcc --require-oracles --no-state -j 1 core own/c23/bit-precise
tools/test --cxx clang --require-oracles --no-state -j 1 core own/c23/bit-precise
tools/test --cxx ycxx --no-state -j 1 core own/c23/bit-precise
```

[#1966]: https://github.com/yrashk/ycxx/issues/1966
[#3423]: https://github.com/yrashk/ycxx/issues/3423
[#3424]: https://github.com/yrashk/ycxx/issues/3424
[#3434]: https://github.com/yrashk/ycxx/issues/3434
