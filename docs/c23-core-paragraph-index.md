# C23 core paragraph index

The index locates every printed numbered paragraph in clauses 4, 5 and 6
of the pinned WG14 drafts. The two drafts retain independent addresses and
counts. [Paragraph index](c23-core-paragraphs.tsv)

| Clause | N3096 | N3220 |
| --- | ---: | ---: |
| 4 Conformance | 9 | 10 |
| 5 Environment | 124 | 133 |
| 6 Language | 995 | 1,012 |
| Total | 1,128 | 1,155 |

The stable ID names the draft, clause and printed paragraph number, as in
`N3096:6.3.2.2p1`. Rows are in PDF order, first N3096 and then N3220. A
moved paragraph keeps each address from its own draft. Every row is a locator
only. Evidence mapping and requirement assessment remain separate work in
the independent C23 test corpus. [#3425](https://github.com/yrashk/ycxx/issues/3425)

The role column labels each marker as numbered text, note or example. The
three counts are 901, 43 and 184 for N3096, and 911, 53 and 191 for N3220.
Numbered examples have physical addresses in this file. The separate printed
example catalogue tracks the test interpretation and preparation of individual
examples, including cases with more than one example per paragraph.
The clause inventory aggregates fixture references at the clause level.
Those inventories retain their own counts.
[#3800](https://github.com/yrashk/ycxx/pull/3800) · [#3835](https://github.com/yrashk/ycxx/pull/3835)

The marker set covers split paragraphs, which appear once at their printed
marker. It excludes contents entries, running headers and footers, and
unnumbered prose, grammar productions, tables, displays and footnotes. A
locator interval can span such material before the next marker or heading.
Those bytes provide source context. The separate inventory and assessment
are part of the independent C23 corpus. [#3425](https://github.com/yrashk/ycxx/issues/3425)

ISO/IEC 9899:2024, edition 5, governs C23. N3220 is an early C2y
working draft. Its addresses and changes need published-edition reconciliation
before use as C23 requirements. [Public draft provenance and PDF pins](design/c23.md#references-and-provenance)

## Verify or regenerate

Place the original WG14 PDFs from the design references in the local
specification cache as `build/spec-cache/n3096.pdf` and
`build/spec-cache/n3220.pdf`. The tool also accepts explicit paths to existing
cache copies. It runs offline and checks both PDF hashes before extraction.

~~~sh
tools/check-c23-core-paragraph-index \
  --n3096 build/spec-cache/n3096.pdf \
  --n3220 build/spec-cache/n3220.pdf
~~~

Add `--index PATH` to verify a different index file. Add `--emit` to generate
the canonical TSV on standard output instead. Verification reconstructs all
rows and compares exact bytes. A missing, duplicate, reordered or altered
row fails verification.
The standalone tool requires Python 3 and Poppler's `pdftotext`. Poppler
25.03.0 produced the pinned UTF-8 layout hashes.

PDF pages and layout lines start at 1. Byte offsets start at 0 in the full
LF-delimited Poppler layout for that draft. The marker hash covers the first
raw line, including its LF. The interval hash covers the half-open range from
that line to the next paragraph marker or heading, including interior page
breaks. The tool checks the body headings against the contents, verifies
sequential paragraph numbers within each heading and checks each page's
numeric marker sequence against a second extraction of PDF word coordinates.
