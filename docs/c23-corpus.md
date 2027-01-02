# C23 corpus and clause inventory

ISO/IEC 9899:2024, edition 5, is normative for C23. The two pinned public drafts
provide clause locators for the initial cases.
[ISO edition](https://www.iso.org/standard/82075.html) · [C23 design references](design/c23.md)

| Public draft | Date | PDF SHA-256 |
| --- | --- | --- |
| [WG14 N3096](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf) | 2023-04-01 | `a1262b7d5d2ab0e496e94cb0fe6fab7ec511f29e6aeee669b2d1b16020f30fe4` |
| [WG14 N3220](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3220.pdf) | 2024-02-22 | `bccd974cd9d0227c282c9557e12e29c90df115b403ea4269f58d69661acfc113` |

WG14 lists N3220 as an early C2y draft. Its numbering supplies public locators
for the inventory. Both drafts give the same expected outcomes for the initial
fixtures. The clause numbers differ, including those for hosted execution,
function calls and declarators, statements, and predefined macros. The table
gives both draft references. Confirm C23 requirements against the published
edition and record applicable WG14 resolutions separately.
The C23 issue list has no resolution that changes an initial fixture expectation.
[WG14 project list](https://www.open-std.org/jtc1/sc22/wg14/www/projects) · [WG14 C23 issues](https://www.open-std.org/jtc1/sc22/wg14/issues/c23/summary.html)

## Machine-readable clause inventory

The [TOML inventory](c23-clauses.toml) lists all 146 N3220 chapter 6 leaf
sections, the 21 chapter 5 leaves, and clause 4. It also records six parent
sections with their own text, including lexical tokenization and the main macro
replacement rules. A parent entry covers its own text only. The published
edition reconciliation and the broader defect-resolution audit remain pending.

- `id` is the section number in the pinned draft. The pair `WG14 N3220` and
  `id` is stable. A published-edition mapping can be added alongside it.
- `owner` and optional `related` give existing ycxx issue numbers. The
  `owners` table names their scopes. The corpus issue is
  [#3425](https://github.com/yrashk/ycxx/issues/3425), and its first single-TU
  runner work is [#3434](https://github.com/yrashk/ycxx/issues/3434).
- `tags` flag a known conditional provision, implementation-defined choice,
  unspecified outcome, locale dependency, library-provider dependency, notation,
  or future language direction. Tags may apply to only part of a clause. For
  instance, the automatic-storage VLA provision is conditional and adjusted
  array parameters are required. An omitted tag leaves the classification open.
- `tests` lists canonical fixture IDs relative to `tests/own/c23/` using
  forward slashes and no dot or parent components. Fixture IDs resolve
  directly to corpus files or multi-source case directories with at least one
  regular C source. A test reference records a specific exercised requirement.
  Multiple references to
  one fixture still count as one fixture. With no reference, the clause has
  zero mapped fixtures in this inventory.
- Schema version 1 lists the three native targets and the `spec`, `gcc`, and
  `clang` compatibility profiles exactly once. Coverage defaults to
  `pending` across that matrix and `observations` is an empty array.
  Oracle evidence and driver eligibility results do not establish YCXX clause
  support. A rejection result also needs a positive control that reaches the
  prerequisite language feature before it establishes clause coverage.

Validate the IDs, headings, issue owners and fixture references using Python
3.11+, `pdftotext`, and a local copy of the pinned N3220 PDF.

```sh
tools/check-c23-clause-inventory /path/to/n3220.pdf
```

The check reads the headings directly from the pinned PDF and reports missing,
duplicate, or unexpected IDs. It verifies inventory completeness against that
draft. Native fixture outcomes are recorded separately. Run
`tools/check-c23-clause-inventory --selftest` to check schema and fixture ID
validation without a PDF.

## Standalone corpus

The [standalone runner][#3502] discovers C23 cases and C++26 controls
under `tests/own/c23`. Each case needs its corresponding
[compiler stage](TESTING.md#independent-c23-fixtures) enabled to run on YCXX.
Use the exact-revision driver report for counts. The inventory also lists
[structure workload inputs](#structure-and-callback-workloads) and
`procedural/mixed` ([#4082]) separately.

At [`69b442d9c`](https://github.com/yrashk/ycxx/actions/runs/53276444505),
the Linux x86-64 C23 corpus job measured the following results. Each
line applies separately to a cold run and a resident run. Profile
exclusions remain in the inventory. These counts exclude C++ controls,
external suites and the separate WG14 example sweep.

| Profile | Pass | Fail | Excluded | Inventory per run |
| --- | ---: | ---: | ---: | ---: |
| spec | 3867 | 14 | 40 | 3921 |
| gcc | 3862 | 16 | 43 | 3921 |
| clang | 3862 | 24 | 35 | 3921 |

The regular host jobs use a separate feature list. On this revision
each recorded 14 preprocessing passes and 3,907 unsupported C cases.
The colocated C++26 controls passed 1,124/1,124 on each Linux host and
1,123/1,124 on Darwin arm64. The one excluded Darwin control,
`expressions/hosted-assert/repeat-control.run.cpp`, requires Linux glibc.

The [linked record cases](../tests/own/c23/linked-record-values)
check that a file-scope structure or union can supply a value to a
local copy, assignment, function call or return. A compatible record
expression initializes an entire child before brace elision. In the
two-integer override case `.t = x, .t.l = 41`, spec and Clang preserve
the copied sibling, while GCC mode follows the observed GCC difference
([#4934](https://github.com/yrashk/ycxx/issues/4934)). Of the 24 C cases,
22 ran and passed per lane and two select other profiles.

The ordered [caller and provider][#3448] use one driver case,
`first-native/link/c-to-c/increment.run.c`. The manifest lists two C
translation units. The driver checks each compilation, links the two objects
in order and checks the program's exit status. The clause map uses the
manifest name so a single execution contributes one result.

The [file-scope structure cases](../tests/own/c23/inline-struct-object)
use a single declaration to define the type and initialize objects.
The [union cases](../tests/own/c23/union-object-grouping) exercise tentative
definitions, and the [ordered pointer case](../tests/own/c23/inline-record-pointer/ordered-pointer)
reads an external pointer whose referent is complete only in the provider.
The corresponding C++ controls spell out separate declarations where
[#4961](https://github.com/yrashk/ycxx/issues/4961) and
[#4962](https://github.com/yrashk/ycxx/issues/4962) track inline and
elaborated class declaration gaps.

The [ordered enum cases](../tests/own/c23/ordered-enums) put the enum on
one side of the call and its compatible signed integer on the other.
[Tag lookup](../tests/own/c23/enum-tag-formals) is separate from ordinary
names. The [parameter](../tests/own/c23/enum-parameter-definitions) and
[result](../tests/own/c23/enum-result-definitions) cases change declaration
order around a definition. The provider retains its written parameter
objects, and each caller sees the composite available at that point.
The third-tag cases distinguish the Clang profile from spec and GCC
when an intervening declaration uses the compatible integer (#4511).

The [tentative enum objects](../tests/own/c23/enum-tentative) and
[mixed declarators](../tests/own/c23/enum-pointer-objects) check the
object and pointer in N3096 §6.7.2.2 example 1 in both orders. The
[redeclarations](../tests/own/c23/enum-object-composite) pair an enum
with its compatible integer. A [second enum](../tests/own/c23/enum-object-bridges)
distinguishes their composite types before and after a redeclaration.
Spec and GCC retain the enum. Clang selects the integer, which affects
whether a later declaration with a distinct tag can follow (#5002).

The [ordered record cases](../tests/own/c23/ordered-records) declare each
type independently. They pass a tagged structure by value, relay an opaque
pointer back to its defining unit and access compatible tagless structures
with different typedef names. Each negative control puts the conflicting
declarations in one scope. An incompatible external declaration in a
separate translation unit would introduce undefined behavior (N3096
§6.2.7/2). The resident test edits the header, checks both objects against
cold output and verifies recovery after a preprocessing error.

The hosted library case `atomic/hosted-operations.run.c`, three malformed
GNU nothrow cases, two malformed GNU nonnull cases, two invalid GNU
always_inline argument cases, two GNU-only restrict cases and malformed
GNU attribute cases under `gnu-purity` (five), `gnu-unused-result` (two),
`gnu-noreturn` (one) and `word-mode` (one) remain separate. Four tests of
missing or misplaced GNU markers in `gnu-extension` also stay outside
the clause inventory. Three malformed GNU-only suffixes under
`declarations/gnu-malloc` also stay outside the inventory.
The twelve standalone cases for GNU printf and scanf contracts measure
extension behavior. The clause inventory excludes them. Five additional
header-shaped inputs in the same directories run through unit tests.
The [GNU nothrow cases](../tests/own/c23/gnu-nothrow)
exercise declaration compatibility and macro expansion under an extension
(N3220 §4p6). Only those core requirements enter the clause inventory.
Malformed GNU syntax gives no credit for C23 attribute grammar.

The [plain char declarations](../tests/own/c23/declarations/plain-char-tentative/compatible-char-tentative.accept.c)
check compatible tentative definitions (N3220 §§6.7.1 and 6.9.3).
The [nested resource limits](../tests/own/c23/preprocess/embed-limit/nested-embed-limit.pp.c)
check conditional resource queries inside limit expressions and the
resulting embedded byte (N3220 §§6.10.2 and 6.10.4.1–2).
The [number and character boundaries](../tests/own/c23/preprocess/phase3/number-character-boundary.pp.c)
check that macro expansion preserves separate tokens where an apostrophe
could extend a preprocessing number (N3220 §§6.4, 6.4.8 and 6.10.5).

The [integer limit fixtures](../tests/own/c23/library/limits/README.md)
check `<limits.h>` macro values in preprocessing conditions and ordinary
expressions after repeated inclusion on Linux LP64. A C++ control checks
the common integer ranges on all native targets (N3096 §5.2.4.2.1,
N3220 §5.2.5.3.2, both drafts §§7.1.2 and 7.10, C++ [climits.syn]).

The [preprocessing cases](../tests/own/c23/preprocess/README.md),
[line-splicing cases](../tests/own/c23/preprocess/phase2/README.md),
[identifier cases](../tests/own/c23/preprocess/identifiers/README.md), and
[scalar declaration cases](../tests/own/c23/declarations/scalar-specifiers/README.md)
describe the clauses and controls for each group.

Run the standalone corpus with either pinned compiler or YCXX.

```sh
tools/test --cxx gcc --require-oracles core own/c23
tools/test --cxx clang --require-oracles core own/c23
tools/test --cxx ycxx --require-oracles core own/c23
```

On x86-64 Linux at `be2a7cdf6671ae52620e03d515d10d7f749e6d10`, all three
compilers passed the C++26 control. GCC 16.2.0 and Clang 23.1.6 each passed
54 of 55 C23 cases. Both recorded one expected failure in
`preprocess/phase2/space-before-newline.pp.c` because they splice across a
tab before the newline as an extension. YCXX reported all 55 C cases
unsupported (29 syntax, 15 execution and 11 preprocessing). The runner
skipped these before invoking YCXX. Native results by target and
compatibility mode remain pending in this inventory.

[#3448]: https://github.com/yrashk/ycxx/issues/3448
[#3502]: https://github.com/yrashk/ycxx/pull/3502

The [callback typedefs](../tests/own/c23/callback-typedefs) compare
empty and `void` parameter lists, array adjustment, pointer qualification
and repeated signatures (N3096 §§6.7.6.1, 6.7.6.3 and 6.7.8).
They exercise type declarations without invoking a callback.

The [enumerator declarations](../tests/own/c23/enum-constants) check
implicit successors, explicit signed values, the final `INT_MAX` case
and ordinary name conflicts (N3096 §§6.2.3, 6.7 and 6.7.2.2).
The standalone fixtures check declarations. Frontend unit tests compare
source constant values with the enum’s compatible integer type.

The [file-scope tag cases](../tests/own/c23/file-tags) check the separate
tag namespace and repeated definitions in the same scope (N3096 §§6.2.3,
6.2.7 and 6.7.2.3). C23 accepts a matching second definition. The C++
control rejects it. Missing, renamed, reordered or differently typed
members invalidate the later C definition.

The [pointer field fixtures](../tests/own/c23/record-pointers) distinguish
a complete pointer to `void` from an incomplete `void` member. They check
qualifiers on both sides of the star (N3096 §§6.2.5, 6.7.2.1, 6.7.3 and
6.7.6.1). The C++ controls cover the same distinction.

The [pointer arrays](../tests/own/c23/pointer-fields) check self pointers,
implicit and explicit tag declarations, cv-qualified elements, compatible
completions and invalid bounds (N3096 §§6.2.1, 6.7.2.3 and 6.7.6.1–2).

The [row pointer cases](../tests/own/c23/declarations/row-fields) share
a layout and a block declaration with C++ controls. They check pointer
placement, the next field offset, duplicate names and nonpositive bounds
(N3096 §§6.7.2.1 and 6.7.6.1–2). The semantic test checks which layer
carries each qualifier and compares the evaluated bounds (#4924).

The [array copies](../tests/own/c23/expressions/nested-row-copy) and
[union copies](../tests/own/c23/expressions/nested-union-copy) use one
expression per whole subobject. The tests check single evaluation and
distinguish a compatible copy from initialization of the first scalar.
[Row designators](../tests/own/c23/expressions/nested-row-replace) check
that a braced replacement clears omitted fields while a leaf update
preserves its siblings (N3096 §§6.5.16.1 and 6.7.10).

[Static elision](../tests/own/c23/expressions/nested-union-elision) and
[member reselection](../tests/own/c23/expressions/nested-union-reselect)
check a structure in the first union slot. Returning to that member after
selecting a different one starts a fresh value. The daemon checks native
data bytes, diagnostics, recovery and restoration across three targets.
Non-first structure variants remain unsupported.

[Partial overrides of copies](../tests/own/c23/expressions/copy-overrides)
check two ordinary int fields in an automatic structure member or array
element. A later field designator preserves the other copied field in
spec and Clang modes. GCC mode clears it and omits the producer. The
tests count calls when one or both fields are replaced and check that
positional continuation starts a fresh copied row. GCC mode retains an
explicit field patch in that case. Braced rows retain their explicit
siblings in every mode. See
[WG14 DR 413](https://www.open-std.org/jtc1/sc22/wg14/www/docs/dr_413.htm)
and #4934. More than one surviving copied field needs a shared base
evaluation and remains unsupported.

[File-scope arrays of structures](../tests/own/c23/expressions/file-record-arrays)
check fixed bounds including enumerators, declarations followed by
definitions, tentative definitions, braced and elided rows, continuation
after a field override, implicit zeros, decay and indexed reads. A C++
consumer checks external linkage and stride. The daemon test changes
the row size and checks the resulting ELF and Mach-O data and diagnostics.
This group covers one dimension of complete, unqualified structures.
Flexible members, volatile members and inferred lengths remain excluded.

The [fixed array field fixtures](../tests/own/c23/record-fields) check a
one-element array, several arrays of different scalar types in one
structure, and the constraint against a zero bound (N3096 §§6.7.2.1,
6.7.6.2 and 6.7.8). A C++ control declares the same mixed fields. These
declaration tests do not require a record object or member access.

The [member typedef cases](../tests/own/c23/member-typedefs) use a
prior scalar typedef as the base of an ordinary field, an array or a
pointer. They check name lookup, qualification and compatible repeated
definitions (N3096 §§6.2.3, 6.7.2.1, 6.7.2.3, 6.7.3 and 6.7.8).

The [named structure typedefs](../tests/own/c23/named-typedef) check
self references, completion and the ordinary names introduced by compatible
repeated definitions (N3096 §§6.2.1, 6.2.3, 6.7.2.3 and 6.7.8).

The [pointers to tagged structures](../tests/own/c23/tag-pointers) check
implicit declarations, completion, independent qualifications and adjusted
parameter types (N3096 §§6.2.1, 6.2.3, 6.7.2.3, 6.7.6.1, 6.7.6.3 and 6.7.8).

The [pointer typedef fields](../tests/own/c23/pointer-alias-fields) check
callback signatures, fixed arrays, incomplete pointees and independent
qualifiers on aliases and pointees (N3096 §§6.7.2.1, 6.7.6 and 6.7.8).

The [forward declarations](../tests/own/c23/forward-tags) check the first
point of completeness, repeated declarations and the separate tag namespace
(N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3).

The [nested structure fields](../tests/own/c23/nested-fields) require a
complete earlier tag for a field held by value. They check qualifications,
name lookup and repeated definitions. A later definition cannot repair an
incomplete member (N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3).

The [structure typedef fixtures](../tests/own/c23/record-typedef) declare
tagless structures with integer and floating members. Separate structures
reuse member names, including a visible typedef name. One program includes
`<stddef.h>` before and after a structure typedef and checks `NULL`.
These cases leave structure layout and member access untested. Rejections
cover a repeated member, distinct structures given the same typedef name
and collisions with an object or scalar typedef. C++ controls check a
typedef for an unnamed class and a duplicate member (N3096 §§6.2.3, 6.7,
6.7.2, 6.7.2.1, 6.7.2.3, 6.7.8, 6.10.2 and 7.21, N3220 §§6.2.3, 6.7.1,
6.7.3.1–2, 6.7.3.4, 6.7.9 and 6.10.3, C++ [dcl.typedef] and [class.mem]).

The [array typedef lists](../tests/own/c23/array-alias-lists) mix scalar,
pointer and fixed array names at file and block scope. Later bounds can
use earlier names. An inner typedef can use the outer type in its own
bound before hiding it. Cases check restoration after the block, equivalent
redeclarations and initialization through the aliases. Rejections cover
conflicting bounds, negative sizes, name collisions and premature use.
C++ controls check same-list bounds and incompatible redeclarations
(N3096 §§6.2.1, 6.7, 6.7.6.2, 6.7.8 and 6.7.10, N3220 §§6.2.1, 6.7.1,
6.7.7.3, 6.7.9 and 6.7.11, C++ [dcl.typedef]).

The [grouped object declarators](../tests/own/c23/grouped-objects) check
parentheses around names and pointer prefixes at file and block scope.
They cover mixed declarations, equivalent typedefs, pointer qualification
and an array bound that uses an outer name. Rejections cover unbalanced
parentheses, duplicate locals, conflicting bounds and assignment to a
const pointer. C++ controls check a mixed declaration and conflicting
bounds (N3096 §§6.2.1, 6.7, 6.7.6 ¶¶1, 6, 6.7.6.1–2 and 6.7.8,
N3220 §§6.2.1, 6.7.1, 6.7.7.1–3 and 6.7.9, C++ [dcl.meaning] and [dcl.array]).

The [array typedef synonyms](../tests/own/c23/array-synonym) check
repeated names at file and block scope, shadowing, matrix dimensions
and const qualification of elements and pointer slots. A C++ caller
passes an exported C array to a function with an adjusted parameter.
Rejections cover conflicting bounds and qualifiers, writes to const
objects and excess initializers. C++ controls check repeated names
and incompatible bounds (N3096 §§6.2.1, 6.5.3.4, 6.5.16, 6.7, 6.7.3,
6.7.6.3, 6.7.8 and 6.7.10, N3220 §§6.2.1, 6.5.4.4, 6.5.17.1, 6.7.1,
6.7.4.1, 6.7.7.4, 6.7.9 and 6.7.11, C++ [dcl.typedef], [dcl.link]
and [dcl.fct]).

The [fixed array typedef fixtures](../tests/own/c23/array-alias) check
file-scope declarations with literal and conditional bounds. They verify
which scalar typedefs are visible in `sizeof` and when two bounds denote
the same extent. Rejections cover changed types, invalid bounds and arrays
too large for the target (N3096 §§6.2.1, 6.5.3.4, 6.6, 6.7, 6.7.6.2 and 6.7.8,
N3220 §§6.2.1, 6.5.4.4, 6.6, 6.7.1, 6.7.7.3 and 6.7.9).

The [array parameter and size fixtures](../tests/own/c23/array-consumers)
use the size of an array typedef in another bound. A parameter declared
with the alias adjusts to a pointer and retains the element qualifiers.
Other cases check name hiding, incompatible declarations and writes through
a pointer to const (N3096 §§6.2.1, 6.5.3.4, 6.7.3, 6.7.6.3 and 6.7.8,
N3220 §§6.2.1, 6.5.4.4, 6.7.4, 6.7.7.4 and 6.7.9).

The [computed bound fixtures](../tests/own/c23/computed-extents) use
`sizeof` on earlier declarators and shadowed names in automatic array bounds.
They check wide arithmetic, skipped conditional arms, nonpositive or
noninteger bounds, oversized arrays and excess initializers (N3096 §§6.2.1,
6.5.3.4, 6.6, 6.7.6.2 and 6.7.10, N3220 §§6.2.1, 6.5.4.4, 6.6, 6.7.7.3
and 6.7.11).

The [block-scope static array typedef fixtures](../tests/own/c23/static-alias)
check separate storage across comma declarators and persistent writes across
calls. The typedef supplies the bound for zero initialization, positional
lists and ordinary strings. Rejections cover writes to const elements,
excess values, short bounds and initialization from a parameter. C++ controls
check first-call initialization and the required string terminator
(N3096 §§6.2.4, 6.7.3, 6.7.6.2, 6.7.8 and 6.7.10, N3220 §§6.2.4, 6.7.4.1,
6.7.7.3, 6.7.9 and 6.7.11, C++ [stmt.dcl] and [dcl.init.string]).

The [file-scope array typedef fixtures](../tests/own/c23/file-alias)
check composite bounds, tentative definitions, separate objects in one
declaration and writable strings. Const strings use typedefs for both the
element and the whole array. A C++ translation unit reads an exported
array and defines a separate object with the same name as an internal C
array. Rejections cover incompatible bounds and qualifiers, duplicate
initialization and excess elements. C++ controls check independent writes
and the required string terminator (N3096 §§6.2.2, 6.2.7, 6.7.3, 6.7.6.2,
6.7.8, 6.7.10 and 6.9.2, N3220 §§6.2.2, 6.2.7, 6.7.4.1, 6.7.7.3, 6.7.9,
6.7.11 and 6.9.3, C++ [dcl.typedef] and [dcl.init.string]).

The [automatic array fixtures](../tests/own/c23/alias-objects) use array
typedefs in block and `for` declarations. They check separate storage for
each declarator, shadowing, pointer conversion, designated and string
initializers, zero-filled tails and rejection of writes to const elements
(N3096 §§6.2.1, 6.3.2.1, 6.7.3, 6.7.8, 6.7.10 and 6.8.5.3,
N3220 §§6.2.1, 6.3.2.1, 6.7.4, 6.7.9, 6.7.11 and 6.8.6.4).

The [pointer typedef fixtures](../tests/own/c23/pointer-typedefs) mix
pointer and integer declarators at file and block scope. They check where
`const` applies, which pointers can be reassigned, and which objects can be
modified through them. Other cases cover shadowing, repeated declarations
and conflicting names (N3096 §§6.2.1, 6.2.3, 6.7, 6.7.6.1 and 6.7.8,
N3220 §§6.2.1, 6.2.3, 6.7.1, 6.7.7.2 and 6.7.9).

The [block typedef fixtures](../tests/own/c23/block-typedefs) check chains
of integer aliases, repeated declarations of the same type and how leaving
a block restores outer type, object and function names. A static initializer
uses a local alias in both a cast and `sizeof`. An array bound sees the outer
typedef until the array declarator is complete. The rejection cases
cover same-scope conflicts and using a typedef as a value, including when
it hides a parameter (N3096 §§6.2.1, 6.2.3, 6.5.1, 6.7 and 6.7.8,
N3220 §§6.2.1, 6.2.3, 6.5.2, 6.7.1 and 6.7.9).

The [for declaration fixtures](../tests/own/c23/for-storage) check
`static` and `typedef` in C23 loop declarations. Static objects retain
their values across calls, including after `break`. A `continue` still
executes the step. A typedef can supply the type in the condition, step
and body before the outer name becomes visible again. Rejections cover
conflicting storage classes, nonconstant static initialization, expired
names and a type name used as an expression. C++ controls check loop
typedefs and first-call initialization (N3096 §§6.2.1, 6.2.4, 6.7.1, 6.7.8,
6.7.10, 6.8.5 ¶2, 6.8.5.3 and 6.8.6.2–3, N3220 §§6.2.1, 6.2.4, 6.7.2,
6.7.9, 6.7.11, 6.8.6.1 ¶2, 6.8.6.4 and 6.8.7.3–4, C++ [stmt.for] and
[stmt.dcl]).

The [non-void fallthrough fixtures](../tests/own/c23/live-end) discard
the result of every call that reaches the closing brace of a non-void C
function. They observe writes from integer, boolean and pointer functions,
including a call from a separate C++ consumer. They cover zero loop
iterations, switch exits, a return inside an infinite loop and unreachable
statements. Explicit returns still require a compatible operand. C++
controls use C linkage and check explicit returns and a bare return
(N3096 §§6.5.2.2, 6.8.3, 6.8.4.2, 6.8.5.1, 6.8.5.3, 6.8.6.3–4 and
6.9.1 ¶12, N3220 §§6.5.3.3, 6.8.4, 6.8.5.3, 6.8.6.2, 6.8.6.4,
6.8.7.4–5 and 6.9.2, C++ [stmt.return] and [dcl.link]).

The [conditional return fixtures](../tests/own/c23/if-completion) exercise
both arms of an `if`, including braced chains, nearest-`else` binding and
branches inside a `switch`. A reachable `break` leads to a later return.
Rejections cover invalid return operands and a void condition. Reaching
the end of a non-void function alone does not require a diagnostic.
C++ controls check chained returns and a missing return operand
(N3096 §§6.8.4.1–2, 6.8.6.3–4 and 6.9.1 ¶12, N3220 §§6.8.5.2–3,
6.8.7.4–5 and 6.9.2, C++ [stmt.if] and [stmt.return]).

The [loop scope fixtures](../tests/own/c23/loop-scope) check shadowing,
initialization on each iteration and visibility between declarators. The
rejection controls cover duplicate declarations in one block and a name used
after its block ends (N3096 §§6.2.1, 6.2.4, 6.5.1, 6.7 and 6.8, N3220
§§6.2.1, 6.2.4, 6.5.2, 6.7.1 and 6.8.1).

The [internal inline fixtures](../tests/own/c23/internal-inline) check
that plain and `extern inline` definitions inherit internal linkage from
earlier `static` declarations. Another translation unit defines external
functions with the same names. Other cases check repeated specifiers,
unused prototypes and a definition after the first call. The GNU spellings
`__inline` and `__inline__` are extension controls for internal linkage.
Rejections cover objects, hosted `main`, incompatible declarations and
a missing definition even when the call is unreachable. C++ controls check
inline variables and hosted `main` (N3096 §§6.2.2, 6.7, 6.7.4 and 6.9,
N3220 §§6.2.2, 6.7.1, 6.7.5 and 6.9.1, C++ [dcl.inline] and [basic.start.main]).

The [prototype list fixtures](../tests/own/c23/prototype-list) combine
direct function prototypes with scalar objects, check pointer and integer
results and reuse a typedef after a parameter temporarily hides it.
Rejections cover object and function name conflicts, incompatible
prototypes, duplicate parameters, a trailing comma and a function body
after a list. C++ controls check mixed declarators and a name conflict
(N3096 §§6.2.1, 6.7, 6.7.6.3 and 6.9.1–2, N3220 §§6.2.1, 6.7.1,
6.7.7.4 and 6.9.2–3, C++ [dcl.decl], [dcl.fct] and [basic.scope.scope]).

The [unnamed parameter fixtures](../tests/own/c23/unnamed-params) check
argument side effects and the scope of names in a prior prototype. A C++
caller passes ten integers and pointers to a C definition that names only
the even-numbered parameters. The rejection cases cover duplicate names,
expired names, missing arguments and incompatible parameter types
(N3096 §§6.2.1, 6.5.2.2, 6.7.6.3 and 6.9.1,
N3220 §§6.2.1, 6.5.3.3, 6.7.7.4 and 6.9.2).

The [computed parameter bounds](../tests/own/c23/parameter-ice) use
arithmetic, casts, conditional selection and `sizeof` before array parameter
adjustment. An earlier parameter hides a file typedef in a later bound.
Rejections cover malformed expressions, zero and negative bounds, a byte
count too large for native `size_t` and a change to a const pointer.
C++ controls check adjustment and a zero bound (N3096 §§6.2.1, 6.6 and
6.7.6.2–3, N3220 §§6.2.1, 6.6 and 6.7.7.3–4, C++ [dcl.array] and [dcl.fct]).

The [static minimum fixtures](../tests/own/c23/static-minimum) supply
at least the specified number of elements on every call. They exercise
both orders of `static` and `const`, row stride, pointer elements and
a C++ provider with an ordinary pointer parameter. Rejections cover
missing, unspecified and nonpositive bounds, repeated or inner `static`
and assignment to a const pointer. C++ controls check parameter
adjustment and const pointer assignment (N3096 §§6.3.2.1, 6.5.2.1,
6.5.6, 6.5.16, 6.6, 6.7.3, 6.7.6.2–3 and 6.9.1, N3220 §§6.3.2.1,
6.5.3.2, 6.5.7, 6.5.17.1, 6.6, 6.7.4.1, 6.7.7.3–4 and 6.9.2,
C++ [dcl.fct], [dcl.link] and [expr.assign]).

The [fixed parameter fixtures](../tests/own/c23/fixed-parameters) check
positive literal bounds, pointer adjustment, element qualifiers and rejection
of zero bounds. Without `static`, a parameter bound imposes no minimum
argument length (N3096 §§6.7.6.2–3, N3220 §§6.7.7.3–4).

The [array parameter qualifier fixtures](../tests/own/c23/bracket-const)
check that `int a[const 2]` adjusts to `int *const a`. The function can
change the elements but cannot reassign or increment the pointer. Repeated
`const` has the same effect. Only element qualification affects function
type compatibility. Rejections also cover zero bounds in prototypes and
bracket qualifiers on local arrays. C++ accepts the explicit const pointer
and rejects the bracket spelling (N3096 §§6.2.7, 6.5.2.4, 6.5.16, 6.7.3
and 6.7.6.2–3, N3220 §§6.2.7, 6.5.3.5, 6.5.17.1, 6.7.4.1 and 6.7.7.3–4,
C++ [dcl.fct] and [dcl.array]).

The [null condition fixtures](../tests/own/c23/nullptr-conditions) check
that `nullptr` tests false in branches and loops. Side effects show which
operands run. Generic selection checks that C logical operators yield `int`,
and a C++ overload checks for `bool`. Rejections cover addition, bitwise
complement and `switch` (N3096 §§6.2.5, 6.3.1.2, 6.5.3.3, 6.5.13–15,
6.8.4–5, N3220 §§6.2.5, 6.3.1.2, 6.5.4.3, 6.5.14–16 and 6.8.5–6).

The [discarded scalar fixtures](../tests/own/c23/discard-scalar) use counters
to check short-circuiting, conditional choices and comma sequencing in
expression statements and both discarded clauses of a `for` loop. A C++
control checks the selected effects too. Invalid operands still require
diagnostics in a discarded conditional and an unreachable loop step
(N3096 §§6.5.13–15, 6.5.16.2, 6.5.17, 6.8.3 and 6.8.5.3, N3220
§§6.5.14–16, 6.5.17.3, 6.5.18, 6.8.4 and 6.8.6.4).

The [explicit discard fixtures](../tests/own/c23/expressions/discard-parameter)
cast named parameters, increments and integer-returning calls to `void`.
They check ordered side effects and reject a void expression where an
argument, arithmetic operand or return must provide an integer (N3096
§§6.3.2.2, 6.5.4, 6.5.17 and 6.8.3, N3220 §§6.3.2.2, 6.5.5, 6.5.18
and 6.8.4).

The [grouped call fixtures](../tests/own/c23/grouped-calls) put parentheses
around function names in nested, recursive and void calls. They check
suppression of a function-like macro, a call to a C++ provider and a
call under `sizeof` that needs no definition. Rejections cover a hidden
function, a later declaration, a missing argument and a void argument.
C++ controls check macro suppression and argument count (N3096 §§6.2.1–2,
6.3.2.1, 6.5.1, 6.5.2.2, 6.5.3.4, 6.8.3, 6.9 and 6.10.4, N3220 §§6.2.1–2,
6.3.2.1, 6.5.2, 6.5.3.3, 6.5.4.4, 6.8.4, 6.9.1 and 6.10.5,
C++ [cpp.replace], [expr.call] and [dcl.link]).

The [void conditional fixtures](../tests/own/c23/void-conditional)
check that a conditional with two void arms evaluates its condition once
and executes only the selected arm. They cover nested choices, grouped
calls, repeated casts to `void` and a comma inside a call argument.
Rejections cover mixed arms in either order, a void condition and a
void result used as an integer argument or return value. C++ controls
check selection and mixed arms (N3096 §§6.3.2.2, 6.5.1, 6.5.2.2, 6.5.4,
6.5.15, 6.5.17, 6.8.3 and 6.8.6.4, N3220 §§6.3.2.2, 6.5.2, 6.5.3.3,
6.5.5, 6.5.16, 6.5.18, 6.8.4 and 6.8.7.5, C++ [expr.cond]).

The [grouped void expression fixtures](../tests/own/c23/group-void)
check nested parentheses around calls and casts in statements, `for`
clauses and comma expressions. A discarded group may end in a void call.
Arithmetic, assignment, branch conditions and integer returns still need
values. C and C++ controls distinguish a comma operator inside one argument
from the separator between arguments (N3096 §§6.3.2.2, 6.5.1 ¶6, 6.5.2.2,
6.5.4, 6.5.17, 6.8.3 and 6.8.5.3, N3220 §§6.3.2.2, 6.5.2, 6.5.3.3, 6.5.5,
6.5.18, 6.8.4 and 6.8.6.4, C++ [expr.comma] and [expr.call]).

The [void call fixtures](../tests/own/c23/void-comma) check that a direct
`void` call on the left of a comma completes before the right operand runs.
A grouped comma expression can supply a single argument. When a comma separates
arguments, each argument must supply its own value.
Other cases check conditional evaluation, subscripts and suppression by
`sizeof` (N3096 §§6.3.2.2, 6.5.2.2 and 6.5.17, N3220 §§6.3.2.2, 6.5.3.3
and 6.5.18).

The [call subscript fixtures](../tests/own/c23/call-subscripts) update
elements through pointers returned by calls. Separate counters check that
the call and the index each run once in either order. Comma expressions
sequence updates in a statement and a `for` step. The rejection cases cover
const elements and invalid subscript operands (N3096 §§6.5.2.1–2, 6.5.2.4,
6.5.16–17 and 6.8.3, N3220 §§6.5.3.2–3, 6.5.3.5, 6.5.17–18 and 6.8.4).

The [pointer conversion fixtures](../tests/own/c23/pointer-bool) check
conversion of object pointers, void pointers and `nullptr` to `bool` in
initializers, assignments, casts, arguments and returns. The rejection cases
check implicit conversions to other integer types (N3096 §§6.3.1.2, 6.5.2.2,
6.5.4, 6.5.16.1, 6.7.10 and 6.8.6.4, N3220 §§6.3.1.2, 6.5.3.3, 6.5.5,
6.5.17.2, 6.7.11 and 6.8.7.5).

The [compound assignment fixtures](../tests/own/c23/bool-compound) check
`b = b + p` for a boolean `b` and a pointer `p`. The draft constraints reject
both `b += p` and `b -= p` (N3096 §6.5.16.2p1, N3220 §6.5.17.3p1).
GCC and Clang accept `b += p`, so that rejection is an expected failure
on both peers. The [native peer test](../tests/daemon/c23_native_peers.py)
checks this extension and single evaluation of the indexed left operand.

The [static array conversion fixtures](../tests/own/c23/static-decay)
initialize pointers from named arrays and ordinary string literals. They
check writes to the first element of mutable arrays, including one defined
by a C++ provider. Literal checks cover concatenation, embedded zeros and
a block-static pointer that retains an update. Rejections cover incompatible
types, qualifier loss and late declarations. C++ controls check array
conversion and the const elements of a string literal
(N3096 §§6.2.1–2, 6.2.4, 6.3.2.1, 6.4.5, 6.5.16.1, 6.6, 6.7.10 and 6.9.2,
N3220 §§6.2.1–2, 6.2.4, 6.3.2.1, 6.4.5, 6.5.17.2, 6.6, 6.7.11 and 6.9.3,
C++ [conv.array] and [lex.string]).

The [static address offset fixtures](../tests/own/c23/address-offsets)
form pointers into arrays and strings by addition and by taking the address
of an element. They step back from one-past pointers to scalars and arrays,
advance a block-static cursor across calls and write into an array supplied
by C++. Rejections cover offsets read from variables or parameters, a stored
pointer read and qualifier loss. C++ controls check pointer arithmetic,
element addresses and qualifier loss (N3096 §§6.2.2, 6.2.4, 6.3.2.1, 6.4.5,
6.5.2.1, 6.5.3.2, 6.5.6, 6.5.16.1, 6.6 and 6.7.10, N3220 §§6.2.2,
6.2.4, 6.3.2.1, 6.4.5, 6.5.3.2, 6.5.4.2, 6.5.7, 6.5.17.2, 6.6 and 6.7.11,
C++ [expr.add], [expr.unary.op], [dcl.link] and [conv.qual]).

The [static local address fixtures](../tests/own/c23/static-slot) form
addresses of earlier static locals, including an array declared in the
same list and a pointer whose value changes between calls. They check
array offsets, pointer tables, nested shadowing and independent objects
with the same name in different functions. Rejections cover hidden
statics, a runtime index, a stored pointer read and qualifier loss.
C++ controls check persistence and qualifier loss (N3096 §§6.2.1–2, 6.2.4,
6.3.2.1, 6.5.3.2, 6.5.6, 6.5.16.1, 6.6 and 6.7.10, N3220 §§6.2.1–2,
6.2.4, 6.3.2.1, 6.5.4.2, 6.5.7, 6.5.17.2, 6.6 and 6.7.11,
C++ [stmt.dcl], [expr.unary.op] and [conv.qual]).

The [block-scope address fixtures](../tests/own/c23/block-address)
initialize static pointers from file-scope integers and arrays. They check
persistent updates, writes to objects supplied by a C++ provider and the
visibility of file names after an inner block ends. Rejections cover names
hidden by parameters, automatic arrays, typedefs and the new declarator
itself, along with pointer reads and qualifier loss. C++ controls check
first-call initialization and qualifier loss (N3096 §§6.2.1–2, 6.2.4,
6.3.2.1, 6.5.3.2, 6.5.16.1, 6.6 and 6.7.10, N3220 §§6.2.1–2, 6.2.4,
6.3.2.1, 6.5.4.2, 6.5.17.2, 6.6 and 6.7.11, C++ [stmt.dcl] and [conv.qual]).

The [first block extern declarations](../tests/own/c23/extern-first)
introduce external integers and pointers before any file declaration.
Distinct blocks share storage, an inner local hides an external name,
and a static pointer retains the address of an object defined later
or supplied by a C++ provider. Rejections check references before and
after the declaration's scope, a duplicate local and a block initializer.
C++ controls use namespace scope to check a later definition and an
early use (N3096 §§6.2.1–2, 6.2.7, 6.7, 6.7.1, 6.7.10 and 6.9.2,
N3220 §§6.2.1–2, 6.2.7, 6.7.1–2, 6.7.11 and 6.9.3, C++ [basic.link],
[basic.scope] and [dcl.link]).

The [block extern arrays](../tests/own/c23/block-array) check fixed
bounds, a bound inherited from a complete declaration, array synonyms,
const elements and a later file definition. A C++ observer checks shared
storage and independent internal storage. Rejections cover conflicting
bounds in one block, an expired name, a const write and a block initializer.
C++ controls use namespace scope to check internal linkage and conflicting
bounds (N3096 §§6.2.1–2, 6.2.7, 6.5.3.4, 6.5.16, 6.7, 6.7.3, 6.7.6.2,
6.7.8, 6.7.10 and 6.9.2, N3220 §§6.2.1–2, 6.2.7, 6.5.4.4, 6.5.17.1,
6.7.1, 6.7.4.1, 6.7.7.3, 6.7.9, 6.7.11 and 6.9.3, C++ [basic.link],
[dcl.array] and [dcl.link]).

The [block-scope extern fixtures](../tests/own/c23/block-extern) check
that each declarator inherits linkage from its visible file declaration.
They cover qualified pointers, repeated declarations, typedefs, nested
shadowing and addresses in static initializers. A C++ provider checks
external references and independent internal storage. C23 permits an
`extern` declaration in a `for` loop, but block-scope objects with linkage
cannot have initializers. Other rejections cover incompatible storage
classes and a same-scope local declaration. YCXX does not yet support
block-scope `extern` in C++. The C++ controls instead check a namespace-scope
redeclaration of an internal object and reject assignment to a const
object from a function (N3096 §§6.2.1–2, 6.2.7, 6.7, 6.7.1,
6.7.10, 6.8.5 and 6.9.2, N3220 §§6.2.1–2, 6.2.7, 6.7.1–2, 6.7.11, 6.8.6.1,
6.8.6.4 and 6.9.3, C++ [basic.link] and [expr.assign]).

The [file-scope address fixtures](../tests/own/c23/file-address) initialize
pointers from visible integer objects, including earlier declarators and
tentative definitions. A C++ provider defines an external target and
checks writes through the pointer defined in C. Rejections cover later
names, incompatible pointees, qualifier loss and assignment to a const
pointer. C++ controls check address initialization and qualifier loss
(N3096 §§6.2.1–2, 6.5.3.2, 6.5.16, 6.5.16.1, 6.6, 6.7.3, 6.7.10 and 6.9.2,
N3220 §§6.2.1–2, 6.5.4.2, 6.5.17.1–2, 6.6, 6.7.4.1, 6.7.11 and 6.9.3,
C++ [basic.start.static] and [conv.qual]).

The [static null initializer fixtures](../tests/own/c23/static-null)
initialize pointers at file and block scope using `nullptr`, integer
constant expressions and compatible casts. They check optional braces,
parentheses and persistence after a store. Rejections cover object reads,
assignments, qualifier loss, incompatible pointer types and nonzero integers.
C++ controls distinguish zero literals from computed zeros
(N3096 §§6.2.4, 6.3.2.3, 6.5.16.1, 6.6 and 6.7.10, N3220 §§6.2.4,
6.3.2.3, 6.5.17.2, 6.6 and 6.7.11, C++ [conv.ptr]).

The [static pointer fixtures](../tests/own/c23/static-pointers) check
null initialization at block and file scope, persistent updates, distinct
objects in separate functions, mixed declarators and qualified pointer
typedefs. Rejections cover nonconstant initializers, duplicate definitions
and writes to const pointers. C++ controls check persistence and the
initializer requirement for a const pointer (N3096 §§6.2.4, 6.5.16, 6.6,
6.7.3, 6.7.8, 6.7.10, 6.9 and 6.9.2, N3220 §§6.2.4, 6.5.17.1, 6.6,
6.7.4.1, 6.7.9, 6.7.11, 6.9.1 and 6.9.3, C++ [basic.stc.static] and [dcl.init]).

The [file-scope pointer fixtures](../tests/own/c23/file-pointers) check
null initialization of tentative definitions, pointer typedefs, mixed
declarators, array decay and writes through restored pointers. A C++ peer
checks imported and exported pointer objects and independent internal
storage. Rejections cover type conflicts, writes to const pointers and
loss of pointee qualification. C++ controls check zero initialization and
the initializer requirement for const pointers (N3096 §§6.2.2, 6.2.7,
6.3.2.1, 6.3.2.3, 6.5.16, 6.5.16.1, 6.7.3, 6.7.6.1, 6.7.8, 6.7.10 and
6.9.2, N3220 §§6.2.2, 6.2.7, 6.3.2.1, 6.3.2.3, 6.5.17.1–2, 6.7.4.1,
6.7.7.2, 6.7.9, 6.7.11 and 6.9.3, C++ [basic.start.static] and [dcl.init]).

The [file-scope nested pointer fixtures](../tests/own/c23/file-nested)
check tentative definitions, addresses of earlier pointer declarators,
typedefs and qualification at each pointer level. C and C++ functions
return the address of the same pointer object across translation units.
Rejections cover conflicting declarations, qualifier loss, reads of
pointer variables in static initializers and assignment to a const pointer.
C++ controls check qualification and writes to the underlying integer
(N3096 §§6.2.7, 6.3.2.3, 6.5.3.2, 6.6, 6.7.6.1, 6.7.6.3, 6.7.8, 6.7.10 and
6.9.2, N3220 §§6.2.7, 6.3.2.3, 6.5.4.2, 6.6, 6.7.7.2, 6.7.7.4, 6.7.9,
6.7.11 and 6.9.3, C++ [dcl.ptr] and [conv.qual]).

The [external pointer array declarations](../tests/own/c23/extern-pointer-array)
check equivalent fixed bounds, scalar typedefs and independent qualification
of pointers and their targets. A complete declaration suffices for `sizeof`.
A separate C++ provider supplies arrays for reads and writes through
converted pointers. Rejections cover type and bound mismatches and conflicts
with function and typedef names. C++ controls check size and qualification
(N3096 §§6.2.2–3, 6.2.7, 6.3.2.1, 6.5.3.4, 6.7, 6.7.6.1–2 and 6.9.2,
N3220 §§6.2.2–3, 6.2.7, 6.3.2.1, 6.5.4.4, 6.7.1, 6.7.7.2–3 and 6.9.3,
C++ [expr.sizeof] and [basic.link]).

The [row pointer typedef fixtures](../tests/own/c23/row-alias) compare
a pointer to an array alias with a direct pointer typedef in function
declarations. Block extern declarations refer to an earlier internal
pointer or a later external definition. Other cases check row stride,
const pointers and const elements. Rejections cover incompatible widths,
a zero bound and writes through qualified declarations. C++ controls
check compatible prototypes and pointer qualification (N3096 §§6.2.2,
6.2.7, 6.5.3.4, 6.5.6, 6.5.16, 6.7, 6.7.3, 6.7.6.1–3 and 6.7.8,
N3220 §§6.2.2, 6.2.7, 6.5.4.4, 6.5.7, 6.5.17.1, 6.7.1, 6.7.4.1,
6.7.7.2–4 and 6.7.9, C++ [dcl.typedef], [dcl.fct] and [expr.assign]).

The [file-scope row pointer fixtures](../tests/own/c23/file-row-pointer)
check matrix conversion in static initializers, row stride, tentative
definitions and repeated declarations with internal or external linkage.
A C++ observer advances a shared pointer and writes to the next row.
Rejections cover conflicting widths, a zero bound and assignments to
const pointers or elements. C++ controls check stride and pointer
qualification (N3096 §§6.2.2, 6.2.7, 6.3.2.1, 6.5.2.1, 6.5.3.4, 6.5.6,
6.5.16, 6.6, 6.7, 6.7.3, 6.7.6.1–2, 6.7.10 and 6.9.2, N3220 §§6.2.2,
6.2.7, 6.3.2.1, 6.5.3.2, 6.5.4.4, 6.5.7, 6.5.17.1, 6.6, 6.7.1, 6.7.4.1,
6.7.7.2–3, 6.7.11 and 6.9.3, C++ [dcl.link], [dcl.array], [expr.add]
and [expr.assign]).

The [row pointer fixtures](../tests/own/c23/row-pointer) distinguish
`int (*p)[2]` from `int *p[2]` in block declarations. They check row
stride, assignments, element access and sizes through grouped declarators
and typedef names. A bound uses an outer typedef before the new declaration
hides it. Rejections cover a mismatched row width, a zero bound, an element
pointer used as a row pointer, qualifier loss and writes to const pointers
or elements. C++ controls check stride and pointer qualification
(N3096 §§6.2.1, 6.3.2.1, 6.5.2.1, 6.5.3.2, 6.5.3.4, 6.5.6, 6.5.16,
6.7.3, 6.7.6, 6.7.6.1–2, 6.7.8 and 6.7.10, N3220 §§6.2.1, 6.3.2.1,
6.5.3.2, 6.5.4.2, 6.5.4.4, 6.5.7, 6.5.17.1, 6.7.4.1, 6.7.7.1–3, 6.7.9
and 6.7.11, C++ [dcl.array], [expr.add] and [expr.assign]).

The [array address fixtures](../tests/own/c23/array-address) take the
address of a whole array through parentheses and generic selection.
They check row stride, comparisons, index evaluation, conversions to
void pointers and conditional selection between const arrays. Rejections
cover incompatible widths, conversion to an element pointer, qualifier
loss and writes through a const array pointer. C++ controls check array
size after indirection and reject conversion to an element pointer
(N3096 §§6.3.2.1, 6.3.2.3, 6.5.1.1, 6.5.3.2, 6.5.3.4, 6.5.6, 6.5.8–9,
6.5.15–16 and 6.7.3, N3220 §§6.3.2.1, 6.3.2.3, 6.5.2.1, 6.5.4.2,
6.5.4.4, 6.5.7, 6.5.9–10, 6.5.16, 6.5.17.1 and 6.7.4.1,
C++ [expr.unary.op], [expr.sizeof] and [conv.array]).

The [explicit row pointer parameters](../tests/own/c23/row-param) check
that an adjusted matrix parameter agrees with a pointer to a fixed row.
They cover unnamed prototypes, const pointers, const elements, plane
sizes and stride. A C++ caller observes a change to its second row.
Rejections check incompatible declarations and arguments, a zero bound
and assignments to const pointers or elements. C++ controls check
adjustment and pointer qualification (N3096 §§6.3.2.1, 6.5.2.1–2,
6.5.3.4, 6.5.6, 6.5.16, 6.7, 6.7.3 and 6.7.6.1–3, N3220 §§6.3.2.1,
6.5.3.2–3, 6.5.4.4, 6.5.7, 6.5.17.1, 6.7.1, 6.7.4.1 and 6.7.7.2–4,
C++ [dcl.fct], [dcl.link] and [expr.assign]).

The [matrix parameter fixtures](../tests/own/c23/matrix-parameters)
check that parameter adjustment preserves every inner bound and the
element qualifiers. They measure row sizes and stride, distinguish
outer bracket qualification from element qualification and use an
earlier parameter in a constant bound. A C++ provider changes a matrix
and passes it back to C. Rejections cover incomplete and zero-width
rows, incompatible arguments and declarations, and writes to const
parameters or elements. C++ controls check row adjustment and const
elements (N3096 §§6.2.1, 6.3.2.1, 6.5.2.1–2, 6.5.3.4, 6.5.6, 6.5.16,
6.6, 6.7, 6.7.3 and 6.7.6.2–3, N3220 §§6.2.1, 6.3.2.1, 6.5.3.2–3,
6.5.4.4, 6.5.7, 6.5.17.1, 6.6, 6.7.1, 6.7.4.1 and 6.7.7.3–4,
C++ [dcl.fct], [dcl.link] and [expr.assign]).

The [const matrix fixtures](../tests/own/c23/const-matrix) initialize
automatic two- and three-dimensional arrays with partial and empty
sublists. They check zero filling, row sizes, address differences and
calls that pass a whole matrix or a single row. Rejections cover element
writes and qualifier loss in pointer initializations and arguments.
C++ controls read const rows and reject an element write (N3096 §§6.3.2.1,
6.3.2.3, 6.5.2.1–2, 6.5.3.2, 6.5.3.4, 6.5.6, 6.5.16, 6.7.3, 6.7.6.2–3
and 6.7.10, N3220 §§6.3.2.1, 6.3.2.3, 6.5.3.2–3, 6.5.4.2, 6.5.4.4,
6.5.7, 6.5.17.1, 6.7.4.1, 6.7.7.3–4 and 6.7.11, C++ [dcl.init.aggr],
[conv.array] and [expr.assign]).

The [multidimensional array fixtures](../tests/own/c23/matrix) check
row stride, reversed subscripts, writes through a row passed to a function
and unevaluated indices in `sizeof`. Nested lists check empty and partial
rows, three-dimensional layout and calls in either order. Rejections cover
zero dimensions, excess initializers, row assignment, subtraction of
incompatible row pointers and passing a whole matrix as an integer pointer.
C++ controls check stride and array conversion (N3096 §§6.3.2.1, 6.5.2.1,
6.5.3.4, 6.5.6, 6.5.16, 6.7.6.2 and 6.7.10, N3220 §§6.3.2.1, 6.5.3.2,
6.5.4.4, 6.5.7, 6.5.17.1, 6.7.7.3 and 6.7.11, C++ [expr.add] and [conv.array]).

The [pointer array typedef fixtures](../tests/own/c23/slot-typedef)
check file and block aliases, mixed declarators, static and automatic
initialization, persistence and whole-array sizes. A C++ provider swaps
two slots and calls back into C through an adjusted parameter. Rejections
cover a zero bound, a conflicting typedef, excess elements and writes
to const slots or targets. C++ controls check adjustment and slot
qualification (N3096 §§6.2.4, 6.3.2.1, 6.5.3.4, 6.5.16, 6.7, 6.7.3,
6.7.6.2–3, 6.7.8 and 6.7.10, N3220 §§6.2.4, 6.3.2.1, 6.5.4.4, 6.5.17.1,
6.7.1, 6.7.4.1, 6.7.7.3–4, 6.7.9 and 6.7.11, C++ [dcl.typedef],
[dcl.fct], [dcl.link] and [expr.assign]).

The [static pointer tables](../tests/own/c23/pointer-tables) store file
object addresses, array offsets, string literals and null pointers in
file-scope and block-static arrays. They check inferred and inherited
bounds, tentative definitions, designated elements, null padding and
persistent slot updates. Rejections cover an automatic address, a stored
pointer read, excess elements, incompatible types, qualifier loss and
writes to const slots or targets. C++ controls check null padding, writes
through a pointer and assignment to a const slot (N3096 §§6.2.4, 6.2.7,
6.3.2.1, 6.4.5, 6.5.2.1, 6.5.6, 6.5.16, 6.5.16.1, 6.6, 6.7.6.2, 6.7.10
and 6.9.2, N3220 §§6.2.4, 6.2.7, 6.3.2.1, 6.4.5, 6.5.3.2, 6.5.7,
6.5.17.1–2, 6.6, 6.7.7.3, 6.7.11 and 6.9.3, C++ [dcl.init.aggr]
and [expr.assign]).

The [automatic pointer array fixtures](../tests/own/c23/pointer-arrays)
check positional and designated initializers, inferred bounds, empty and
partial lists, string literals and runtime calls. A C++ provider changes
a pointer in the array and writes through another. Rejections distinguish
const pointers from pointers to const objects and cover excess elements,
qualifier loss and incompatible types. C++ controls check source order and
assignment to a const pointer (N3096 §§6.3.2.1, 6.5.2.1, 6.5.6, 6.5.16,
6.7.6.2 and 6.7.10, N3220 §§6.3.2.1, 6.5.3.2, 6.5.7, 6.5.17.1, 6.7.7.3
and 6.7.11, C++ [dcl.init.list] and [expr.assign]).

The [nested pointer fixtures](../tests/own/c23/nested-pointer) check
writes to a pointer and its target, typedefs, static storage, `sizeof`,
`&*p` on a null pointer and conversions through `void *`. A C++ provider
passes a pointer array to C to check parameter adjustment and stride.
C permits adding `const` to the immediately pointed-to pointer. Only C++
allows conversion from `int **` to `const int *const *`. Rejections also
cover `void **`, unsafe qualification changes and writes through const
lvalues (N3096 §§6.2.4, 6.3.2.3, 6.5.3.2, 6.5.3.4, 6.5.4, 6.5.6, 6.5.15–16,
6.5.16.1, 6.7.6.1, 6.7.6.3 and 6.7.8, N3220 §§6.2.4, 6.3.2.3, 6.5.4.2,
6.5.4.4, 6.5.5, 6.5.7, 6.5.16, 6.5.17.1–2, 6.7.7.2, 6.7.7.4 and 6.7.9,
C++ [conv.qual]).

The [character pointer cast fixtures](../tests/own/c23/character-casts)
access integer representations through plain, signed and unsigned character
pointers. They check the last byte, copy a representation in address order
and reload typed values after clearing every byte. Other cases exercise
typedefs, explicit qualifier changes and single evaluation of a call.
Rejections cover implicit pointer conversions, qualifier loss and a write
through a pointer to const. C++ controls use an unsigned character pointer
and reject implicit conversion (N3096 §§6.2.6.1, 6.3.2.3, 6.5, 6.5.2.1–2,
6.5.4, 6.5.16, 6.5.16.1, 6.7.8 and 6.7.10, N3220 §§6.2.6.1, 6.3.2.3,
6.5.1, 6.5.3.2–3, 6.5.5, 6.5.17.1–2, 6.7.9 and 6.7.11, C++ [basic.lval],
[expr.reinterpret.cast] and [conv.ptr]).

The [typed pointer cast fixtures](../tests/own/c23/typed-pointer-casts)
restore pointers to integer objects from void pointers, including through
typedefs. They check single evaluation, explicit qualifier changes and null
pointers formed from constant zero or `nullptr`. Rejections cover implicit
qualifier loss and incompatible uses of typed null pointers. C++ controls
check explicit and implicit conversions from void pointers
(N3096 §§6.3.2.3, 6.5.4, 6.5.15, 6.5.16.1, 6.7.8 and 6.8.6.4,
N3220 §§6.3.2.3, 6.5.5, 6.5.16, 6.5.17.2, 6.7.9 and 6.8.7.5,
C++ [conv.ptr], [expr.static.cast] and [expr.const.cast]).

The [void pointer cast fixtures](../tests/own/c23/void-pointer-casts) check
address preservation and single evaluation of nested calls. An explicit cast
can remove `const` from a pointer to a writable object. Implicit qualifier
loss requires a diagnostic. Both `(void *)0` and `(const void *)0` yield
null pointers, but only the former is a null pointer constant in C. C++
controls check the explicit conversion back to an object pointer
(N3096 §§6.3.2.3, 6.5.2.2, 6.5.4, 6.5.15, 6.5.16.1 and 6.8.6.4,
N3220 §§6.3.2.3, 6.5.3.3, 6.5.5, 6.5.16, 6.5.17.2 and 6.8.7.5,
C++ [conv.ptr] and [expr.static.cast]).

The [null pointer constant fixtures](../tests/own/c23/ice-null) use
zero-valued integer constant expressions in pointer initializers, assignments,
arguments, returns, comparisons and conditional operands. They check unsigned
wraparound, unevaluated operands and casts to `void *`. Rejections distinguish
a runtime zero and a nonzero constant. C++ accepts a zero integer literal but
rejects `4 - 4` as a pointer return value (N3096 §§6.3.2.3, 6.5.2.2, 6.5.3.4,
6.5.4, 6.5.9, 6.5.15, 6.5.16.1, 6.6, 6.7.10 and 6.8.6.4, N3220 §§6.3.2.3,
6.5.3.3, 6.5.4.4, 6.5.5, 6.5.10, 6.5.16, 6.5.17.2, 6.6, 6.7.11 and
6.8.7.5, C++ [conv.ptr]).

The [pointer conditional fixtures](../tests/own/c23/pointer-conditional)
check which operand runs and how the result type accounts for null pointer
constants, pointed-to qualifiers and void pointers. They reject incompatible
operands and assignment to a conditional result in C. A C++ control assigns
through a conditional with matching pointer lvalues (N3096 §§6.3.2.3,
6.5.15–16, N3220 §§6.3.2.3, 6.5.16 and 6.5.17.1, C++ [expr.cond]).

The [constant expression fixtures](../tests/own/c23/constant-comma) check
unevaluated comma expressions in conditional and short-circuit initializers.
Both operands must satisfy their constraints. The right operand still
determines the type of the comma expression. A static assertion rejects an
evaluated comma in C and a C++ control accepts it (N3096 §§6.5.13–15,
6.5.17 and 6.6, N3220 §§6.5.14–16, 6.5.18 and 6.6).

The [unevaluated void casts](../tests/own/c23/sizeof-void-cast) use
`sizeof` on comma expressions in a case label, a fixed bound and a static
assertion. An increment executes only outside `sizeof`. Rejections cover
void operands of `sizeof` and addition, and an evaluated comma in a static
assertion. C++ controls check the bound and reject a void operand
(N3096 §§6.5.3.4, 6.5.4, 6.5.6, 6.5.17, 6.6, 6.7.6.2, 6.7.11 and
6.8.4.2, N3220 §§6.5.4.4, 6.5.5, 6.5.7, 6.5.18, 6.6, 6.7.7.3, 6.7.12
and 6.8.5.3, C++ [expr.sizeof] and [expr.comma]).

The [row pointer size fixtures](../tests/own/c23/sizeof-row-pointer)
distinguish `sizeof(int (*)[3])` from `sizeof(int *[3])`. They compare
the pointer size with the size of a whole array's address and cover
qualified pointers, array aliases, nested dimensions and constant
bounds. Rejections check zero and negative bounds behind a pointer.
C++ controls check grouping, aliases and a zero bound (N3096 §§6.5.3.4,
6.6, 6.7.6.1–2 and 6.7.7–8, N3220 §§6.5.4.4, 6.6, 6.7.7.2–3 and
6.7.8–9, C++ [expr.sizeof] and [dcl.array]).

The [array type size fixtures](../tests/own/c23/sizeof-arrays) check
`sizeof` on fixed arrays with multiple dimensions, computed bounds,
pointer elements and typedef names. A block-static pointer uses the size
of a local array as an offset into file storage. Rejections cover an
incomplete type, nonpositive bounds, a runtime offset and an address
into an automatic array. C++ controls check complete and incomplete
array types (N3096 §§6.2.1, 6.5.3.4, 6.6, 6.7.6.2, 6.7.7–8 and 6.7.10,
N3220 §§6.2.1, 6.5.4.4, 6.6, 6.7.7.3, 6.7.8–9 and 6.7.11,
C++ [expr.sizeof] and [dcl.array]).

The [block-static size fixtures](../tests/own/c23/static-sizeof) use
`sizeof` on visible file objects, automatic arrays and parameters in
bounds and initializers. A bound sees an outer name before the new
declarator ends. The initializer can then use the new object’s own size.
Rejections cover missing names, incomplete arrays, evaluated reads and
automatic addresses. C++ controls check array size and first-call
initialization (N3096 §§6.2.1, 6.5.3.4, 6.6, 6.7.6.2 and 6.7.10,
N3220 §§6.2.1, 6.5.4.4, 6.6, 6.7.7.3 and 6.7.11,
C++ [expr.sizeof] and [stmt.dcl]).

The [self-address fixtures](../tests/own/c23/own-address) pass the address
of an automatic scalar to a function during initialization. The callee
never reads that scalar. Cases cover a grouped declarator hiding an outer
name, earlier objects in the same declaration and a const pointer to const
data. Rejections cover a later name, qualifier loss and an incompatible
pointer argument. C++ controls check visibility during initialization and
reject a later name (N3096 §§6.2.1, 6.5.2.2, 6.5.3.2, 6.7.3 and 6.7.10,
N3220 §§6.2.1, 6.5.3.3, 6.5.4.2, 6.7.4.1 and 6.7.11, C++ [basic.scope.pdecl]).

The [initializer scope fixtures](../tests/own/c23/initializer-scope) check
which names a file-scope initializer can use in casts and `sizeof`.
An object can supply its own size. An incomplete array can supply its
element size before the bound is known. Rejections cover later names,
incomplete types and reads of writable objects (N3096 §§6.2.1, 6.5.3.4,
6.5.4, 6.6 and 6.7.10, N3220 §§6.2.1, 6.5.4.4, 6.5.5, 6.6 and 6.7.11).

The [file-scope bound fixtures](../tests/own/c23/file-extents) use
`sizeof` on earlier objects, including names introduced in the same
declaration. They check composite bounds, internal tables, string
initializers and rejection of variable, negative or oversized arrays
(N3096 §§6.2.1, 6.2.7, 6.5.3.4, 6.6, 6.7.6.2 and 6.9.2,
N3220 §§6.2.1, 6.2.7, 6.5.4.4, 6.6, 6.7.7.3 and 6.9.3).

The [file-scope declarator fixtures](../tests/own/c23/file-declarators)
mix scalars and arrays in one declaration. They check linkage, repeated
names, separate definitions and commas inside conditional expressions and
generic selections. Missing declarators are diagnosed at the next comma or
semicolon (N3096 §§6.2.1–2, 6.2.7, 6.7, 6.7.6, 6.7.10 and 6.9.2,
N3220 §§6.2.1–2, 6.2.7, 6.7.1, 6.7.7.1, 6.7.11 and 6.9.3).

The [inferred array fixtures](../tests/own/c23/infer-arrays) check when
a positional initializer completes a file-scope array. The next declarator
can use the inferred size. An earlier bound still governs excess elements
and zero filling. Other cases check tentative definitions, conflicting
later declarations and writes after initialization (N3096 §§6.2.7,
6.5.3.4, 6.7.10 and 6.9.2, N3220 §§6.2.7, 6.5.4.4, 6.7.11 and 6.9.3).

The [file array expression fixtures](../tests/own/c23/file-expressions)
use arithmetic, character constants and `sizeof` on earlier declarations
in positional initializers. They check inferred bounds, zero-filled tails,
skipped operands and conversion to the destination type. Rejections cover
runtime reads, undeclared names, incomplete arrays, evaluated division by
zero and excess elements. C++ controls check dynamic initialization and
narrowing to an eight-bit unsigned character (N3096 §§6.6 and 6.7.10,
N3220 §§6.6 and 6.7.11, C++ [basic.start.dynamic] and [dcl.init.list]).

The [file array element fixtures](../tests/own/c23/file-elements) exercise
`bool` and signed and unsigned forms of `short`, `long` and `long long`.
They check conversions, bounds retained across typedef spellings and writes
in C and through a separate C++ reader. Native cases assume 16-bit shorts
and 64-bit longs and long longs. Rejections cover incompatible ranks or
bounds, excess elements and a string initializer for an unsigned short array.
C++ controls check writes and narrowing from 256 to `bool` (N3096 §§6.2.5,
6.2.7, 6.3.1.2–3, 6.7.6.2, 6.7.8, 6.7.10 and 6.9.2, N3220 §§6.2.5, 6.2.7,
6.3.1.2–3, 6.7.7.3, 6.7.9, 6.7.11 and 6.9.3, C++ [dcl.init.list]).

The [external const array fixtures](../tests/own/c23/external-const)
check inherited bounds, tentative definitions, integer conversions and
character arrays initialized by lists and strings. A C++ reader verifies
the address and contents of exported C objects. Rejections cover writes,
qualifier loss, conflicting declarations, excess elements and a string
that exceeds the bound. C++ controls check explicit external linkage and
reject a write (N3096 §§6.2.2, 6.2.7, 6.3.1.2–3, 6.3.2.1, 6.4.5, 6.5.16,
6.7, 6.7.3, 6.7.10 and 6.9.2, N3220 §§6.2.2, 6.2.7, 6.3.1.2–3, 6.3.2.1,
6.4.5, 6.5.17.1, 6.7.1, 6.7.4.1, 6.7.11 and 6.9.3, C++ [basic.link],
[dcl.init.aggr], [dcl.link] and [expr.assign]).

The [internal const array fixtures](../tests/own/c23/const-file-arrays)
check inferred and inherited bounds, empty and partial initialization,
integer conversions and the bytes of ordinary strings in character arrays.
A C++ provider exports a separate array with the same name. Rejections
cover writes, qualifier loss on decay, an incomplete tentative definition
and initializers that exceed the bound. C++ controls check inferred bounds,
zero filling and rejection of writes (N3096 §§6.2.1–2, 6.2.7, 6.3.1.2–3,
6.3.2.1, 6.4.5, 6.5.16, 6.7.6.2, 6.7.10 and 6.9.2, N3220 §§6.2.1–2,
6.2.7, 6.3.1.2–3, 6.3.2.1, 6.4.5, 6.5.17.2, 6.7.7.3, 6.7.11 and 6.9.3,
C++ [dcl.init.aggr], [dcl.init.string], [expr.assign] and [dcl.link]).

The [string row fixtures](../tests/own/c23/string-rows) initialize
character matrices with bare and braced strings, adjacent literals,
embedded zeros and character lists. They check designated rows and
planes, padding and persistent writes. Rejections cover long strings,
excess rows and a write to a const element. C permits an exact fit
without a terminator. C++ controls require space for the terminator
and check padding (N3096 §§6.2.4, 6.4.5, 6.5.16 and 6.7.10, N3220
§§6.2.4, 6.4.5, 6.5.17.1 and 6.7.11, C++ [dcl.init.string]).

The [chained matrix designators](../tests/own/c23/row-overlay) select
individual cells and resume positional initialization across row and
plane boundaries. A later scalar replaces one element while a braced
row replaces the entire row and zero-fills its tail. Rejections cover
an invalid column, a nonconstant index, a designator applied to a scalar
and an excess positional element. C++ controls check the corresponding
positional layout and row capacity (N3096 §§6.2.4, 6.6 and 6.7.10,
N3220 §§6.2.4, 6.6 and 6.7.11, C++ [dcl.init.aggr]).

The [matrix designator fixtures](../tests/own/c23/row-designator) check
where positional initialization resumes after a designated row, column
or plane. A new row designator interrupts an unbraced row and leaves
its remaining elements zero. A block-static matrix retains updates
across calls. Rejections cover negative and nonconstant indices and
separate row and column bounds. C++ controls check the equivalent
positional layout and an excess element (N3096 §§6.2.4, 6.6 and 6.7.10,
N3220 §§6.2.4, 6.6 and 6.7.11, C++ [dcl.init.aggr]).

The [matrix brace elision fixtures](../tests/own/c23/row-braces) check
how scalar clauses fill successive rows and planes in automatic and
static arrays. A closing brace leaves the remaining elements of that
subarray zero. Rejections cover excess elements in a flat list, after
a partially filled braced row and inside a braced plane. C++ controls
check a partial final row and excess elements (N3096 §§6.2.4 and 6.7.10,
N3220 §§6.2.4 and 6.7.11, C++ [dcl.init.aggr]).

The [inferred matrix bounds](../tests/own/c23/inferred-rows) check
outer sizes after braced rows, a partial final row, designated gaps
and strings. Cases compare incomplete and complete prior declarations
and check persistent updates in a block-static matrix. Rejections cover
an empty initializer, an excess element, an invalid column and a later
conflicting bound. C++ controls check partial rows and excess elements
(N3096 §§6.2.4, 6.2.7, 6.4.5, 6.5.3.4, 6.7, 6.7.6.2 and 6.7.10,
N3220 §§6.2.4, 6.2.7, 6.4.5, 6.5.4.4, 6.7.1, 6.7.7.3 and 6.7.11,
C++ [dcl.array] and [dcl.init.aggr]).

The [arrays of aliased rows](../tests/own/c23/row-composition) add
outer dimensions to complete row types in typedefs and object declarations.
They check dimension order, inferred bounds, qualifiers and persistent
updates. A C++ observer reads and writes a C matrix through an explicit
declaration. Rejections cover swapped dimensions, conflicting typedefs,
zero bounds, excess elements and a write to a const row. C++ controls
check row counts and incompatible shapes (N3096 §§6.2.4, 6.2.7, 6.5.3.4,
6.5.16, 6.7, 6.7.3, 6.7.6.2, 6.7.8 and 6.7.10, N3220 §§6.2.4, 6.2.7,
6.5.4.4, 6.5.17.1, 6.7.1, 6.7.4.1, 6.7.7.3, 6.7.9 and 6.7.11,
C++ [dcl.typedef], [dcl.array] and [dcl.link]).

The [matrix typedef fixtures](../tests/own/c23/matrix-alias) use file
and block aliases for fixed two-dimensional arrays. They check row sizes,
partial initialization, persistent updates, const elements and repeated
declarations with equivalent bounds. Rejections cover conflicting widths,
a zero bound, an excess element and a write to a const matrix. C++ controls
check partial rows and element qualification (N3096 §§6.2.4, 6.2.7, 6.3.2.1,
6.5.2.1, 6.5.3.4, 6.5.16, 6.7, 6.7.3, 6.7.6.2, 6.7.8 and 6.7.10,
N3220 §§6.2.4, 6.2.7, 6.3.2.1, 6.5.3.2, 6.5.4.4, 6.5.17.1, 6.7.1,
6.7.4.1, 6.7.7.3, 6.7.9 and 6.7.11, C++ [dcl.typedef], [dcl.init.aggr]
and [expr.assign]).

The [external matrix fixtures](../tests/own/c23/external-rows) cover
fixed two- and three-dimensional objects, compatible redeclarations,
tentative definitions, row sizes and partial initialization. C and C++
read each other's matrices and observe updates across translation units.
Rejections check conflicting shapes and qualifiers, excess elements
and rows, and writes to const elements. C++ controls check declarations,
partial initialization and const writes (N3096 §§6.2.2, 6.2.7, 6.5.2.1,
6.5.3.4, 6.5.16, 6.7, 6.7.3, 6.7.6.2, 6.7.10 and 6.9.2, N3220 §§6.2.2,
6.2.7, 6.5.3.2, 6.5.4.4, 6.5.17.1, 6.7.1, 6.7.4.1, 6.7.7.3, 6.7.11
and 6.9.3, C++ [basic.link], [dcl.link], [dcl.init.aggr] and [expr.assign]).

The [internal matrix fixtures](../tests/own/c23/internal-matrix)
check file-scope matrices with two or three dimensions, const elements,
zero filling and writes. Repeated declarations with `extern` retain
internal linkage while a C++ provider exports a separate matrix of the
same name. Rejections cover conflicting ranks and bounds, excess elements
and rows, a nonconstant initializer and a write to a const element.
C++ controls check partial initialization and const elements
(N3096 §§6.2.2, 6.2.4, 6.2.7, 6.5.2.1, 6.5.3.4, 6.5.16, 6.6, 6.7, 6.7.3,
6.7.6.2, 6.7.10 and 6.9.2, N3220 §§6.2.2, 6.2.4, 6.2.7, 6.5.3.2, 6.5.4.4,
6.5.17.1, 6.6, 6.7.1, 6.7.4.1, 6.7.7.3, 6.7.11 and 6.9.3,
C++ [dcl.link], [dcl.init.aggr] and [expr.assign]).

The [internal array fixtures](../tests/own/c23/internal-arrays) check that
a later `extern` declaration retains internal linkage. A C program writes to
its own array and to a separately compiled C++ array with the same name.
Other cases check inferred and inherited bounds, zero filling, tentative
definitions and writes through saved pointers. Rejections cover incomplete
tentative definitions, conflicting bounds or elements, excess values and
duplicate definitions. A C++ control writes to initialized and zero-filled
elements (N3096 §§6.2.2, 6.2.4, 6.2.7, 6.7, 6.7.6.2, 6.7.10, 6.9 and 6.9.2,
N3220 §§6.2.2, 6.2.4, 6.2.7, 6.7.1, 6.7.7.3, 6.7.11, 6.9.1 and 6.9.3).

The [writable array fixtures](../tests/own/c23/writable-arrays) check
positional initializers for file-scope `int` and `unsigned int` arrays.
A C program and a separately compiled C++ reader verify literal conversions,
zero-filled tails and subsequent writes. Rejection cases cover extra elements,
missing elements between commas and missing separators (N3096 §§6.2.7,
6.3.1.3, 6.7.10 and 6.9.2, N3220 §§6.2.7, 6.3.1.3, 6.7.11 and 6.9.3).

The [file-scope array fixtures](../tests/own/c23/initialization/file-scope-empty-arrays)
check that an earlier declaration can supply the bound for an empty initializer.
A later declaration comes too late. Other cases cover a tentative definition,
conflicting bounds and duplicate definitions. A C++ control reads and writes
the zero-initialized elements (N3096 §§6.2.7, 6.7.6.2, 6.7.10 and 6.9.2,
N3220 §§6.2.7, 6.7.7.3, 6.7.11 and 6.9.3).

The [writable file string fixtures](../tests/own/c23/file-strings) check
plain, signed and unsigned character arrays with internal and external
linkage. Identical strings initialize independent writable objects. Earlier
bounds determine exact fits and padding. A separately compiled C++ reader
checks high bytes and writes to all three element types. Other cases cover
empty and positional lists, tentative definitions, excess values, short
bounds and incompatible strings. C++ controls check writes and the required
terminator (N3096 §§6.2.2, 6.2.5, 6.2.7, 6.4.5, 6.7.10 and 6.9.2, N3220
§§6.2.2, 6.2.5, 6.2.7, 6.4.5, 6.7.11 and 6.9.3, C++ [dcl.init.string]).

The [block-scope static string fixtures](../tests/own/c23/static-strings)
check distinct writable arrays across calls, optional braces, inferred sizes,
concatenation, embedded zeros, exact fits and padding. High byte checks
assume eight-bit bytes. Rejections cover short bounds, extra initializers,
wide strings and writes to const elements. C++ controls check persistence
and the required terminator (N3096 §§6.2.4, 6.4.5, 6.5.16 and 6.7.10,
N3220 §§6.2.4, 6.4.5, 6.5.17.1 and 6.7.11, C++ [dcl.init.string]).

The [string element fixtures](../tests/own/c23/string-elements) distinguish
whole character array initialization from subscripting a string to initialize
one element. They check concatenation, inferred bounds, pointer elements
and a runtime index that increments once. Rejections cover a pointer index,
a character value used as a pointer, a runtime index in a static initializer
and an overlong string. C++ controls exercise indexing and require space for
the terminator (N3096 §§6.3.2.1, 6.4.5, 6.5.2.1, 6.6 and 6.7.10,
N3220 §§6.3.2.1, 6.4.5, 6.5.3.2, 6.6 and 6.7.11, C++ [expr.sub] and
[dcl.init.string]).

The [byte string fixtures](../tests/own/c23/byte-strings) initialize
automatic `signed char` and `unsigned char` arrays from ordinary strings.
They check inferred lengths, concatenation, embedded zeros, exact fits,
padding and high bytes on targets with eight-bit bytes. Rejections cover short bounds,
incompatible elements, wide literals, writes to const elements and passing
a signed character array to a `char *` parameter. C++ accepts both element
types for ordinary strings, requires space for the terminator and rejects a
UTF-8 literal for `signed char` (N3096 §§6.2.5, 6.4.5, 6.5.2.2, 6.5.16 and
6.7.10, N3220 §§6.2.5, 6.4.5, 6.5.3.3, 6.5.17.1 and 6.7.11,
C++ [dcl.init.string]).

The [character array fixtures](../tests/own/c23/expressions/fixed-char-array)
check ordinary string initializers with inferred, explicit and previously
declared bounds. C and C++ readers verify embedded zeros, high bytes, padding
and distinct objects. C permits an exact fit without the final null character.
The C++ control rejects that definition (N3096 §§6.2.7, 6.4.5 and 6.7.10,
N3220 §§6.2.7, 6.4.5 and 6.7.11, C++ [dcl.init.string]).

The [integer element fixtures](../tests/own/c23/integer-elements) check
array sizes, pointer strides and conversions for signed char, bool, and the
signed and unsigned forms of short, long and long long. They check
const access and distinguish long from long long at calls even when their
sizes match (N3096 §§6.2.5, 6.3.1.2–3, 6.5.2.1–2, 6.5.6 and 6.7.10,
N3220 §§6.2.5, 6.3.1.2–3, 6.5.3.2–3, 6.5.7 and 6.7.11).

The [array range fixtures](../tests/own/c23/array-range) check inferred
bounds, omitted elements, both orders of pointer addition and the value
read through a postincremented pointer. The rejection controls cover excess
elements and modification of a const pointer (N3096 §§6.3.2.1, 6.5.2.4,
6.5.6, 6.5.9, 6.5.16.2 and 6.7.10, N3220 §§6.3.2.1, 6.5.3.5, 6.5.7,
6.5.10, 6.5.17.3 and 6.7.11).

The [search controls](../tests/own/c23/search) exercise both subscript
orders, binding of an unbraced else and nested assignment (N3096 §§6.5.2.1,
6.5.16, 6.8.4.1 and 6.8.5.1, N3220 §§6.5.3.2, 6.5.17.1, 6.8.5.2 and
6.8.6.2). Nested assignment and writes to subscripted objects need their
own positive implementation evidence.

The [for-loop controls](../tests/own/c23/for-loops) exercise successive
loops, zero trips, shadowing, scope errors, unsigned wrap and discarded
steps (N3096 §§6.2.1, 6.2.5, 6.5.2.4, 6.5.3.1 and 6.8.5.3, N3220
§§6.2.1, 6.2.5, 6.5.3.5, 6.5.4.1 and 6.8.6.4).

The [element update fixtures](../tests/own/c23/index-update) check nested
indices, signed and unsigned elements, zero initialization, reversed
subscripts and modification through qualified pointers. Two rejection
controls distinguish incompatible signed and unsigned pointer arguments
(N3096 §§6.5.2.1–2, 6.5.16.1, N3220 §§6.5.3.2–3, 6.5.17.2).

The [shift fixtures](../tests/own/c23/expressions/shifts) check independent
integer promotions, the left operand's result type, precedence and the
promoted width limit (N3096 §§6.5.7 and 6.6, N3220 §§6.5.8 and 6.6).
The execution case uses defined counts and representable signed results.
The five assertion cases require constant evaluation, including unevaluated
subexpressions. A diagnostic on unsupported assertion syntax gives no
evidence about the shift constraint.

The [integer conditional fixtures](../tests/own/c23/expressions/conditional)
cover precedence, nested choices, mixed signedness and unselected divisions
(N3096 §6.5.15, N3220 §6.5.16). Both arms must satisfy constraints even
though only one executes. Four located rejection cases exercise malformed
operands, missing colons and undeclared names. The assertion case separately
requires integer constant expression support.

The [compound assignment case](../tests/own/c23/expressions/loop-integer-compound)
checks signed, unsigned and mixed-width loop updates. Arithmetic takes
place in the common type before conversion back to the destination
(N3096 §§6.3.1.8 and 6.5.16.2, N3220 §§6.3.1.8 and 6.5.17.3).

The [unsigned byte cases](../tests/own/c23/byte-range) check conversions
to eight-bit unsigned elements, partial array initialization, high-byte
reads and one-past pointers on a zero-trip path. The constraints cover
both dropping a qualifier at a call and writing a const element (N3096
§§6.3.1.3, 6.5.2.1–2, 6.5.16 and 6.7.10, N3220 §§6.3.1.3, 6.5.3.2–3,
6.5.17 and 6.7.11).

The [fixed string argument cases](../tests/own/c23/expressions/fixed-string-arguments)
compare decay of ordinary C and C++ string literals. C passes a pointer to
plain char and C++ preserves const. Neither control writes through a
literal pointer. Runtime cases read across an embedded zero and verify
the final terminator. The C acceptance case also depends on typedef
support (N3096 §§6.3.2.1, 6.4.5 and 6.5.2.2, N3220 §§6.3.2.1, 6.4.5
and 6.5.3.3, C++26 [lex.string] and [conv.array]).

The [integer cast cases](../tests/own/c23/expressions/integer-casts)
cover cast precedence, boolean conversion, signed and unsigned results
and byte reads. A high-bit LP64 operand distinguishes narrowing before a
shift from narrowing its result (N3096 §§6.5.4 and 6.5.7, N3220 §§6.5.5
and 6.5.8).

The [byte comparison cases](../tests/own/c23/string-compare) exercise
promotion of automatic unsigned char objects, scope and return constraints
and a terminal loop with no controlling expression (N3096 §§6.3.1.1,
6.8.5.3 and 6.8.6.4, N3220 §§6.3.1.1, 6.8.6.4 and 6.8.7.5). A rejection
of an unsupported local declaration alone does not establish the constraint
on writing through a const-qualified lvalue.

The [string length cases](../tests/own/c23/string-length) check automatic
character array storage, exact bounds, terminators, zero padding, pointer
copies and pointer differences. The integer stride check distinguishes
element counts from byte offsets (N3096 §§6.4.5, 6.5.6 and 6.7.10,
N3220 §§6.4.5, 6.5.7 and 6.7.11).

The [loop jump cases](../tests/own/c23/loop-jumps) exercise the first
iteration and retest of a do loop, the for increment on continue, and the
nearest break destination. They also check null statements and body scope
(N3096 §§6.8.3, 6.8.5 and 6.8.6, N3220 §§6.8.4, 6.8.6 and 6.8.7).

The switch cases (#4099) exercise promotion, converted duplicates,
fallthrough, trailing labels and the nearest break and continue targets.
The [computed labels](../tests/own/c23/switch-ice) exercise nested
conditionals, short-circuit evaluation, integer casts, unevaluated operands
of `sizeof` and duplicate detection after conversion to the promoted
control type (N3096 §§6.6 and 6.8.4.2, N3220 §§6.6 and 6.8.5.3).

The [switch entry fixtures](../tests/own/c23/switch-entry) compare
fallthrough with direct entry past initialized automatic declarations.
They assign skipped scalars and array elements before reading them,
check shadowing and count initializer effects after jumps into
`for` and `while` bodies. Rejections cover duplicate cases and repeated
declarations in the same block. C++ controls allow a jump past a scalar
declaration with vacuous initialization and reject a jump past an explicit
initializer (N3096 §§6.2.1, 6.2.4, 6.7, 6.7.10, 6.8.1–2, 6.8.4.2,
6.8.5.1 and 6.8.5.3, N3220 §§6.2.1, 6.2.4, 6.7.1, 6.7.11, 6.8.2–3,
6.8.5.3, 6.8.6.2 and 6.8.6.4, C++ [stmt.dcl]).

The sizeof group (#3593, #3619, #3771) covers integer and pointer
type names, operand precedence, array and string bounds, and suppression
of evaluation. The pointer size fixture uses a C++ consumer. Variable-length
types are tracked separately under #3422.

The loop comma cases (#3975) observe assignment and call effects,
including the step after continue. They cover discarded expressions.
Value-producing commas require separate controls.

The typedef-chain group (#3498) pairs earlier file-scope aliases with
function declarations and definitions. It checks the ordinary name space,
prototype scope, inherited qualifiers and a C++ caller.

The [typedef cast cases](../tests/own/c23/typedef-casts) check cast
precedence, qualification and conversion to bool from a wide integer.
When a parameter or local object hides the typedef, the same parentheses
group an expression. The conversion checks assume eight-bit bytes and
16-bit shorts (N3096 §§6.2.1, 6.5.4 and N3220 §§6.2.1, 6.5.5).

Pointer typedef cases (#3515) distinguish qualification of a pointer
from qualification of its target. The run cases include array decay into
a pointer alias and prototype compatibility with void pointers.

The sizeof alias cases (#3637) check declaration order, inherited
qualification and name hiding by function parameters and block locals.

The value comma fixtures (#4101) check left-to-right effects,
short circuiting, argument and initializer boundaries, and the array decay
inside sizeof. A separate C++ control takes the address of a comma result.
The C non-lvalue rejection is pending until unary address-of can distinguish
a non-lvalue from an unsupported operand. A rejection at the operator
alone does not establish coverage.

Assignment values (#4102) exercise converted results, right association,
short circuiting, unevaluated operands and the non-lvalue requirement.
These cases avoid unsequenced changes to the same object.

The narrow local cases (#4103) exercise bool conversion before narrowing,
plain char signedness, integer promotion and const constraints. The runtime
cases assume eight-bit bytes, 16-bit short and 32-bit int.

The null argument and comparison group (#3531, #3543, #3882) pairs
null and live pointer inputs with both equality operand orders. The C++
observer checks qualified pointer calls across a translation-unit boundary.

The pointer store group (#4051) checks grouped `(void *)0`, integer
zero and `nullptr` in initializers, assignments, comparisons and calls.
The `<stddef.h>` case checks the platform definition of `NULL` (N3096
§7.21). Separate C++ controls accept zero and `nullptr` and reject an
implicit conversion from `void *` to `int *`.

The external integer group (#3547, #3553) links C providers to C++
consumers to test zero initialization, compatible repeated declarations
and the effect of a single initializer. A second external definition
violates N3096 §6.9p5. Its rejection is a YCXX diagnostic check and
does not count as a required C23 diagnostic.

The [hosted argument fixtures](../tests/own/c23/hosted-args) use
`char **argv`, `char *argv[]` and equivalent typedef names. They check the
null pointer at `argv[argc]`, modify the parameters and restore the first
byte of the program name after a write when the count is positive.
Both parameter spellings exercise explicit return and fallthrough.
Rejections cover a bare return and incompatible pointer types. C++ controls
check the null pointer, fallthrough and a bare return (N3096 §§5.1.2.2.1,
5.1.2.2.3, 6.5.2.1–2, 6.5.6, 6.7.6.3, 6.7.8, 6.7.10 and 6.8.6.4,
N3220 §§5.1.2.3.2, 5.1.2.3.4, 6.5.3.2–3, 6.5.7, 6.7.7.4, 6.7.9,
6.7.11 and 6.8.7.5, C++ [basic.start.main] and [stmt.return]).

The hosted return group (#3556) exercises an empty `main`, statements
before the closing brace and both outcomes of a conditional return. A
C++ control uses the same branch. A bare `return` in the C entry point
still violates the return statement constraint.

The file-scope reads (#3558) distinguish a visible earlier declaration
from a later definition. They test local and parameter shadowing and
read an external object before and after writes from a C++ provider.

The unary address group (#4105) checks that `&*p` can preserve a null
pointer and that taking the address of an indexed element evaluates
the index once without loading the element. The one-past case only
forms the address. A separate C++ observer checks object identity.

Prefix and postfix updates (#4106) compare the result and the stored
value in separate evaluations. Narrow wrap cases assume 8-bit bytes and
16-bit shorts. The boolean cases require nonzero conversion of both
−1 and 2. Taking the address of a prefix result distinguishes the C
constraint from the C++ lvalue control.

Narrow function signatures (#4107) distinguish plain, signed and
unsigned character types. C callers and providers exchange twelve
arguments with C++ peers. The fixtures require 8-bit bytes and 16-bit
shorts and check boolean conversion before narrowing.

File-scope static assertions (#3574) cover both keyword spellings, an
optional message and ordinary integer constant expressions. The overflow
check assumes a 32-bit int. Unevaluated division remains valid while
an undeclared name in a skipped operand still requires a diagnostic.

The generic selection fixtures (#3566) check compatible integer types,
duplicate associations, default selection and diagnostics in unselected
expressions. Call counters distinguish evaluation from type checking.
A selected lvalue retains the identity of its object.

The `auto-storage` cases distinguish omitted initializers from empty initialization.
They exercise first stores to scalars, pointers and array elements, including
loop initializers that execute even when the body never runs. No case depends
on the contents of indeterminate storage.

The `typed-objects` cases check compatible declarations, tentative definitions
and distinctions between integer types. A C++ consumer checks initial zeroes,
writes the C objects and supplies the objects declared only with `extern`.

The `indirect-stores` cases check destination qualification, the converted
assignment result and evaluation of a subscript exactly once. The counted
compound store requires a call in the subscript. The conversion case assumes
eight-bit bytes. A C++ control checks the value category of an assignment.

`simple-counted.run.c` also checks a function call in the destination
subscript when the stored value is used as an expression.

The `compound-values` cases check every integer compound operator, pointer
steps, converted results and one evaluation of each operand. The numeric
controls assume eight-bit bytes and 32-bit `int`.

The `internal-objects` cases check file-scope `static`, inherited linkage,
multiple tentative definitions and persistent storage. The address checks
also require pointer results. Two rejection cases require support for
qualified file-scope objects before they can reach the annotated line.
The initialized case also requires an unsigned initializer and a file-scope
`const int` definition.

The `pointer-results` cases check declaration compatibility, pointer conversions
on return, qualifier loss and object identity. A C++ peer checks a pointer
passed in both directions across a C function call.

The `integer-initializers` cases exercise constant evaluation, skipped operands,
typed conversions, zero initialization and C linkage for file-scope `const`.
Numeric cases assume eight-bit bytes, 16-bit shorts and 32-bit `unsigned int`.

Block-scope static integer tests cover persistence across calls, shadowing,
constant initialization and independent storage in a C and C++ header pair.
A C++ control exercises dynamic initialization.

The [block-static matrix fixtures](../tests/own/c23/static-rows) check
two- and three-dimensional integer arrays with omitted, empty and nested
initializers. They verify zero filling, constant expressions, row stride
and persistence across calls. Braced string rows check exact fit, padding
and an omitted row. Rejections cover nonpositive bounds, excess
elements and rows, a parameter read in an initializer and a write to a
const element. C++ controls check persistence and const elements
(N3096 §§6.2.4, 6.4.5, 6.5.2.1, 6.5.3.4, 6.5.6, 6.5.16, 6.6, 6.7.3, 6.7.6.2
and 6.7.10, N3220 §§6.2.4, 6.4.5, 6.5.3.2, 6.5.4.4, 6.5.7, 6.5.17.1, 6.6,
6.7.4.1, 6.7.7.3 and 6.7.11, C++ [dcl.init.aggr], [stmt.dcl] and
[expr.assign]).

The [block-scope static arrays](../tests/own/c23/static-block-arrays)
retain writes and addresses across calls. A nested declaration hides an
outer array and has its own storage. The fixtures check omitted, empty and
partial initializers, conversion to `bool` and narrowing to an eight-bit
`unsigned char`. Rejections cover excess elements, a parameter initializer
and a write to a const element. The C++ control initializes an array from
the first call’s argument (N3096 §§6.2.1–2, 6.2.4, 6.3.1.2–3, 6.3.2.1,
6.5.2.1, 6.5.16 and 6.7.10, N3220 §§6.2.1–2, 6.2.4, 6.3.1.2–3, 6.3.2.1,
6.5.3.2, 6.5.17.1 and 6.7.11, C++ [stmt.dcl]).

Block-scope constant unsigned tables exercise array decay, converted values,
zero-filled tails, bounds, and separate storage across translation units.

Pointer condition checks cover C integer results, single evaluation,
skipped calls and the integer-only switch constraint. The frontend records
an omitted automatic initializer on the local declaration (#3971). It does
not track definite assignment on every path. In particular, `int *p;`
followed by `return !p;` can compile despite the undefined read (N3096
§6.3.2.1p2). This is outside portable rejection coverage. A store before
the test or a skipped right operand in `0 && !p` avoids that read (#3928).

Pointer ordering cases use positions within one array, including one past
the end. Independent call counters allow either operand order. The equality
control distinguishes comparison with a void pointer from ordering.

Omitted-bound array tests distinguish declaration-only objects from tentative
definitions. Separate C and C++ consumers check zero initialization and writes.
An earlier sizeof operand still sees an incomplete type.

Composite array tests check the bound visible at each declaration. The
Clang case with an undersized definition is syntax-only in the portable
suite. Native storage checks use YCXX providers with separate peer consumers.

The [short table declarations](../tests/own/c23/declarations/short-tables)
check file-scope `static const unsigned short` arrays with direct and
aliased element types. Repeated declarations must agree on the bound and
element qualification. A tentative definition with internal linkage needs
a complete type, and a written constant bound must be positive
(N3096 §§6.7.6.2, 6.9.2 and N3220 §§6.7.7.3, 6.9.3).

The [short table initializers](../tests/own/c23/initialization/short-tables)
cover full and partial positional lists, trailing commas and signed and
unsigned operands converted to `unsigned short` (N3096 §6.7.10 and N3220
§6.7.11). The rejection cases locate malformed separators, excess entries,
incompatible declarations and a second definition after an intervening
tentative declaration. A C++ control checks list-initialization narrowing.

The [byte table cases](../tests/own/c23/initialization/byte-tables)
cover conversion to `unsigned char` at the eight-bit boundary, omitted
tails and repeated declarations (N3096 §§6.3.1.3, 6.7.10, 6.9.2 and
N3220 §§6.3.1.3, 6.7.11, 6.9.3). Redeclarations with plain `char` or
`unsigned short` elements are incompatible. The C++ control checks
that 256 narrows for an eight-bit byte but fits an unsigned short.

The [braced element fixtures](../tests/own/c23/braced-elements) initialize
integer and pointer elements with empty or single-value lists, including
trailing commas. They check inferred bounds, designators, replacement,
matrix rows and persistence across calls. An automatic array accepts
either permitted order of initializer effects. Rejections cover excess
values even in a replaced element, a nonconstant static initializer and
qualifier loss. C++ controls check empty and single-value lists and
reject a second value (N3096 §§6.2.4, 6.3.1.2–3, 6.5.16.1, 6.5.17, 6.6,
6.7.6.2 and 6.7.10, N3220 §§6.2.4, 6.3.1.2–3, 6.5.17.2, 6.5.18, 6.6,
6.7.7.3 and 6.7.11, C++ [dcl.init.aggr] and [dcl.init.list]).

The [braced scalar initializers](../tests/own/c23/scalar-braces) check
a single expression with or without a trailing comma. They cover automatic
integers and pointers, persistent block statics, file-scope conversions and
empty initializers alongside other declarators. Rejections cover excess
values, malformed lists, an invalid pointer conversion and a nonconstant
static initializer. C++ controls check pointer initialization and narrowing
to `bool` (N3096 §§6.2.4, 6.3.1.2–3, 6.3.2.3 and 6.7.10, N3220 §§6.2.4,
6.3.1.2–3, 6.3.2.3 and 6.7.11, C++ [dcl.init.list]).

The [array initializer effects](../tests/own/c23/array-effects) cover calls,
assignments, updates, subscripts and nested comma expressions. Two calls that
advance one counter may run in either order in C. The C++ control requires
source order. An overridden initializer may run once or be skipped, but its
operands and call arguments must still meet their constraints. A designator
still requires a constant index (N3096 §6.7.10, N3220 §6.7.11,
C++ [dcl.init.list]).

The [automatic array initializer fixtures](../tests/own/c23/array-expressions)
use parameters and local values in positional and designated initializers.
They check inferred bounds, replacement of earlier values, zero-filled gaps,
conversion to `bool` and narrowing to eight-bit bytes. Logical and conditional
operators skip division by zero. Rejections cover runtime indices, static
initialization from a parameter, excess elements, names declared later and
pointer-to-integer initialization. C++ controls check positional initialization
and rejection of narrowing (N3096 §§6.2.1, 6.3.1.2–3, 6.5.13–15, 6.5.16.1,
6.6 and 6.7.10, N3220 §§6.2.1, 6.3.1.2–3, 6.5.14–16, 6.5.17.2, 6.6 and
6.7.11, C++ [dcl.init.aggr] and [dcl.init.list]).

The [static array designators](../tests/own/c23/static-designators)
check inferred bounds at file and block scope, positional continuation
after a designator, replacement, element conversions and zero-filled gaps.
A block-static array retains a change across calls. Rejections cover
negative, excessive and nonconstant indices, an excess positional element,
a missing equals sign and an undeclared name in an overridden initializer.
C++ controls check positional initialization and reject an array designator
(N3096 §§6.2.1, 6.2.4, 6.3.1.2–3, 6.6 and 6.7.10, N3220 §§6.2.1, 6.2.4,
6.3.1.2–3, 6.6 and 6.7.11, C++ [dcl.init.aggr]).

The [array index designators](../tests/own/c23/initialization/index-designators)
check that a positional initializer follows the most recent designator.
A later initializer for the same element overrides the earlier value.
The greatest initialized index determines an omitted bound, even when
the final designator selects a lower index (N3096 §6.7.10 and N3220
§6.7.11, paragraphs 18, 20 and 23). Within a designator, `sizeof` sees
the new array even when it hides an outer array of a different size.
An array with an inferred bound remains incomplete until its initializer
ends. Rejection cases also cover invalid indices, excess elements and
malformed punctuation. The C++ control rejects an
array designator.

## Procedural C workloads

The [procedural suite](../tests/own/c23/procedural) for [#4082] has ten
standalone `.run.c` files and one [mixed case](../tests/own/c23/procedural/mixed/README.md).
The table gives fixture names relative to `procedural/`. The clause mappings
describe what each program checks. The string routines implement their own
loops, so these cases provide no evidence about the system library. The
mixed row covers the two C definitions. The C++ consumer uses C language
linkage under C++26 [dcl.link].

| Fixture | Observable check | N3096 | N3220 |
| --- | --- | --- | --- |
| `fibonacci.run.c` | Two recursive calls use the caller's original argument and sum to 987 for input 16. | §6.5.2.2 ¶9, §6.5.6 | §6.5.3.3 ¶9, §6.5.7 |
| `factorial.run.c` | Multiplication converts `unsigned` to `unsigned long long` and preserves all digits of 20 factorial. | §6.3.1.8, §6.5.2.2 ¶9, §6.5.5 | §6.3.1.8, §6.5.3.3 ¶9, §6.5.6 |
| `gcd.run.c` | The loop tests the divisor before taking the remainder, including when either input is zero. | §6.5.5, §6.8.5.1 | §6.5.6, §6.8.6.2 |
| `binary-search.run.c` | Integer division selects the midpoint. The search returns the first duplicate and guards the final subscript at the end of the range. | §6.5.2.1, §6.5.5, §6.5.13, §6.8.5.1 | §6.5.3.2, §6.5.6, §6.5.14, §6.8.6.2 |
| `insertion-sort.run.c` | Nested loops shift elements through an adjusted array parameter. The left boundary check guards the preceding element and both sentinels survive. | §6.5.2.1, §6.5.13, §6.5.16.1, §6.7.6.3 ¶6, §6.8.5.1, §6.8.5.3 | §6.5.3.2, §6.5.14, §6.5.17.2, §6.7.7.4 ¶6, §6.8.6.2, §6.8.6.4 |
| `string-length.run.c` | Pointer subtraction measures concatenated literals and an initialized character array before and after replacing its embedded null. | §6.4.5, §6.5.6, §6.7.10 | §6.4.5, §6.5.7, §6.7.11 |
| `string-compare.run.c` | Casts of subscripted characters to `unsigned char` give the correct ordering across the 0x7f/0x80 boundary. | §6.5.2.1, §6.5.4, §6.5.8, §6.5.15 | §6.5.3.2, §6.5.5, §6.5.9, §6.5.16 |
| `array-sum.run.c` | `total += *first++` uses each old pointer value once and stops at the exclusive end, including a one-past pointer. | §6.5.2.4, §6.5.3.2, §6.5.6, §6.5.16.2 | §6.5.3.5, §6.5.4.2, §6.5.7, §6.5.17.3 |
| `histogram.run.c` | Empty initialization clears every bin. Two calls increment caller-owned bins through adjusted array parameters. | §6.5.2.1, §6.5.3.1, §6.7.6.3 ¶6, §6.7.10 | §6.5.3.2, §6.5.4.1, §6.7.7.4 ¶6, §6.7.11 |
| `crc32.run.c` | Unsigned right shifts, low-bit tests and conditional XOR feedback yield `0xcbf43926` for bytes 49 through 57. | §6.5.7, §§6.5.10–6.5.11, §6.5.15, §6.5.16.2 | §6.5.8, §§6.5.11–6.5.12, §6.5.16, §6.5.17.3 |
| `mixed` | Separately compiled minimum and maximum functions have external linkage and scan full and partial ranges. | §6.2.2, §6.5.2.1, §6.8.5.3, §6.9.1 | §6.2.2, §6.5.3.2, §6.8.6.4, §6.9.2 |

On x86-64 Linux, run the [milestone runner](../tests/daemon/c23_procedural.py)
with the path to a built YCXX executable.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural.py build/bin/ycxx
```

The runner writes 66 JSON records for 11 workloads in three compatibility
profiles, each run cold and resident. A failed build remains in the results.
These runs count as 11 distinct fixtures in the inventory.

[#4082]: https://github.com/yrashk/ycxx/issues/4082

## Structure and callback workloads

[Milestone 3](https://github.com/yrashk/ycxx/issues/4401) exercises an
intrusive list, binary tree, open-addressed hash table, record ring buffer,
tagged union evaluator, callback state machine, comparator sort and
[two C providers with a C++ caller](../tests/own/c23/structures/mixed).
The caller supplies a callback and checks the returned structure.
Each program checks its own results and returns zero on success.
The ninth inventory entry, `probe.c`, tests changes to the language and
compatibility profile without changing the source. It is part of the mixed
edit sequence. These inputs are separate from the standalone test counts.

Run these commands on x86-64 Linux with the pinned GCC and Clang drivers
configured as for the procedural workloads.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures.py build/bin/ycxx
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_edits.py build/bin/ycxx
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_peers.py build/bin/ycxx
```

The runners emit JSON lines and fail if any expected row fails. The first
requires 48 executions across three profiles, cold and resident. The second
requires 24 edit sequences with trace, worker-count, repair, watch and
restoration checks. The mixed case also varies the record layout and
callback signature. The third requires 32 peer runs, four larger record
controls and 96 mixed ABI runs. Use `--peers-only` in place of the YCXX
path to check just the 36 controls at `-O0` and `-O2`. A passing peer
control provides no evidence of YCXX support.

### Reciprocal C record ABI checks

Run the additional #4857 matrix on Linux x86-64 or AArch64 with the
configured GCC 16.2.0 and Clang 23.1.6, 23.1.8 or 23.1.9 drivers.
The Linux runner records the full version in each row. These patch
versions apply to the native record ABI checks only.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_structures_peers.py --record-abi build/bin/ycxx
```

On Darwin arm64 use the provisioned toolchain environment with GCC 16.2.0
and Clang 23.1.5 or 23.1.8. Run directly on the native host.

```sh
python3 -B tests/daemon/c23_structures_peers.py --record-abi build/bin/ycxx
```

Each host has 48 peer controls and 576 mixed runs. Each of twelve C
providers pairs with its C++ observer at two peer optimization levels on
both peer compilers. The mixed runs reverse compiler roles and check
three YCXX profiles cold and resident. The consumer's driver links.
The cases exercise structure bit-fields by value, union fields through
pointers and callbacks returning small and large structures. Union
values also cross the ABI directly, including signed
and unsigned bit-fields (#4858). Nested values include structures inside
unions and a structure containing a union, with small register results and
24-byte indirect returns (#4859). The pointer cases check object and
callback identity, shared pointees and independent copies (#4860).
Fixed arrays of structures remain embedded in 16- and 24-byte records (#4861).

CI retains the JSON lines as `c23-record-abi-<host>`. Each row records
the peer version, stage commands, statuses and diagnostics. Compare
cold and resident hashes only within the same toolchain and target.
A missing host report leaves that host unmeasured.
Require a successful job as well as all 624 passing rows. The final compiler
identity and daemon checks can fail after the last row is written.

### Reciprocal C callback ABI checks

On each of the same three hosts, run the command above for that host
with `--callback-abi` in place of `--record-abi` (#4901). The callback
matrix extends the native record runner's per-host version checks to
the callback fixtures. The ordinary workload pins stay unchanged.
Each of the first three providers
uses its own `mixed.run.c`, `observer.cpp`, `provider.h`, `api.h` and
`checks.h` from `tests/own/c23/expressions/`.

- `callback-storage` checks function identity, initialization and
  updates through shared objects (#4869).
- `linked-callbacks` replaces callbacks in a variable and table across
  translation units and checks the calls before and after replacement (#4871).
- `callback-parameter-bounds` calls a C++ function through C function
  pointers whose array parameters use omitted, fixed and shadowed bounds (#4875).
- `wide-record-callbacks` exercises callbacks with record values using
  `dispatch.run.c`, `observer.cpp`, `api.h`, `dispatch.h`, `caller.h` and `handlers.h`.

Each host requires 16 peer controls and 192 mixed runs, separate from
the 624 record checks. Both peers run at `-O0` and `-O2`. The mixed runs
use both compiler directions and all three YCXX profiles, cold and
resident. Replace the YCXX path with `--peers-only` to run just the controls.

CI attempts both suites even if the first fails and retains failed rows.
Check `c23-callback-abi-<host>` for all 208 passing rows and require a
successful job. The runner compares hashes of all inputs, both
objects and the executable between cold and resident runs. It also
checks the YCXX binary hash and resident daemon identity. Only a native
execution provides runtime evidence for that host.

### Short enums and stack arguments

Use `--short-enum-abi` for the signed short enum exchange and
`--stack-abi` for records passed after eight or nine integer arguments.
The same platform and supervision rules apply. Each host has four
short enum controls and 48 mixed runs. The four stack fixtures add
cross-peer controls in both directions, giving 32 controls and 192
mixed runs. Inspect `c23-short-enum-abi-<host>` and `c23-stack-abi-<host>`.

In [run 53276444505](https://github.com/yrashk/ycxx/actions/runs/53276444505),
each host passed all 52 short enum checks. Both Linux hosts passed
224/224 stack checks. Darwin arm64 passed 112/224. The 16 GCC/Clang
and 96 GCC/YCXX disagreements returned 62, indicating mismatches in
the intervening integer, all three elements of the second record
and the final integer. The runner records those cases as failures
even when the job accepts the known status
([#5033](https://github.com/yrashk/ycxx/issues/5033)).

## Atomic, initialization and advanced integer cases

On x86-64 Linux with glibc 2.41, the #3434 runner at `037e59ce8` replayed
all 29 added cases. Both peers used `-std=c23 -pedantic-errors`. Neither
peer predefined `__STDC_NO_ATOMICS__` or `__STDC_NO_VLA__`.
YCXX `27e36fa69` reported 19 syntax cases and 10 execution cases
unsupported, leaving the native observations in the inventory empty.

| Fixture group | Scope | GCC 16.2.0 | Clang 23.1.6 | YCXX |
| --- | --- | --- | --- | --- |
| [Atomic types and operations](../tests/own/c23/atomic/README.md) | Six core and one hosted-library case, conditional on atomic support | 7/7 passed | 7/7 passed | 7 unsupported |
| [Initialization](../tests/own/c23/initialization/README.md) | Fixed-size objects, empty initializers and designators | 7/7 passed | 7/7 passed | 7 unsupported |
| [Variably modified types](../tests/own/c23/variably-modified/README.md) | Six required cases and one conditional automatic-storage VLA run | 7/7 passed | 7/7 passed | 7 unsupported |
| [Bit-precise integers](../tests/own/c23/bit-precise/README.md) | Required width and conversion rules, including two tests of the implementation-defined maximum | 8/8 passed | 8/8 passed | 8 unsupported |
| Total | 3 acceptance cases, 16 rejections and 10 programs | 29/29 passed | 29/29 passed | 29 unsupported |

The two maximum-width cases use `<limits.h>`. They derive the boundary
from the selected implementation and retain the different maximum values
reported by the peers. The automatic-storage VLA run explicitly requires
that facility. The atomics and VLA group READMEs record which capabilities
are conditional and describe the separate freestanding or comparison
probes. Results for these 29 cases on other targets and native compatibility
profiles remain unrecorded in this inventory.

### Hosted atomic library evidence

The core inventory ends before the library clauses. This library case is
included once in the 29-case replay. The recorded peer runs cover returned
and stored values in one thread.

| Fixture | N3220 library clauses | x86-64 Linux result |
| --- | --- | --- |
| [`atomic/hosted-operations.run.c`](../tests/own/c23/atomic/hosted-operations.run.c) | §7.17.2.1p2 and §7.17.6p1 initialization and types, §§7.17.7.1–3 and §7.17.7.5 load, store, exchange and fetch-add, and §§7.17.8–7.17.8.2 flag operations | GCC 1/1 and Clang 1/1, YCXX unsupported |

## Initial independently authored cases

Test IDs are paths relative to `tests/own/c23/`. A run expects exit status zero
and empty stdout. Its nonzero returns identify a failed assertion. A reject
expects a diagnostic for the marked construct in syntax-only mode. Both drafts
require a diagnostic for syntax or constraint violations in §5.1.1.3. The strict
oracle invocations below also require a nonzero compiler status. Tests leave
diagnostic wording to the implementation. The preprocessing fixture carries the
hosted token expectation. The freestanding output is a separate oracle probe of
the same source.

| Test ID | Requirement and expected outcome | N3096 | N3220 |
| --- | --- | --- | --- |
| `first-native/scalar-call.run.c` | Unsigned subtraction wraps from zero to the maximum value, which compares greater than zero. Signed `-17 / 5` and `-17 % 5` produce `-3` and `-2`. The two arguments reach the helper, which returns `-11`. | §6.2.5 ¶11, §6.5.2.2, §6.5.3.3, §§6.5.5–6.5.6 | §6.2.5 ¶11, §6.5.3.3, §6.5.4.3, §§6.5.6–6.5.7 |
| `first-native/control-flow.run.c` | `continue` skips 1 and `break` stops before adding 4. The `for` sum is 5, then `while` brings it to 8 and `switch` selects `case 8`. | §§6.8.4.1–6.8.4.2, §6.8.5.1, §6.8.5.3, §§6.8.6.2–6.8.6.3 | §§6.8.5.2–6.8.5.3, §6.8.6.2, §6.8.6.4, §§6.8.7.3–6.8.7.4 |
| `first-native/boolean-short-circuit.run.c` | Conversion of zero to `bool` yields `false` and conversion of `-4` yields `true`. The first two logical operations skip the right operand. The second two each call the helper once. | §6.3.1.2, §6.4.1, §6.4.4.5, §§6.5.13–6.5.14 | §6.3.1.2, §6.4.1, §6.4.4.6, §§6.5.14–6.5.15 |
| `first-native/pointer-roundtrip.run.c` | `int *` converts to `void *` and back implicitly, preserving pointer equality. An integer constant zero converts to a null pointer, which compares unequal to the object pointer. The called function reads and writes the original object, and a qualified pointer reads its new value. | §6.3.2.3, §6.5.3.2, §6.5.9, §6.5.16.1, §6.7.10 | §6.3.2.3, §6.5.4.2, §6.5.10, §6.5.17.2, §6.7.11 |
| `first-native/cxx-keywords-as-identifiers.run.c` | `class`, `template`, and `and` are usable as ordinary C identifiers. The call yields 7. | §§6.4.1–6.4.2 | §§6.4.1–6.4.2 |
| `first-native/cxx-reference-declarator.reject.c` | Diagnose the `&` in `int &alias`. A reference declarator is outside the C declarator grammar. | §6.7.6 | §6.7.7 |
| `first-native/empty-parameter-list.reject.c` | Diagnose the argument at `no_arguments(3)`. The earlier `()` declaration supplies a prototype with zero parameters. | §6.5.2.2 ¶2, §6.7.6.3 ¶13 | §6.5.3.3 ¶2, §6.7.7.4 ¶13 |
| `first-native/pointer-qualifier-loss.reject.c` | Diagnose `target = source`. Simple assignment from `const int *` to `int *` violates the pointed-to qualification constraint. | §6.5.16.1 ¶1 | §6.5.17.2 ¶1 |
| `first-native/link/c-to-c/increment.run.c` | Compile `main.c` and `increment.c` independently and link their objects. The externally linked function declared in one translation unit resolves to the definition in the other and yields 13. | §6.2.2, §6.9, §6.9.1 | §6.2.2, §6.9, §6.9.2 |
| `preprocess/predefined-language.pp.c` | `__STDC__` equals `1`, `__STDC_VERSION__` equals `202311L` and `__cplusplus` is absent. The expected tokens are `int c23_hosted = 1;` under hosted preprocessing and `int c23_hosted = 0;` under freestanding preprocessing. | §6.10.1, §6.10.9 ¶3, §6.10.9.1 | §6.10.2, §6.10.10.1 ¶3, §6.10.10.2 |

Hosted runs use the `int main(void)` entry point from the program startup and
termination clauses (N3096 §§5.1.2.2.1 and 5.1.2.2.3, N3220 §§5.1.2.3.2 and
5.1.2.3.4). Cases use no headers, small integer values, initialized objects and
live pointers. They cover specified behavior and required diagnostics. The
hosted/freestanding macro expectations depend on the selected environment. Raw
object symbols have target-specific spellings.

## Measurements for the initial ten cases

On x86-64 Linux, GCC 16.2.0 and Clang 23.1.6 each matched all 10 logical
cases using `-std=c23 -pedantic-errors` on 2026-12-08. Each oracle accepted,
compiled, linked and ran the five run cases. Each rejected the three negative
cases at the named constructs with `-fsyntax-only`. Both accepted single-change
controls that removed the reference declarator, supplied an empty argument
list, or matched the pointed-to qualifications. For the preprocess case,
`-E -P` emitted the expected hosted tokens and `-E -P -ffreestanding` emitted
the expected freestanding tokens. For the link case, each oracle compiled the
two files with separate `-c` invocations. The x86-64 ELF object symbol table
showed an undefined `c23_increment` in `main.o` and a global text definition
in `increment.o`. Linking the two objects produced an executable that exited
zero with empty stdout.

An explicit `-x c++ -std=c++26 -pedantic-errors -fsyntax-only` check with both
oracles rejects `cxx-keywords-as-identifiers.run.c` and
`pointer-roundtrip.run.c`, and accepts `cxx-reference-declarator.reject.c`.
These language controls verify the intended differences with the same input
files. The two preprocessing configurations, object stages and C++ controls
belong to their respective case IDs and do not add to the logical case count.

| Target | YCXX `spec` | YCXX `gcc` | YCXX `clang` | Independent GCC and Clang observations |
| --- | --- | --- | --- | --- |
| x86-64 Linux | 10 pending | 10 pending | 10 pending | 10/10 matched per oracle |
| AArch64 Linux | 10 pending | 10 pending | 10 pending | Unrecorded here |
| arm64 macOS | 10 pending | 10 pending | 10 pending | Unrecorded here |

Pending entries await recorded evidence for their target and profile in this
inventory. Runner and CI integration, standard-example fixtures, and inventory
expansion are tracked in [#3425](https://github.com/yrashk/ycxx/issues/3425).
Native C and C/C++ mixed linking, peer objects and hosted target integration are
tracked in [#3419](https://github.com/yrashk/ycxx/issues/3419) and
[#3424](https://github.com/yrashk/ycxx/issues/3424). Resident edits, traces and
cache isolation are tracked in [#3417](https://github.com/yrashk/ycxx/issues/3417).

## Reproduce the freestanding sweep

From a full checkout with a built compiler, choose a new report filename.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_freestanding.py build/bin/ycxx sweep.json.gz
```

The runner checks syntax for C acceptance, rejection and execution fixtures.
It also emits and checks target objects for execution fixtures. For an
ordered C manifest, each listed C translation unit contributes one syntax
check and one object check. The manifest and textual headers enter the
input hashes only. The hosted driver counts the linked program once.
The sweep compares
cold and resident results on Linux x86-64, Linux AArch64 and Darwin arm64 in
spec, gcc and clang profiles. It does not run target code. Use the hosted
driver separately for execution, preprocessing, peer units and C++ controls.

The gzip JSON report lists SHA-256 hashes under `inputs`, relative to
`tests/`. The runner checks literal quoted includes recursively before
compiling and checks staged bytes again afterwards. Missing companions
stop the run. System includes depend on the selected compiler resources
and sysroot. An unavailable header counts under `infrastructure` and
cannot contribute to `identical`. The runner also excludes timeouts,
abnormal exits and failures without a located error from agreement.

Each target and profile has separate `own` and `wg14` stage totals.
`attempted` counts pairs. `identical` includes equal compiler failures.
`both` requires equal results that meet the stage expectation. Rejections
use the driver's exact set of marked files, lines and any marked columns.
Inspect the recorded diagnostics for cause before making a language claim.
For example, rejecting an unsupported type on the line that tests a width
limit cannot demonstrate a correct width check.

Require `complete` and an empty `daemon_failures` list before using the
report. Any failed expectation, unavailable input or difference returns
a nonzero exit, even when the matrix finished. The policy stage includes
controls for removing, modifying and restoring companion files.

### Parameter bounds on record members

The [variably modified member](../tests/own/c23/variably-modified/vm-record-member.reject.c)
uses a function parameter as the bound in a pointer-to-array field
(#4925, N3096 §6.7.2.1p11). The pointer has a fixed size, but its type
depends on the parameter. In strict C23 mode with `-pedantic-errors`,
GCC 16.2.0 and Clang 23.1.6 both identify `row` at 3:15 on Linux x86-64.
GCC accepts the extension without that flag. The resident test changes
which declaration supplies the bound and checks recovery in all three
profiles. This diagnostic covers a bare integer parameter as the bound.
It does not implement general variable-length storage.
