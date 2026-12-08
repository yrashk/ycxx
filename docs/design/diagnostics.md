# Compiler diagnostics

[#1857](https://github.com/yrashk/ycxx/issues/1857) introduces rich diagnostics for terminal and
editor users. [#2196](https://github.com/yrashk/ycxx/issues/2196) tracks the rollout.
The first line remains the driver contract in DECISIONS §4.7. Excerpts and notes
follow it, including in captured logs. The invoking client requests ANSI color when its stderr is
a terminal. The daemon's stderr and the compilation cache play no part in that choice. The trace keeps the
shared text layout in its events and adds its own terminal colors.
Trace error origins include compiler errors and warnings that the current invocation emits as
errors. Both use the source range recorded by the compiler. Each request applies its own
warning options to the cached diagnostics.

For a language rule, put the working draft clause name in the diagnostic's `clause` field.
For a YCXX-specific rule, set `documentation_url` to the relevant guide section. The terminal
and trace render the reference, and LSP carries it in the diagnostic's code description.

## Coverage

Run `ctest --test-dir build -R 'daemon\.(diagnostics|member_diagnostics|trace|trace_tui)$'` to check
representative reports through the CLI, editor, and trace. The rollout issue records the baseline
and tracks gaps across producers. [#2196](https://github.com/yrashk/ycxx/issues/2196)

| Area | Representative report | Regression |
| --- | --- | --- |
| Parser recovery | Missing semicolon after a class definition | `daemon.diagnostics` |
| Preprocessing and macro locations | Missing included header and malformed pasted token | `daemon.trace`. Macro arity and expansion notes are tracked in [#2196](https://github.com/yrashk/ycxx/issues/2196). |
| Language warnings | Multicharacter literal under default, suppressed, and promoted warning settings | `daemon.diagnostics` |
| Ordinary overloads | Failed concept requirement and ambiguous call | `daemon.diagnostics` |
| Member and operator overloads | Failed member and call-operator candidates | `daemon.member_diagnostics` |
| Nested template instantiation | Failing body with its nested instantiation sites | [#2197](https://github.com/yrashk/ycxx/issues/2197) |
| Constant evaluation | Division by zero in a consteval function | [#2196](https://github.com/yrashk/ycxx/issues/2196) |
| Backend and driver failures | Unsupported variadic ABI and missing primary source file | `daemon.trace` checks the cause and the backend's header location. Rich file-level output is tracked in [#2196](https://github.com/yrashk/ycxx/issues/2196). |

### Full coverage baseline

The rollout inventory starts from `6ae219aad99a220fcb5d0ea348035a3cc25303e3`. List its named
diagnostics and candidate reporting sites with `tools/diagnostics/inventory 6ae219aa`. Use
`--summary` to count each kind. The scan reads the tracked files at that revision, so source
coordinates in the inventory remain reproducible as `main` changes.

The baseline has 87 lexer and preprocessor entries and 527 parser and semantic entries,
including 19 warning entries in total. A named entry can be emitted in more than one context.
Review its uses and keep separate coverage for branches that need different evidence or reach
different presentation paths. Catalog references, error results, and direct writes are search
results. The scan also finds forwarding code, internal errors, and normal status output, and a
report can appear under more than one kind. Producers that use a different construction or return
an inferred value can escape the search rules. Only a reviewed path with a regression contributes
to the coverage count.

ELF and Mach-O linker helpers can return an error or collect an unresolved symbol before the
caller renders it. The scan records these caller sites so their separate causes remain visible
in the inventory.

Run `tools/diagnostics/audit` to see unclassified baseline anchors and reporting paths that need
verification. `--list-unclassified` includes the exact anchor keys. Use `--require-complete` to
check that all anchors have a classification and all recorded paths have verification on `main`.
The default verification revision is `origin/main`. `--main` selects a branch or commit and the
audit resolves it to a commit ID. Use `tools/diagnostics/audit --committed-ledger --main <revision>`
to read the ledger at that commit. For exact release counts, run the audit with the inventory
scanner at the same revision. The default ledger comes from the worktree so changes can be checked
as they are written. Use `--ledger <file>` to supply another draft.

In `tools/diagnostics/coverage.toml`, group anchors under a stable name for each distinct path.
An anchor can lead to several paths when its branch or presentation depends on context. Anchor
keys include the inventory's source path, line, column, and kind. Add an anchor to `reviewed`
after recording all its distinct paths. Give each verification a regression file, actual
assertions from that file, the tested commit on `main`, and the surfaces it exercised. Use
`assertions` when a shared fixture and its executed checks both identify the route. The audit
checks that every assertion exists at both the proof commit and the target revision. Add a reason
under `route.inapplicable` when a surface cannot present that report. Classify an anchor with no
user-facing path as `inapplicable` with a reason, such as a diagnostic catalog reference that
only filters an already reported error.

For diagnostics introduced after the baseline, add a `[[supplemental]]` entry with the full
`revision` and the specific `anchors` from its inventory. Use `revision:anchor` for those
keys in route, review, and exclusion records. The audit validates each source coordinate at
the named revision, requires the revision to be on the audited history after the baseline,
and includes the selected anchors in its count. Select new producer sites individually so
that earlier sites carried forward by the snapshot are counted once. The audit rejects an
anchor at the same source location in an identical file that has already been included.

Code and clause lookup, retained diagnostics, and reconstruction of cached text can also refer to
an existing diagnostic. Keep the source that emitted it and any distinct presentation routes in
the coverage ledger.

Review how each producer reaches the shared diagnostic and where it can be observed. Check the
cause and the available source or invocation context. Record conditional notes, help, and edits
when they apply. A driver failure can identify an object or option without a C++ source range.
An engine query's error callback can present the same cause at another trace stage. Check the
query that owns the error, its parent summaries, and any direct error buffers before recording
which paths share evidence. [#2568](https://github.com/yrashk/ycxx/issues/2568)
A `ycxx build` error can point into `build.ycxx`, or name the target and action that failed.
Review manifest parsing, planning, and diagnostics from bundled rules. [#2468](https://github.com/yrashk/ycxx/issues/2468)
`ycxx build --dry-run` was added after the baseline. `daemon.project_build` and
`daemon.project_rule_package` check its authored and cached generated planning reports in the CLI,
including color on a terminal. This preview does not accept engine trace options and does not
have an LSP surface. [#2706](https://github.com/yrashk/ycxx/issues/2706)

A portable policy runtime guard reports from the consuming program. The standalone package test
checks installed and vendored consumers, including the hosted terminal report, the default silent
trap, disabled checks, and guard termination when stderr closes. Inactive variant access is
tested with guards enabled because an unguarded access would have undefined behavior.
[#2728](https://github.com/yrashk/ycxx/issues/2728)

Check any generated source an existing producer emits. The P2688R6 proposal lowerer can send
one issue through `ycxx rewrite` or emit a directive in its compiler input. Generated static
assertions and the installed support header can also produce reports. Track the native and
external compiler routes and verify which location belongs to authored input. [#2547](https://github.com/yrashk/ycxx/issues/2547)

Review YCXX Policies from declaration through execution. The registry reports invalid or
conflicting declarations, the static checker reports ownership and effect violations, checked
object compilation and linking report contract metadata and verification failures, and the
standalone package supplies its own constraint and runtime checks. Test the contract, the
violating operation or path, and any related location the checker can justify. [#2196](https://github.com/yrashk/ycxx/issues/2196)

## Producing and rendering diagnostics

A producer records the cause where it is known. Parse and sema keep item-relative token ranges,
typed diagnostic arguments, and any related notes or edits on the existing diagnostic value.
The preprocessor reports physical byte offsets. Group analysis spells the arguments while its
interners are available. The translation unit places the ranges against the source snapshot
used by preprocessing. Terminal text, the editor, and the interactive engine trace use those same placed ranges and
notes.
A token range can fall back to a point when its spelling cannot be mapped to the input. An edit
requires a verified spelling in a physical file.

For a directive represented by one compound token, the producer can name a slice of its
constituent tokens. Place that slice against the current preprocessing snapshot when the
tokens have ordered written locations in the directive's file. Fall back to the directive or
macro invocation if the slice cannot be mapped faithfully.

Preprocessor-only requests reuse the same lexical diagnostic details and excerpt renderer.
Their headlines honor presumed locations from `#line`, and their excerpts use physical line
numbers from the files that preprocessing read. Bind the request's host and capture those
files within one session generation, since a resident compiler can receive the same relative
file names from different working directories.

The `Pp` query uses the shared diagnostic module before the translation-unit pipeline
starts. It places hard errors while its physical source snapshots are still available
and retains the plain rendering for cached trace events. The trace presenter supplies
color. Warning selection and promotion are applied in the translation-unit trace.

Macro arity diagnostics use the preprocessor's written invocation or extra argument. The
definition note uses the same bindings as a successful macro expansion, so cached regions
resolve it against the current source snapshot. For a failed written invocation, the front end
keeps the arity error and suppresses the redundant undeclared-name report at the macro name.

Overload candidates carry evidence from checks that already ran. A failed constraint reports the
first invalid requirement or false atomic expression the compiler evaluated. A dependent or
indeterminate result must keep its existing meaning. Emit candidate notes only on a committed
overload failure. Attach notes to the primary so syntax recovery, requirement satisfaction,
warning policy, and error counts still see one diagnostic.

Class deduction can synthesize a candidate without a semantic function entity. Keep its written
constructor or deduction-guide range independently of that identity. Report a conflicting
deduction from the actual failed argument match. A failed direct trial is useful only when
deduction could not recover through a base. List the viable guides when selection is ambiguous.

Order diagnostics by the existing primary location in the translation unit. Bound candidate
lists and show the number omitted. The requesting translation unit is responsible for adding
its instantiation chain from demand sites, as described in the query-engine design.

For an immediate invocation, the evaluator can place a note at the interpreter's innermost
failure site using the debug table for the actual callee it evaluated. The note uses a written
location when the table has one. IR bodies and interpreter queries keep their existing identities.

Use stable diagnostic codes for tooling and stable working-draft clause names for references.
Use a fix-it for a source edit that the compiler can justify. Advice for a decision that depends
on the programmer's intent is help text.

## Function template demand sites

[#2197](https://github.com/yrashk/ycxx/issues/2197) records source-backed function call ranges
on the existing END demands. An explicitly recorded child demand knows which worklist entry
required it. Synthetic references can still demand an instance and do not invent a call site.

When collecting diagnostics for a body, use a representative source-backed path through the
worklist. Keep the first four sites nearest the error and the outermost written call if more
sites exist. This context belongs to the requesting group, even when it reused the body. Group
diagnostic merging keys a report by the base diagnostic and specialization identity. A path that
starts at a direct written call takes priority over a fallback naming only written ancestors.
When several paths have the same priority, use the first in source order.
