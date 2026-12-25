# C23 preprocessing identifiers

The fixtures use the pinned WG14 N3096 and N3220 rules in §6.4.2.1 for
identifier characters and normalization and §6.4.3 for universal character
names. Macro replacement uses N3096 §6.10.4 and N3220 §6.10.5.

| Fixture | Expected behavior |
| --- | --- |
| `identifier-token-forms.pp.c` | A spelled universal character name and the corresponding UTF-8 source character give the same identifier token. U+2118 is allowed at the start. U+0301 and U+00B7 are allowed after the start. |
| `macro-identifier-equivalence.pp.c` | A macro expands whether its identifier is defined and used with UTF-8 or universal character names. An identifier with an added suffix is a different token and stays unexpanded. |

The examples use NFC spellings. In particular, `q` followed by U+0301 has
no precomposed equivalent. Raw source characters rely on the tested UTF-8
source mapping.

With `-x c -std=c23 -pedantic-errors -E -P`, GCC 16.2.0 printed the
non-ASCII identifier characters as `\U` escapes. Clang 23.1.6 printed
UTF-8. Both produced the expected tokens through the runner in [#3434]
and accepted both fixtures with `-fsyntax-only`. YCXX native coverage
follows [#3418].

[#3418]: https://github.com/yrashk/ycxx/issues/3418
[#3434]: https://github.com/yrashk/ycxx/issues/3434
