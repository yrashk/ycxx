# Compiler diagnostics

[#1857](https://github.com/yrashk/ycxx/issues/1857) introduces rich diagnostics for terminal and
editor users. [#2196](https://github.com/yrashk/ycxx/issues/2196) tracks the rollout.
The first line remains the driver contract in DECISIONS §4.7. Excerpts and notes
follow it, including in captured logs. The invoking client requests ANSI color when its stderr is
a terminal. The daemon's stderr and the compilation cache play no part in that choice. The trace keeps the
shared text layout in its events and adds its own terminal colors.

A producer records the cause where it is known. Parse and sema keep item-relative token ranges,
typed diagnostic arguments, and any related notes or edits on the existing diagnostic value.
The preprocessor reports physical byte offsets. Group analysis spells the arguments while its
interners are available. The translation unit places the ranges against the source snapshot
used by preprocessing. Terminal text, the editor, and the interactive engine trace use those same placed ranges and
notes.
A token range can fall back to a point when its spelling cannot be mapped to the input. An edit
requires a verified spelling in a physical file.

Overload candidates carry evidence from checks that already ran. A failed constraint reports the
first invalid requirement or false atomic expression the compiler evaluated. A dependent or
indeterminate result must keep its existing meaning. Emit candidate notes only on a committed
overload failure. Attach notes to the primary so syntax recovery, requirement satisfaction,
warning policy, and error counts still see one diagnostic.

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
diagnostic merging keys a report by the base diagnostic and specialization identity. If only one
group found a path, keep it. If several did, use the first source-ordered path.
