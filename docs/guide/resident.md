# Resident and incremental

This guide covers incremental builds through the resident daemon, sharing source preparation
across builders, and the engine trace that shows what each build did.

## Incremental builds through a resident daemon

`ycxx cxx` hands its work to a per-project `ycxx daemon` (`YCXX_NO_DAEMON=1` runs in-process).
The daemon watches the files it has read and keeps its analysis between commands.

A repeated build re-runs nothing, and an edit re-runs only what it affects, through code
generation and the link. The daemon serves concurrent requests on a thread pool, and its output
is byte for byte that of a cold, in-process build.

The daemon, its file watcher (FSEvents on macOS, inotify on Linux), the engine trace and the
[LSP server](./editors.md#editor-support) work the same on both hosts.
[#659](https://github.com/yrashk/ycxx/issues/659)

### Item-level reuse

A unit without virtual functions is analysed a top-level item at a time, and an item's analysis
is reused while what it read is unchanged.

Measured on 2026-11-22 (Release ycxx, arm64 macOS, 18 cores) with a generated 1 MB file of 290
modules and 11,311 functions (`playground/genbig.py`):

- a cold build takes 1.00 s
- changing one module's constant rebuilds in 0.32 s
- a comment or blank lines rebuild in 0.20 s

Only that module is analysed again, and only the two functions that read the constant are
compiled again ([#938](https://github.com/yrashk/ycxx/issues/938),
[#947](https://github.com/yrashk/ycxx/issues/947)).

## Share source preparation across builders

Compatible compiler processes can share immutable source snapshots and opt in separately to
file-backed query arenas.

See [Engine storage](../engine-storage.md) for configuration, benchmark commands and scope.

## See what the engine does

### The stream trace

`ycxx cxx --trace-engine a.cpp` (or `YCXX_TRACE_ENGINE=stream`) prints every query the build went
through as a colored tree on stderr. It shows:

- what ran, what was reused, verified green or cut off early
- how long it took and on which worker
- how much memory each cell allocated and retains

It sums these per subtree, per query kind and per build. A second build shows everything reused.

A compile error is marked red at the cell where it starts, and its message is shown up to the
root. Diagnostic details include source excerpts, candidate notes, and fixes when the compiler has
them. The interactive pane highlights errors, notes and help in different colors.

### The interactive browser

`--trace-engine=interactive` opens a browser of the trace that fills in while the compile runs,
through the daemon or in-process. Cells appear as they start, with their time so far, and settle
as they end, while the view follows the newest activity.

It has:

- a tree with each function's IR and assembly
- a timeline of the pool's workers
- filters
- a histogram view

It fits any terminal from 80 columns, with tabs, toggles that show their keys, a key bar per view
and `?` for the rest. It follows the terminal's size and takes the mouse:

- click to select, fold and sort by a column
- use the wheel to scroll
- drag to resize the pane

It copies a cell, a subtree, selected rows or any selected text of the IR and instructions to the
clipboard, over SSH too.

Its histogram view charts self and total time, memory, runs, cache hits and waits by query kind,
source file or child, and a bar opens its cells. Cells show and filter by their source position.
See [docs/TRACE.md](../TRACE.md#the-interactive-browser).

### JSON output

`--trace-engine=json` writes the whole trace as JSON Lines, for tools and agents. Cells that come
from source (a file, a unit, a function's IR and code) carry their file and lines.

### Replay a project tuning profile

Use the engine trace to capture the IR a project tuning rule matches, then replay the rule
and inspect `TuningDecision` events to see what applied. The tuning guide walks through
capture, replay, and coverage for both exact and reusable rules.

[Compiler tuning guide](tuning.md)

### Watch mode

`ycxx cxx --watch` stays attached and builds again whenever a file the build read changes,
headers included.

- With `--trace-engine`, each rebuild shows what it re-ran.
- `--trace-engine=interactive` keeps the browser open and adds each rebuild live.

### Inspect the daemon

- `ycxx ctl trace [--interactive]` attaches to the daemon and shows every request it serves.
- `ycxx ctl status` reports its memory, with what each query kind retains.
