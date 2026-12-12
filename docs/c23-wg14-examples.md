# C23 draft example catalogue

ISO/IEC 9899:2024 is the normative standard. The catalogue records the
182 explicit example groups in sections 5.1 and 6 of the April 2023 WG14
N3096 draft. Reconciliation with the published edition remains open. N3220
is an early C2y draft and supplies cross-references for the selected
historical excerpts. [Published edition](https://www.iso.org/standard/82075.html) · [N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) · [N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf)

| N3096 section | Example groups |
| --- | ---: |
| 5.1 Conceptual models | 8 |
| 6.2 Concepts | 3 |
| 6.3 Conversions | 1 |
| 6.4 Lexical elements | 14 |
| 6.5 Expressions | 24 |
| 6.7 Declarations | 87 |
| 6.8 Statements and blocks | 6 |
| 6.9 External definitions | 4 |
| 6.10 Preprocessing directives | 35 |
| **Total across 66 sections** | **182** |

The denominator counts printed markers. One marker can introduce several
independent examples, a mixture of valid and invalid fragments, or prose.
Unmarked illustrations, section 5.2, chapter 7, and annexes fall outside
this catalogue. The independent C23 clause-to-test inventory and its
compiler observations are maintained separately under [#3425](https://github.com/yrashk/ycxx/issues/3425).

## Provenance and dispositions

Each row of [the catalogue](c23-wg14-examples.tsv) has a stable ID containing
the draft, clause, paragraph, and example number when printed. The physical
PDF page and one-based layout-text line range locate the print. The marker
and interval hashes use the exact UTF-8 output of
`pdftotext -layout -enc UTF-8`, including line endings. A range ends just
before the next example marker or section heading. An interval can include
continued paragraphs, footnotes, or page furniture. A subsequent runnable
fixture must record which verbatim fragment it selects and any harness
edits separately.

The authored `form`, `check`, `applicability`, and `note` fields describe
what evidence a group can support. Example forms include standalone
translations, contextual fragments, alternative cases, and resource
fixtures. Checks distinguish required diagnostics from recommended
warnings, defined observations from illustrative undefined behavior,
and fixed token results from unspecified alternatives. Applicability
records conditional facilities, implementation choices and external
dependencies. It also flags unresolved wording where a verdict would
require checking the published standard.

## Historical evidence

The `historical` field records retained evidence, and
`unmeasured` means this catalogue has no group-level observation.
Three groups have adapted historical fixtures and one has a partial
fixture. A fifth group has a recorded earlier implementation blocker.
There are zero verified current YCXX group passes.

| N3096 ID | N3220 cross-reference | Selected historical check |
| --- | --- | --- |
| `N3096:6.7.2.3p8:EXAMPLE-2` | 6.7.3.4 p8 example 2 | Only the anonymous typedef redeclaration in a group of invalid tag and typedef redeclarations |
| `N3096:6.7.8p4:EXAMPLE-1` | 6.7.9 p4 example 1 | Join the printed typedef and declaration blocks for syntax checking |
| `N3096:6.10.3.5p3:EXAMPLE-1` | 6.10.4.5 p3 example 1 | Supply a local nonempty resource and check exit zero after `limit(0)` |
| `N3096:6.10.4.3p4:EXAMPLE` | 6.10.5.3 p4 example | Check the final preprocessing tokens of the pasted-token example |

On x86-64 Linux, the historical standalone runner at `921bf06328af`
recorded four fixture passes each with GCC 16.2.0 and Clang 23.1.6.
YCXX `336a85343` reported all four unsupported and executed none.
These are archived fixture results, including a partial projection.

For `N3096:5.1.1.3p2:EXAMPLE`, both pinned peers accept each declaration
alone and diagnose the conflict between `char i;` and `int i;` on the
second line. On x86-64 Linux, cold YCXX `6bb569de6` accepts `int i;` and
reports unsupported syntax for `char i;`, both alone and in the printed
example. That earlier rejection leaves the intended diagnostic
unverified in the spec, GCC and Clang profiles. [Issue and audit scope](https://github.com/yrashk/ycxx/issues/3772)

## Validate with the pinned draft

With Python 3.9+ and Poppler 25.03.0, use a local copy of N3096.

```sh
tools/check-c23-example-inventory /path/to/n3096.pdf
tools/check-c23-example-inventory /path/to/n3096.pdf --emit > /tmp/c23-wg14-examples.tsv
cmp docs/c23-wg14-examples.tsv /tmp/c23-wg14-examples.tsv
```

The tool checks the PDF's SHA-256 and sends those same bytes to Poppler.
It verifies the resulting layout-text SHA-256, then checks ordered
identities, locations and raw hashes. `--emit` regenerates provenance to
stdout and carries over the authored dispositions by ID. Missing,
duplicate and unexpected IDs fail in both modes. The tool runs offline
and uses no compiler. The PDF and text are local inputs.

| Pinned input | SHA-256 |
| --- | --- |
| N3096 PDF | `a1262b7d5d2ab0e496e94cb0fe6fab7ec511f29e6aeee669b2d1b16020f30fe4` |
| N3096 raw layout text | `87afd2c2d1b4b97640ab649ea035cc16e536128487a47f23326be3fa4485bd49` |
| N3220 PDF used for the four historical cross-references | `bccd974cd9d0227c282c9557e12e29c90df115b403ea4269f58d69661acfc113` |
