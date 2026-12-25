# The engine trace's JSON Lines

`ycxx cxx --trace-engine=json` writes the trace on stderr, and `ycxx ctl trace --json` writes it on
stdout (#245). Every line is one JSON object. Its keys say what it is. Fields may be added; tools
should ignore keys they do not know.

Strings preserve valid UTF-8. Bytes outside UTF-8 appear as visible hex escapes such as
`\xff` in the decoded string, so a filename or tool message cannot break the JSON Lines stream.
Source spans with non-UTF-8 paths are omitted. [RFC 8259 §8.1](https://www.rfc-editor.org/rfc/rfc8259#section-8.1)

Times, workers and memory are measurements of one run on one host. They differ between runs and
never enter a value, a fingerprint or a comparison of builds (#274).

## Events

One object per cell a request settled, in the collector's batches: whole subtrees in pre-order.

| key | type | meaning |
| --- | --- | --- |
| `id` | integer | the event, unique in its engine; given in start order |
| `parent` | integer | the event of the frame that asked for the cell; 0 for a request's own cell |
| `depth` | integer | in the request's tree |
| `kind`, `key` | string | the cell: its query kind and its key as text (`Tu`, `a.cpp`) |
| `outcome` | string | `executed`, `cutoff`, `verified`, `reused`, `durable`, `input`, `recomputed`, `waited`, `failed` or `stopped` |
| `start_ns`, `duration_ns` | integer | since the trace began; 0 for an instant |
| `worker`, `end_worker` | integer | the pool worker it started and ended on; -1 the requesting thread |
| `request` | string | with `ctl trace`: which request |
| `value` | string | the kind's rendering of the value, when shown |
| `value_annotations` | object | structured span annotations on `value` (#3712), when present: `files` (indexed file paths) and `spans` (`begin`, `end`, `line`, `column`, `end_line`, `end_column`, `kind`, and payload fields for `source_span`, `node_ref`, `origin`, `tuning`, `codegen`, `metric`, `note`) |
| `errors`, `error_here` | string, bool | the errors the value holds; whether they start at this cell |
| `warnings` | string | enabled diagnostics that are still warnings, in the shared plain-text layout |
| `error_at` | integer | the event under this one where its errors start |
| `repeat` | integer | identical instants in a row under one parent, given once |
| `alloc_bytes`, `allocs` | integer | bytes the cell's frame allocated while it ran, and how many allocations: its query and the engine's work for it, not what it demanded; 0 for an instant; for `input`, what its provider allocated |
| `peak_bytes` | integer | the high-water mark of the frame's own net bytes (allocated minus freed) during the run, using an upper estimate from individual worker peaks for work the frame runs in parallel |
| `retained_bytes` | integer | what the cell retains: the net bytes its runs left alive (its value, dependency lists, and what it interned first), or an input's size; may be below zero when a frame freed what another allocated |
| `incl_alloc_bytes` | integer | `alloc_bytes` summed over the subtree, this event included |
| `incl_retained_bytes` | integer | `retained_bytes` summed over the subtree, counted once per cell where it settles (`executed`, `cutoff`, `verified`, `durable`, `input`), never below zero |
| `span` | object | where in the source the cell is (#638), when its kind can say: `file`, and `line`, `column` to `end_line`, `end_column`, where its last token starts (1-based, columns in bytes); `line` 0 means the whole file |

Memory that one cell's run allocated and others use (an interned tree, a header's region) counts
for that cell only. Memory no frame allocated (the engine's tables, the session's state) counts
for no cell.

A `stopped` query was cancelled before it could publish. It carries no value or retained bytes.

## C prototype references

In JSON and the interactive browser, open the `TuFront` value for
`int sum(int n, int a[n]);`. The trace shows the written suffix
and the declaration of `n` in this prototype. The forms `[]` and
`[*]` have bracket locations but no bound declaration. The adjusted
type in all three signatures is `int *`.

Go-to-definition on the bound follows that parameter. A macro can
supply the brackets and bound together. The trace distinguishes the
invocation from the spelling location when they differ. For an open
header, supply a C compilation command for that header, for example
a compilation database entry with `-x c` (#3509).

When a parameter names a structure through a typedef, the trace
shows the written alias and the location of its declaration (#3652).
For example, in `typedef struct Node Link; int visit(Link *item);`,
go-to-definition on `Link` in the prototype takes you to the typedef.
This also works inside a callback typedef. If one macro invocation
references several different declarations, navigation returns no
target. This includes a macro that supplies both a typedef and a
reference to an earlier parameter as an array bound.

Prototype detail is limited to 64 KiB per translation unit. A truncation
notice replaces the first entry that does not fit and all remaining
entries. Go-to-definition retains the complete set of bindings.

## Source languages on a build

Select `Build` to see the effective language, standard and compatibility
profile for each source in command order. The JSON event carries the
same detail in `value`. For example, a mixed build can show

```text
source 1 "tree.c"
language C
standard c23
compatibility spec

source 2 "main.cpp"
language C++
standard c++26
compatibility spec
```

Each number is the source position starting at one. The quoted path uses
the spelling in the source configuration. The details come from the same
inputs as `SourceOf`. They remain visible when an unchanged request reuses
a success or a diagnostic without visiting its child queries.

## Source spans

A cell that corresponds to source says where it is (#638). Its kind's `trace_span` hook
reads values the build already holds (`Db::peek`, with no dependency and no execution) and runs only
for a tracer, so an untraced build pays nothing.

| cells | span |
| --- | --- |
| a file's: `SourceOf`, `FileText`, `Pp`, `PpTokens`, `RegionItems` | the whole file |
| a unit's: `TuFront`, `TuSema`, `TuUnit`, `UnitShapes`, `UnitShapeIndex`, `UnitIndexQ`, `UnitFunctionFactsQ`, `Tu`, `TuSymbolAddresses`, and `SymbolAccessQ` (an entity's answer in a unit) | the unit's main file |
| a function's: `FunctionSourceQ`, `FunctionGen`, `FunctionIr`, `FunctionDebug`, `Lower`, `UnitQ`, `Codegen` | its definition, from its first token to where its last starts (a token from a macro is where the macro is used); an instantiation's is its pattern's, since its body is the pattern's tokens analysed again |

These cells have none, and why:
- `Optimized`: it is keyed by the fingerprint of an optimization unit, which any number of
  functions may share.
- `Build`, `Link`, `ProgramIn`, `OptLevel` and `CostModelIn`: they belong to a program or the
  configuration, not to source.
- `LayoutConstant`: a constant's layout has no place in the source.
- `FileContent`: an include probe of a path, which may not exist.
- `DiagsOf`: it reads another cell.

Class and variable instantiations, and per-item analysis, have no cells of their own yet (#16).

A cell whose values were not computed in this request at this revision (another request owns them)
gets no span rather than a stale one.

Lines are counted in the text preprocessing read: in the editor view, an open buffer's.

The JSON's self time is computed per batch: a late child (one a failed frame left running,
handed on after its parent's batch) is not subtracted from its parent's self time there, as it
is in the browser's tree.

The filter's words are split at spaces outside double quotes: `at:"/my dir/a.cpp"`. The browser's filter takes `at:a.cpp:120` or `at:a.cpp:120:5` (the cells whose span touches line
120 of a file whose path ends in `/a.cpp`), or `at:a.cpp` (any cell in that file).

## The summary

One per build, last: `{"summary":{…}}`.

| key | type | meaning |
| --- | --- | --- |
| `executed` … `failed` | integer | events per outcome |
| `events`, `total_ns` | integer | events, and the build's time |
| `memory.alloc_bytes`, `memory.allocs` | integer | the events' allocations, summed |
| `memory.retained_bytes` | integer | retained bytes, summed as `incl_retained_bytes` sums them |
| `memory.process_current_bytes` | integer | the process's bytes allocated when the build ended (the daemon's, through a daemon) |
| `memory.process_peak_bytes` | integer | their high-water mark while the build ran, other builds running at the same time included; exact within 64 KiB per thread |
| `kinds` | array | per query kind with memory: `kind`, `executions`, `alloc_bytes`, `allocs`, `peak_bytes` (its highest frame's), `retained_bytes`; most allocated first |
| `histogram.by_kind`, `histogram.by_file` | array | the browser's histogram groups (#637), by query kind (`kind`) and by source file (`file`; `(no source)` for cells without a span), most self time first: `cells`, then one field per metric (below) |

Each histogram group sums its cells' metrics; `peak_bytes` is the highest of them (the largest
single frame's, not a subtree's). `cells` and `hits` count a folded instant (`repeat`) as often
as it was read.

| field | metric |
| --- | --- |
| `self_ns` | self time: a cell's span less the union of its children's spans inside it (children that ran in parallel count once); a `waited` cell's span is waiting, and counts none |
| `total_ns` | time in all: its span, children included, counted only for a group's outermost cell on each demand path, so a group nested in itself counts that time once |
| `alloc_bytes`, `peak_bytes`, `retained_bytes`, `allocs` | as in the events |
| `executions` | cells that ran (`executed`, `cutoff`) |
| `hits` | cells found green: `reused`, `verified`, `durable` |
| `waits` | cells another frame owned: `waited`, `recomputed` (contention) |

## Other lines

- `{"exit_status":…,"diagnostics":…}`: the compile's exit status and its diagnostics.
- `{"error":…}`: the compile did not happen.
- `{"warning":…}` carries a launcher warning such as an invalid environment setting.
- `{"restart":…}`: the build is traced again from the start (a lost daemon, the in-process
  fallback); what came before belongs to the abandoned run.
- `{"build":n,"label":…}`, `{"watching":[…]}`: with `--watch`, a build starts; the files it waits on.
- `{"watching":…,"pid":…}`, `{"request":n,"label":…}`, `{"ended":…}`: with `ctl trace`, the
  attached daemon, each request's start, and the end of the watch.
- `{"note":…}` carries an informational line such as a verbose daemon reply.

The `CompilerTuning` input event carries `compiler`, `target` and `profile` in its `value` when
the target and baseline have a tuning contract or the compiler loads an explicit profile. On x86-64, `Codegen`
shows its machine bytes as `code_hex`. Eligible units also report the typed capture as
`tuning_graph` followed by a JSON object on the same line. The `tuning_fingerprint` line
identifies the optimization unit for diagnostics. With a loaded profile, `tuning`
reports the last evaluated decision's outcome, and each `tuning_rule` line identifies one of
its candidates. `tuning_contracts=` on `CompilerTuning` lists the decision, phase, input
encoding, and action that the exporter can use for the request's target and baseline.

An active profile adds a `TuningDecision` below `Codegen`. Its visible detail names the
outcome and rules. The `tuning_result=` line is a JSON object with `decision`, `phase`, `input`, `target`, `strategy`,
`outcome`, `reason`, `rules`, `shadowed`, `budgetExhausted`, `fusedPairs`,
`shortenedConstants`, `rewrittenNodes` and `savedBytes`. A unit can have multiple decisions.
The `tuning_loads=` line at `CompilerTuning` records each supplied rule's load status.
`ycxx tuning coverage`
counts the decision events present in the trace, including cache hits that carry their
values. The JSON report counts observed profile load statuses under `profileStatuses`
and per-rule statuses under each rule's `loadStatuses`. Each rule also has a `byTarget`
breakdown for combined traces. A reused parent query can omit its child events.

[Compiler tuning guide](guide/tuning.md)

The JSON is written as subtrees complete, as ever: a live trace (#939) is the browser's only.

## The interactive browser

`--trace-engine=interactive` and `ycxx ctl trace --interactive` open a full-screen browser on the
terminal (`src/trace/browse.cppm`, whose model is `src/trace/view.cppm`). `?` lists its keys.

- **Layout** (#1119). Top to bottom:
  - The title bar: the views as tabs, the current one lit. On the right, `● live` while the build
    runs, then `following` or `paused, f follows`, then what feeds it (`watching ~/project`); or
    how the source ended.
  - The summary: each outcome's count, events and time, then memory, on at most three lines (one
    on a short screen). What does not fit is left out.
  - The toggles: a chip per setting with its key (`/ filter`, `w all workers`, `o newest first`,
    `s in start order`, `r reused shown`, `S no source column`). One off its default is bold
    yellow. A click on a chip does what its key does. Narrow screens drop the least used.
  - The body: the tree and its pane, the timeline, or the histogram.
  - The footer: the keys that matter in the view and the pane, as many as fit, most used first,
    with `? help` and `q quit` always on the right. Notes (`copied 3 rows`), `V`'s selection and
    the filter prompt are drawn there too.
  - `?` opens every key and symbol in a box that wraps to the width and scrolls when it is taller
    than the screen (`↑↓`, PgUp/PgDn); any other key closes it.
  - Nothing runs off the screen at any width from 80 columns. A line that is cut ends in `…`. A
    tree row's fold count goes short first (`[+20, 1 ran]`, `[+20]`), then its outcome's name,
    and only then is its key cut. The pane wraps after a space or `/` rather than mid-word.

- **Live** (#939). The browser opens at once and fills in while the build runs, in-process and
  through the daemon; so do `--watch` and `ctl trace --interactive`, for each request.
  - A cell appears when its frame starts, `▶ running` (orange) with its worker and the time so
    far, and turns into its outcome, with its final time and memory, when it ends. Instants
    (reuses, inputs) appear when they happen. `is:running` filters the running cells.
  - The tree, sorting, filters, the timeline (running cells reach to now) and the histograms
    show what has arrived. The header counts the running cells (`▶ 12 running`) beside those
    that ended and the time so far, and shows the process's memory now and its peak so far
    (`this build so far:`).
  - **Following** is on while the build runs: the cell started last that still runs (or its
    nearest ancestor the tree shows) is selected and kept in view, and the timeline's cursor
    stays at the end. Any move, scroll or selection of yours stops it (a filter, a worker or a
    fold does not), and `f` turns it back on; the title bar says which. When the build ends,
    a view still following goes back to the top.
  - The client writes the outputs as soon as compilation finishes. A write failure appears as
    `OutputPublication` in the tree, with the output path and any available help. The title bar
    signals when the build has ended. Closing the browser earlier waits for the build. Diagnostics
    print to stderr after the browser closes. A failed frame's child that was still running is
    placed among its siblings by its start in the live tree, and may fold with them. In a tree
    opened after the build, that child comes last.
  - A run of the request that is abandoned (a lost daemon, the in-process fallback) starts the
    tree afresh; with `--watch`, its cells still running when the build ends are shown `failed`,
    and so are those running when `ctl trace`'s daemon goes away.
  - A language server's requests have no tick: `ctl trace` gets each one's events when it ends.
  - Without a terminal (`/dev/tty`), `--trace-engine=interactive` prints the stream after the
    build, as before.
  - How it works. A live trace (`trace::Live`) asks the engine for every frame's start
    (`Tracer::started`) as well as its end, and buffers both as they come; nothing is dropped and
    no worker waits for the browser. In-process, the browser takes what came on every frame;
    through the daemon, the request's thread sends what came every 50 ms (a `trace` frame with
    `live`, the process's memory and the daemon's clock). The tree (`Tree::apply`) takes events
    in any order: a child before its parent waits for it, unseen; children are kept in start
    order, and identical instants in a row fold when they are next to each other, so the tree
    does not depend on the order events came in. The browser draws at most 30 times a second,
    and less often when a frame takes long to draw, only when something changed.
  - Cost (#939, a 1 MB generated file of 290 namespaces, 281,000 events, Release, macOS arm64,
    the minimum of five runs to the process's exit): 1.29 s untraced, 1.76 s with the browser
    attached, 2.37 s with `--trace-engine=json`; through a new daemon each run, 1.46 s, 1.85 s and
    2.77 s. The browser closed at once costs the same as one attached (1.76 s), and the frames'
    starts nothing measurable: what a traced build pays is the trace itself (each value rendered,
    memory counted).

- **Size.** It draws for the terminal's size and redraws at once when that changes (`SIGWINCH`).
  The summary at the top wraps onto at most three lines on a narrow screen. Autowrap is off while it runs,
  so a glyph the terminal draws wider than one column is cut at the edge instead of scrolling the
  screen.
- **Mouse** (#635). It asks for SGR mouse reports (modes 1000, 1002 and 1006), which modern
  terminals and tmux support.
  - Click a row to select it. Click its `▸`/`▾`, or double-click the row, to fold or open it.
  - Click a column header (`cell`, `time`, `alloc`, `retains`) to sort by it. Click it again to
    go back to start order. The `alloc` and `retains` columns sum over the cell's subtree.
  - Click a tab in the title bar to switch views. Click the pane to give it
    the keys: arrows, `j`/`k`, PgUp/PgDn and `g`/`G` then scroll it, and `h`, `←` or Escape give
    them back to the tree.
  - The wheel scrolls whatever is under it: the tree, the pane, or the timeline's cursor (Shift
    for bigger steps).
  - Drag the divider (`│`) to resize the pane; `<` and `>` move it
    from the keyboard. It keeps its share of the width when the terminal is resized.
  - In the timeline, click a slice to put the cursor there, or double-click it to open its cell
    in the tree.
  - While the browser holds the mouse, the terminal's own text selection needs the terminal's
    bypass modifier (often Shift; see your terminal's settings).
  - Checked by hand on macOS: Terminal.app; Terminal.app running tmux 3.8 with `mouse on`; and
    Ghostty. Clicks on tabs, rows and headers, double clicks and the wheel all worked. The pty
    test (`daemon.trace_tui`) sends the SGR bytes a terminal sends, drags included, on every
    host CI runs.
- **Histogram** (#637). `b`, or a click on the `histogram` tab, shows bar charts of what groups
  of cells cost. The metrics are the JSON summary's (below): self time, time in all, allocated,
  peak, retained, allocations, runs, cache hits and waits.
  - `1`–`9`, or a click on a switch, shows or hides a metric. Each shown metric is a column of bars.
  - `c`, or a click, groups by query kind, by source file, or by the children of the selected cell
    (each over its subtree, one bar per child even when two share a name). `i` keeps only the
    selected cell's subtree.
  - Each column of bars shares one scale. Metrics that do not fit the width are named in the
    grouping line.
  - `s`, or a click on a column's header, sorts by that metric.
  - `⏎`, or a click on a bar, shows its cells in the tree. A kind adds `kind:Name` to the filter,
    and a file adds `at:=path` (that path exactly), keeping the words already typed. A child
    becomes the selection. With `i`, the selected cell stays selected; the filter itself applies
    to the whole tree.
  - The tree's filter applies to the histogram too.
- **Source** (#638, #3712). The pane names the cell's `source` (`a.cpp:3:1–7:1`). `S` adds a source
  column. `A` toggles inline span annotations (`source_span`, `origin`, `codegen`, `tuning`, `metric`,
  `note`) in the detail pane. `p` copies `path:line:col`. The filter's `at:a.cpp:12` keeps the cells
  whose span touches line 12.
- **Copy** (#636). What the browser copies goes to the system clipboard. The footer says what
  was copied, and how.
  - `y` copies the selected cell as the pane shows it: its kind and key, outcome, times, memory,
    errors and value (L1 or L2 IR, or instructions).
  - `Y` copies its whole subtree, folded or filtered parts included, as `--trace-engine` prints
    it: one line per cell, with time, worker and memory.
  - Drag over tree rows to copy them as shown (folded rows stay folded), in the same format,
    indented from the shallowest. Drag over the pane's text to copy exactly the characters
    covered. The copy happens when the button comes up, as with a terminal's own selection.
  - `V` selects from the keyboard: rows from the selected one in the tree, or whole lines from
    the top one shown when the pane has the keys. `j`/`k` extend it, `y` copies it and Escape
    drops it.
  - **How it reaches the clipboard.**
    - The browser always writes OSC 52 (`ESC ] 52 ; c ; <base64> BEL`), which works over SSH in
      the terminals that support it (iTerm2 once clipboard access is allowed in its settings, Ghostty, kitty, WezTerm, foot, xterm with
      `allowWindowOps`). Terminal.app ignores it.
    - Inside tmux it also writes tmux's passthrough form. tmux itself takes an application's
      OSC 52 only with `set -g set-clipboard on`, and passes the passthrough form on only with
      `set -g allow-passthrough on`. Its defaults (`external`, `off`) let neither through.
    - A local session (no `SSH_CONNECTION` or `SSH_TTY`) also writes the system's clipboard
      itself. On macOS that is the pasteboard, written directly (NSPasteboard) with no other
      program involved; if it refuses, `pbcopy` runs instead. On Linux it runs the first of `wl-copy` (Wayland), `xclip` and `xsel` (X)
      on the `PATH`; a native clipboard there awaits a decision (#730). This covers Terminal.app
      and tmux's defaults.
    - `YCXX_CLIPBOARD` replaces that with a command (a shell command that reads the text on its
      standard input). `YCXX_CLIPBOARD=osc52` turns it off.
- **Leaving.** `q` gives the terminal back as it was: the main screen, the cursor, autowrap on,
  mouse reports off, cooked mode. So do `SIGTERM`, `SIGHUP`, `SIGINT` and `SIGQUIT`, and a crash
  (`SIGABRT`, `SIGSEGV`, `SIGBUS`, `SIGFPE`, `SIGILL`); after restoring, the signal takes its
  course.

## The daemon's memory

`ycxx ctl status` prints `memory_current`, `memory_peak`, `memory_allocated` and `allocations`
(the process's bytes now, their high-water mark, bytes ever allocated and how many allocations),
`memory_retained` (what the engine's cells retain) and `memory_unattributed` (the rest of what
is allocated now), and a `retained_by_kind: <kind> <bytes> bytes in <cells> cells` line per kind,
most first.
