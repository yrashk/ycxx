# C23 preprocessing fixtures

`PP-EXPECT` records the ordered C preprocessing tokens for each positive case.
The missing-resource case marks a required diagnostic at the `#embed`
directive. The fixtures use the C23 rules shared by the pinned public WG14
drafts. [N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) · [N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

| Fixture | Requirement | N3096 | N3220 |
| --- | --- | --- | --- |
| `phase3/operator-word-macros.pp.c` | The eleven operator spellings that `<iso646.h>` provides as macros are ordinary macro identifiers in a source that supplies its own definitions. | §§6.4, 6.4.1, 6.10.4 | §§6.4, 6.4.1, 6.10.5 |
| `phase3/literal-boundaries.pp.c` | `R` and `u8R` are identifiers before an ordinary string token. An identifier immediately after a string, character, or `u8` string token expands independently. | §§6.4, 6.4.4.4, 6.4.5 | §§6.4, 6.4.4.5, 6.4.5 |
| `phase3/scope-punctuator.pp.c` | Both a source `::` and a paste of two `:` tokens produce the same C23 punctuator in an attribute token. | §§6.4.6, 6.7.12.1, 6.10.4.3 | §§6.4.6, 6.7.13.2, 6.10.5.3 |
| `phase3/digraph-boundary.pp.c` | `%:` introduces the directive and `%:%:` pastes tokens. Longest matching splits `<::` as `<:` followed by `:`, so pasting the last `:` with `>` produces `:>`. | §§6.4, 6.4.6, 6.10.4.3 | §§6.4, 6.4.6, 6.10.5.3 |
| `embed/status.pp.c` | `__has_embed` reports missing, empty, nonempty and present-with-zero-limit statuses, using the mandatory macro values 0, 2, 1 and 2. | §§6.10.1, 6.10.3.2, 6.10.9.1 | §§6.10.2, 6.10.4.2, 6.10.10.2 |
| `embed/resource-bytes.pp.c` | The nonempty resource contributes two array elements between prefix and suffix tokens. `if_empty` replaces the directive for both a zero-length file and a nonempty file with `limit(0)`. | §§6.10.3.1–6.10.3.5 | §§6.10.4.1–6.10.4.5 |
| `embed/missing-resource.reject.c` | The direct `#embed` of an unavailable resource violates a directive constraint and requires a diagnostic. | §§5.1.1.3, 6.10.3.1 | §§5.1.1.3, 6.10.4.1 |

`embed/payload.txt` contains the ASCII bytes `AZ` (65 and 90) with no trailing
newline. `embed/empty.txt` has length zero. The named absent resource is never
provided by the fixture. The byte and resource-search observations below apply
to the tested x86-64 Linux configuration.

## Independent compiler observations

On 2026-12-08, GCC 16.2.0 and Clang 23.1.6 each matched all six positive
token streams and diagnosed the missing resource exactly once on line 2 in
both preprocessing and syntax-only invocations. Resource output whitespace
differs. GCC prints the lists on separate lines and Clang prints them inline.
GCC's diagnostic says `No such file or directory` and Clang's says `file not
found`. Clang prints the closing initializer tokens during recovery while
GCC stops after its opening brace. The check for the reject case uses the
exit status and diagnostic location.

To reproduce the raw observations with either pinned C driver in `cc`, run
from the repository root:

```bash
for fixture in tests/own/c23/preprocess/{phase3,embed}/*.pp.c; do
    "$cc" -x c -std=c23 -pedantic-errors -E -P "$fixture"
done
"$cc" -x c -std=c23 -pedantic-errors -E -P \
    tests/own/c23/preprocess/embed/missing-resource.reject.c
"$cc" -x c -std=c23 -pedantic-errors -fsyntax-only \
    tests/own/c23/preprocess/embed/missing-resource.reject.c
```

Native YCXX evidence and compatibility coverage remain pending in
[#3418](https://github.com/yrashk/ycxx/issues/3418) and
[#3425](https://github.com/yrashk/ycxx/issues/3425).
