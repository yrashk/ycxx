# C23 scalar type specifiers

The scalar spelling checks use generic associations to distinguish type
identity from representation. In particular, all three character types are
distinct regardless of their representation. `long double` remains distinct
from `double` on targets that use the same representation for both. Taking
the address of the qualified object preserves the qualifiers through the
controlling expression's conversions.

| Fixture | Requirement | N3096 | N3220 |
| --- | --- | --- | --- |
| `scalar-spellings.accept.c` | The permitted multisets for real scalar types and `void` select their canonical types. Specifier order is immaterial. `bool` and `_Bool` name the same type. | §§6.2.5, 6.4.1, 6.5.1.1, 6.7.2 | §§6.2.5, 6.4.1, 6.5.2.1, 6.7.3.1 |
| `duplicate-qualifiers.accept.c` | Repeating `volatile` and `const` preserves both qualifications exactly once. Qualifiers can occur between the type specifiers. | §§6.5.1.1, 6.7.2, 6.7.3 | §§6.5.2.1, 6.7.3.1, 6.7.4.1 |
| `conflicting-sign.reject.c` | `unsigned` and `signed` cannot occur together. | §6.7.2 | §6.7.3.1 |
| `duplicate-base.reject.c` | Repeated `int` is invalid even with an intervening qualifier. | §6.7.2 | §6.7.3.1 |
| `floating-and-integer.reject.c` | `float` and `int` cannot occur together. | §6.7.2 | §6.7.3.1 |
| `too-many-longs.reject.c` | The third `long` makes an invalid multiset even with intervening specifiers. | §6.7.2 | §6.7.3.1 |

GCC 16.2.0 and Clang 23.1.6 both accepted the two positive files and
diagnosed the same token column in each of the four rejects using
`-x c -std=c23 -pedantic-errors -fsyntax-only`. GCC accepted duplicate
qualifiers silently. Clang warned on the duplicate `const` and `volatile`
specifiers at columns 37 and 48, without changing acceptance.

Native measurements depend on the scalar normalization in [#3445], C
declaration handling in [#3420], and `_Generic` in [#3421].

[#3445]: https://github.com/yrashk/ycxx/issues/3445
[#3420]: https://github.com/yrashk/ycxx/issues/3420
[#3421]: https://github.com/yrashk/ycxx/issues/3421
