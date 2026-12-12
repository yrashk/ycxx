# C23 translation phase 2

These tests exercise the immediately adjacent backslash and newline rule in
WG14 N3096 and N3220 §5.1.1.2 phases 2 and 3. `__LINE__` uses the presumed
number of the source line under N3096 §6.10.9.1 and N3220 §6.10.10.2.

| Fixture | Expected preprocessing behavior |
| --- | --- |
| `adjacent.pp.c` | Build a macro identifier across a splice, preserve the first of two backslashes to form a string escape, and form a block-comment opener across a splice. The declaration following the comment keeps physical line 10. |
| `space-before-newline.pp.c` | A tab separates the backslash and newline on line 1 of the included header. The comment closes at line 4, leaving only the declaration on line 5. |
| `space-before-newline.pp.cpp` | The same included bytes close the comment across the whitespace splice under C++26 [lex.phases]. Declarations on lines 3 and 5 both survive. |

`space-before-newline.h` intentionally ends its first line with backslash,
tab and newline. Trimming the tab changes the C23 result.

GCC 16.2.0 and Clang 23.1.6 both matched the adjacent case in C23 and C++26
under `-pedantic-errors`. Both matched the whitespace case's C++26 tokens
and produced those tokens in C23 as an extension. GCC produced no diagnostic
for this comment. Clang warned about the separated backslash and about the
comment ending across the splice at the included header's first line.
The C23 case has an explicit peer XFAIL, which preserves the specification
expectation and denominator. YCXX matches the C++26 control. Native C23
preprocessing and compatibility coverage are pending in [#3418].

From the repository root, with either pinned C compiler assigned to `cc`:

```sh
phase2=tests/own/c23/preprocess/phase2
"$cc" -x c -std=c23 -pedantic-errors -E -P "$phase2/adjacent.pp.c"
"$cc" -x c++ -std=c++26 -pedantic-errors -E -P "$phase2/adjacent.pp.c"
"$cc" -x c -std=c23 -pedantic-errors -E -P "$phase2/space-before-newline.pp.c"
"$cc" -x c++ -std=c++26 -pedantic-errors -E -P "$phase2/space-before-newline.pp.cpp"
```

[#3418]: https://github.com/yrashk/ycxx/issues/3418
