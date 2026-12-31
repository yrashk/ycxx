# Testing ycxx

One driver, `tools/test`, runs everything (DECISIONS §5.5). It is modelled on libycxx's
(`deps/libycxx/docs/TESTING.md`) and reuses its report page and transcript format. It needs
Python 3.10 or later and nothing else.

## Running

```sh
tools/test --quick                # inner loop: policy build affected-unit failed affected (stops fast)
tools/test --fast                 # before pushing: policy build unit failed affected core (skips slow draft/ XFAILs)
tools/test                        # every stage, without stopping between them
tools/test --tier pr|main|nightly # a CI tier (DECISIONS §9.3), stopping at the first failing stage
tools/test own/smoke              # path filter alone runs test stages only (never triggers build)
tools/test core own/smoke         # stages and path filters, in any order
tools/test --cxx clang own/smoke  # check tests against an oracle (skips build/unit/daemon automatically)
tools/test --only-failed          # just what failed last time
tools/test --skip-xfail core      # skip tests already marked XFAIL for the compiler under test
tools/test --max-failures 5 core  # abort a stage after 5 failures
tools/test --daemon core          # run ycxx tests through a private ephemeral daemon
tools/test --list --shard 2/4     # what shard 2 of 4 would run, with recorded durations
tools/test --target aarch64-unknown-linux-gnu --sysroot DIR \
  --emulator 'qemu-aarch64 -L DIR' core   # the suites for AArch64 Linux from another host
tools/test --target wasm32-wasip1 --sysroot DIR \
  --emulator wasmtime own/smoke           # hosted wasm32 WASI programs under wasmtime
tools/test --target wasm64-wasip1 \
  --emulator wasmtime own/smoke           # hosted wasm64 WASI programs under wasmtime
tools/test --help                 # every option
```

The driver prints each command, then live progress (counts, ETA, the longest-running test).
Every test is listed as it finishes, passing ones too, with the steps it ran (`build exit 0
0.13s; run exit 3 0.11s`); a failure shows its whole transcript (the first 10;
`YCXX_FAIL_DETAILS=N`). `-v` prints every transcript, `-q` lists only what did not pass.
Ctrl-C stops gracefully: the stage is cut short, the rest are listed as not run, the report is
written, exit status 130.

Every run writes `build/test-logs/report.html`: every test with its result, steps and full
transcript (the exact commands, exit statuses and output, so a passing test shows how it ran and
a failing one can be rerun by hand), with filters, search and copy buttons that put
self-contained Markdown on the clipboard. The page embeds the whole report as Markdown, also
written as `report.md`; `report.tsv` has one line per test and `report.json` everything, for
tools. Under GitHub Actions the driver also writes the counts and failures to the job summary
and an `::error` annotation per failure.

**Exit status:** 0 all passed (XFAIL and UNSUPPORTED included); 1 a test or stage failed; 2 usage
or configuration error; 3 internal driver error; 130 interrupted.

### Shared JSON and JSON Schema vectors

The unit tests run retained upstream vectors directly against ycxx's shared JSON parser and
Draft 2020-12 validator. Build and run them without network access.

```sh
tools/build --target unit_json_conformance
ctest --test-dir build --output-on-failure -R '^unit\.json_(syntax|schema)_vectors$'
```

The fixture inventory records the upstream pins, strict parsing policies and validator coverage.
[Fixture inventory](../tests/unit/json/vectors/README.md)

### Compilers

`--cxx` picks the compiler under test: `ycxx` (default; `$YCXX`, else `build/bin/ycxx`, else
`build/ycxx`), `clang` or `gcc`. The oracles are Clang 23 and GCC 16 (`$YCXX_CLANGXX`,
`$YCXX_GXX`, else libycxx's `toolchains.env`, else `clang++-23` and `g++-16`), always run with
`-std=c++26 -pedantic-errors`. A missing oracle makes the tests that need it UNSUPPORTED;
`--require-oracles` makes it an error (CI uses it). `--no-unsupported` fails the run on any
UNSUPPORTED test, or when the selection runs no test (CI's α slice step uses it).

What ycxx can do is listed in [`tests/features/ycxx.txt`](../tests/features/ycxx.txt): `syntax`,
`preprocess`, `run`, `incremental`. A test that needs a feature ycxx lacks is UNSUPPORTED with
that reason, and the summary counts the reasons. Hosts after a feature limit it to them (`run
darwin-arm64` would build and run the run tests on arm64 macOS only). Today every feature holds on
every host, so each host's local gate (`tools/test --fast`) runs the run tests (#646). When ycxx
learns to do something, add the line:
the tests start counting. [`tests/features/ycxx.xfail`](../tests/features/ycxx.xfail) lists the
tests ycxx is expected to fail with the features it has (`<test id> <reason>` per line), outside
the test files because most are generated. A row can use `<test id>@<host> <reason>` to apply on
one host, with the same host names as `ycxx.txt`. An XPASS fails the run, so remove the row when
ycxx passes the test on the specified host. A crash is never expected.

Add a tab followed by `first-error: <message>` to record the exact first primary compiler
diagnostic for a row. The driver checks the message without the source location. A different
message or a failure without a compiler error is reported as FAIL. The JSON report records the
observed message in `first_error`.

After verifying a test's failure, run `tools/update-xfail-diagnostics build/test-logs/report.json TEST`
to record its diagnostic in an existing row. Pass exact test IDs, such as
`draft/dcl/dcl.link-5.reject.cpp`. A host-qualified row applies to that host. Check the
diagnostic on every supported host before updating a shared row.

On Linux, `tools/test` and daemon CTests run under a child subreaper to clean up detached
test processes after a run. `YCXX_TEST_DAEMON=1` leaves the user's daemon under their control.
When running a daemon test script directly, put
`python3 tests/daemon/supervise.py` before the test command.

Detached daemon tests can exhaust process slots when PID 1 leaves exited children
unreaped. If unrelated compiler and daemon jobs fail with `EAGAIN`, check for zombies
under PID 1. The supervisor checks child ownership with `waitid` and reaps during the
run so incremental tests can observe each daemon PID disappear (#1079).

### Independent C23 fixtures

The driver discovers regular `.accept.c`, `.reject.c`, `.pp.c` and `.run.c`
fixtures in the protected roots `tests/own/c23/` and `tests/wg14/c23/`, including
subdirectories. Use the same relative layout in a scratch runner. Preserved WG14
snippets use `.example.c`, and the driver runs their separate annotated fixtures
with `tools/test wg14/c23`. External C suites have their own harnesses.
The driver uses `-std=c23` and selects the C oracle binaries through
`YCXX_GCC` and `YCXX_CLANG` (with `gcc-16` and `clang-23` as defaults).
The usual result checks apply, including located `//! error` annotations
for rejection and optional exact `PP-EXPECT` tokens for preprocessing.
C23 identifier and preprocessing number spellings compare by designated
characters using pinned Unicode 17.0 identifier tables. The matcher preserves
string and character literal spellings. The default peer comparison also uses
C23 tokens. `PP-COMPARE: exact` compares the preprocessed lines without line markers.
C23 fixture flags admit a limited set of settings for each source,
including `-D NAME=value`, `-I dir`, `-include header.h`, warning options such
as `-Werror`, and optimization options such as `-O2`. The runner supplies the
compiler, dialect, stage, source and output. Set target and sysroot on
`tools/test` and use dedicated driver tests for command-line selection.
The test driver accepts C and C++ fixture selections together.

YCXX C23 fixtures require the matching stage in `tests/features/ycxx.txt`
(`c23-syntax`, `c23-preprocess` or `c23-run`). Before a stage is enabled its
fixtures appear as UNSUPPORTED. The JSON report records each source
standard, and reports the configured C oracle separately when C23 cases
are selected.

For a C23 executable with separate translation units, list each sibling
source directly in a `.run.c` manifest using `// DRAFT-UNIT: name.c` in link
order. The driver compiles each listed source separately, links the objects
and runs the result. The manifest itself is not compiled. List textual headers
with `// DRAFT-UNIT: name.h @include` to select the test on header edits.
Use regular sibling files and keep `PEER` and `PEER-WITH` out of these manifests.

A `.run.c` test can name regular sibling files ending in `.c`, `.cpp` or
`.C` on separate `// PEER: name` lines. The selected Clang peer compiles
them in C23 or C++26 mode by suffix. The compiler under test links the
resulting objects with the C root. Changing a companion selects the root
for affected testing. See the mixed-object rules below.
Mixed-input, ABI and incremental cases are tracked in the
[C23 epic](https://github.com/yrashk/ycxx/issues/3414).

### Procedural C workloads

Run the two YCXX checks from the repository root on x86-64 Linux with at least four
available CPUs (#4082). Keep the JSON Lines output even when a check fails.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural.py build/bin/ycxx
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural_edits.py build/bin/ycxx
```

The first command runs 11 workloads, including a C library with a C++ consumer,
in the spec, gcc and clang profiles. It emits 66 cold and resident results and
uses one daemon across the matrix. The second emits 33 workload and profile
results, each with a private daemon. Both require all rows to pass.

The edit check first compares unmodified executables and diagnostics across
one and four cold workers, a resident build and a warm repeat. It checks trace
worker IDs against the requested limits. A small job may use fewer workers.
Only a passing baseline proceeds to edits on disposable copies. The harness
changes the final successful return in `main`, compares a located error and a
repaired image with cold builds, and checks restoration. Watch mode must
rebuild after a header edit and its reversal, with exit codes 41, 43 and 41.
The mixed case renames both C functions through the shared header. The final
build must reproduce the original image on the same daemon.

Run the peer and reciprocal ABI checks separately with GCC 16.2.0 and
Clang 23.1.6. The defaults are `gcc-16`, `g++-16`, `clang-23` and
`clang++-23`. Set `YCXX_GCC`, `YCXX_GXX`, `YCXX_CLANG` and `YCXX_CLANGXX`
to select other paths to those compilers.

```sh
python3 -B tests/daemon/supervise.py python3 -B tests/daemon/c23_procedural_peers.py build/bin/ycxx
```

The 44 peer results cover all 11 workloads at `-O0` and `-O2` with both
compilers. The 48 ABI results exchange the mixed workload's C objects and
C++ consumer in both directions, with the same four peer settings and all
three YCXX profiles cold and resident. The C++ compiler links the program.
A resident result requires matching cold object and executable hashes.
Each JSON record includes the input hashes and compiler versions available
for that attempt. Missing tools and failed baselines remain failed rows.

### Published OpenMP examples

Run the [OpenMP ARB Examples v6.1](https://github.com/OpenMP/Examples/tree/v6.1) host corpus
from a separate checkout or an extracted archive. The driver verifies the source bytes against
the pinned revision `c9c948358f345ec9597879b86345f1085ec7fba5`.

```sh
tools/test --openmp-arb /path/to/Examples --list
tools/test --openmp-arb /path/to/Examples --require-oracles -j 4
tools/test --openmp-arb /path/to/Examples --daemon --require-oracles -j 4
```

Use `--openmp-vv /path/to/OpenMP_VV` to run the host cases in the independent
[OpenMP Validation and Verification suite](https://github.com/OpenMP-Validation-and-Verification/OpenMP_VV),
pinned to `5997507973e2963cf38d1b2a9685e1cb52a08502`. The report also lists the suite's
device cases and supporting C/C++ files. A test that returns the suite's skip code records a skip.

Each report records the upstream language, operation and expected outcome for every C or C++
example. C examples use the original bytes under a temporary C++ filename so all three compilers
exercise the same C++ language mode. The driver compiles to an object, links when required,
and runs executables tagged `run` with a specified outcome. It honors upstream `OMP_*` settings
and records the command transcript and status for each attempted phase. Device and view-only
examples are visible in the report. Device execution belongs to the offload lane.

The pinned ARB transparent-task example `tasking/sources/task_dep.14.c` specifies
`x = 1, y = 100`. The runner checks stdout on 20 executions at each thread cap
of 1, 2 and 8. The JSON report records matching outputs and individual exit statuses
under `stdout_checks`. A successful process with different stdout records
`output-mismatch`.

The report lists positive passes, negative rejections, unspecified or runtime-error observations,
and `_OPENMP`-conditional passes separately. A negative rejection records that a diagnostic
occurred. The independent named fixtures check the intended diagnostic location and runtime
behavior. Reports are written under `build/test-logs/openmp-arb-*` and `build/test-logs/openmp-vv-*`.
Supply `--openmp-baseline /path/to/report.json` to fail if a previously passing ycxx case
regresses. Baselines use the same suite revision and source digests. Without a baseline the
command reports the current coverage, including observations of unsupported features.
For a focused run, repeat `--openmp-case` with exact suite-relative paths. A focused run can
use a full-suite baseline or a baseline covering the same selection. The report counts positive
cases passing on both reference compilers and cases passing on each reference alone.
Use `--openmp-compat gcc` or `--openmp-compat clang` to run ycxx in that compatibility
mode. When supplying a baseline for such a run, use a report from the same mode.
Use `--openmp-thread-limit N` to apply a worker cap to all three compilers' runs.
The runner preserves a smaller limit supplied by a case. Exact-output examples repeat
at the selected cap. An uncapped invocation keeps the default caps of 1, 2 and 8 for
those examples. The JSON report records the explicit cap, and a baseline must use the
same cap. The runner clears inherited OpenMP runtime settings before applying case settings.
OpenMP VV host cases that invoke only the harness's offload logging probe appear as
`host-with-offload-probe`. Add `--openmp-vv-host-probes` to include their original source
and harness in a run with `OMP_TARGET_OFFLOAD=disabled`. The probe itself still compiles
and executes an OpenMP `target` region on the host. Use the same setting in a baseline.
The runner follows VV's `test_<omp_variable>_env_<value>` filename convention for cases
that set an OpenMP environment variable.
The pinned VV taskloop `if` case assumes deferrable tasks execute on multiple threads.
The runner executes its unchanged source five times with an eight-worker limit and records
all exit codes under `run_exit_statuses` in JSON. It reports normal completions as
`scheduler-dependent`, outside the count of stable positive passes. Compilation errors,
link failures, abnormal exits and timeouts still regress against a completed baseline.
`tests/own/openmp/taskloop-condition.run.cpp` checks undeferred execution and exactly-once
iteration coverage independently of which threads take the deferrable tasks.

```sh
tools/test --openmp-arb /path/to/Examples --require-oracles \
  --openmp-case synchronization/sources/barrier_regions.1.c
```

### External C test inventories

Use `tools/fetch-c23-suites` to prepare the run-only external C test cache for #3426.
The cache defaults to `c23/` under `$YCXX_SUITES` or under
`${XDG_DATA_HOME:-$HOME/.local/share}/ycxx/suites`.

```sh
tools/fetch-c23-suites
tools/fetch-c23-suites gcc --cache /path/outside/the/checkout
tools/fetch-c23-suites clang --archive /path/to/llvm-project-23.1.6.src.tar.xz
python3 -m unittest discover -s tools/c23-suites
```

The pin file records each release revision, compressed archive size, archive SHA-256 and
inventory SHA-256. Fetching verifies the compressed bytes before extracting allowlisted test
files, supporting fixtures and license metadata. The cache records every retained path and
source digest in `inventory.json`. A cache directory is keyed by the release revision and
inventory SHA-256. Source files retain their upstream bytes and relative paths. Cache reads verify
the complete inventory against its pin. [Pins and allowlists](../tools/c23-suites/pins.json)

| Suite | Pinned revision | Initial inventory |
| --- | --- | --- |
| GCC 16.2.0 | `78d4ac73dd391005b895a6148cd9831e28e1208b` | 285 `gcc.dg/c23*.c`, 0 `gcc.dg/c2x*.c`, 565 `gcc.dg/cpp`, 203 `gcc.dg/compat`, 3,918 `gcc.c-torture` C files |
| Clang 23.1.6 | `5b10d2d74929eae78912771222c9855af97496f4` | 321 Preprocessor, 83 Lexer, 114 Parser, 1,163 Sema, 5,770 CodeGen C files |
| c-testsuite | `5c7275656d751de0e68b2d340a95b5681858ed07` | 220 single-executable C sources and expected-output files |

The counts describe source files selected by case path. The cache retains four additional
`gcc.dg` sources included by the C23 tests. Multi-source inputs, auxiliary files, test options,
target prerequisites and non-C23 expectations require case classification before execution.
GCC and Clang test files are external-only under DECISIONS §2.4. The c-testsuite harness is MIT
licensed. Its case license notice refers to per-case origin metadata. At this pin the metadata
names 150 SCC tests and 69 TinyCC tests. `tests/single-exec/00001.c` has no origin file and stays
unclassified in the inventory pending provenance review. The suite's `portable` tag does not
specify C23 acceptance. Its standard tags identify older C dialects.

The cache has no compiler verdicts. The C23 oracle runner and license and applicability
classification are tracked in [#3426](https://github.com/yrashk/ycxx/issues/3426).

### Another target

The host names (`darwin-arm64`, `linux-x86_64`, `linux-arm64`, `wasm32-wasip1`, `wasm64-wasip1`,
`wasm32-unknown`, `wasm64-unknown`) are those of the machine ycxx
compiles for, which is the host unless `--target` names another (#1991, #2548). `--target TRIPLE`
gives ycxx and Clang `--target=TRIPLE`, and `--sysroot DIR` gives them `--sysroot=DIR`. The
features, the `@host` rows of `ycxx.xfail`, `XFAIL: ycxx@host` and `REQUIRES: linux` / `wasm` /
`wasi` are then the target's: `aarch64-unknown-linux-gnu` is `linux-arm64`, and `wasm32-wasi` is
`wasm32-wasip1`. A run test's program runs through `--emulator CMD` (split as a shell would;
`qemu-aarch64 -L DIR` runs a dynamically linked AArch64 program against DIR's loader and C library,
and `wasmtime` runs WASI modules with `--dir=.`, `-W memory64=y` on `wasm64-wasip1`, and `--`
added automatically unless overridden). Freestanding WebAssembly targets (`wasm32-unknown-unknown`,
`wasm64-unknown-unknown`) run syntax and preprocessing tests only (`run` is gated off). A cross run
without an emulator has no `run`, and none has a GCC oracle, since GCC has no `--target`. Its state
is `build/test-state-<host>` and its work directory `build/test-work/<compiler>-<host>`, so the
host's are left alone. The options default to `$YCXX_TEST_TARGET`, `$YCXX_TEST_SYSROOT` and
`$YCXX_TEST_EMULATOR`.

An x86-64 ycxx links hosted AArch64 programs only with libycxx's runtime for the target in
`build/lib/ycxx/aarch64-unknown-linux-gnu/`, which an arm64 build makes (STATUS, AArch64 Linux).
Hosted WASI runs similarly locate `lib/ycxx/wasm32-wasip1/` and `lib/ycxx/wasm64-wasip1/` beside
`bin/ycxx`. On an arm64 Linux host, ycxx's default target is already `linux-arm64` and no option is
needed: CI's `linux-arm64` job runs the suites there natively.

## Stages and fail-fast (DECISIONS §9)

| stage | runs |
|---|---|
| policy | the driver's self-test (`tests/driver/selftest.py`), then `tools/check-policy` if it exists |
| build | `tools/build -j N` (builds with `Dev` `-O1 -g1` by default, plus `-L smoke` CTests: bootstrap and embedding) |
| affected-unit | CTests whose `area:<dir>` label matches changed source files since `--base` |
| unit | CTest unit suite (`ctest -L unit`) |
| failed | tests that failed in the last run of this branch (of `main` for a new branch) |
| affected | tests affected by the change since `--base` (default: merge-base with `origin/main`) |
| core | the core oracles: `tests/draft`, `tests/own`, `tests/wg14` |
| daemon | CTest daemon suite (`ctest -L daemon`: 9 parallel compatibility groups, compare, project_build) |
| wider | `tests/diff`, `tests/incremental` |
| rest | every other suite |

A test runs in the first stage that selects it; within a stage, longest first. The tiers:
`--quick` is `policy`, `build`, `affected-unit`, `failed`, `affected` (`--max-failures 5`, `--skip-xfail`);
`--fast` is `policy`, `build`, `unit`, `failed`, `affected`, `core` (`--max-failures 10`, skipping
known `draft/` XFAILs unless `ycxx.xfail` or `tests/draft/` changed); `pr` adds `daemon` and `wider`;
`main` and `nightly` add `rest`, and nightly also runs tests marked `// TIER: nightly`.

CTests are labeled for direct selective runs via `ctest --test-dir build -L <label>`: `smoke`,
`bootstrap`, `embedding`, `unit`, `area:<subdir>` (e.g. `area:pp`, `area:sema`, `area:pipeline`),
`daemon`, `compat`, `project`, and `heavy`.

**State** (`build/test-state/`, `--state`): `durations.json` (each test's last duration, per
compiler) and `failures/<branch>.json` (the tests failing on that branch). A run updates only the
tests it ran, so a test stays failing until it passes (UNSUPPORTED leaves it as it was). The branch comes from `--branch`, else
`$GITHUB_HEAD_REF`/`$GITHUB_REF_NAME`, else git.

**Sharding** (`--shard I/N`): longest-processing-time-first over the recorded durations, balanced
across all stages, deterministic. All shards must start from the same state; afterwards
`tools/test --merge-state DIR...` merges what each shard learned (its `last-run.json`) into one.

**Affected tests** (`state.affected()`, `state.affected_ctest_labels()`): a changed test file
or a changed companion listed in its `DRAFT-PART` or `DRAFT-UNIT` directives selects that test. A change to the
driver or the features file selects everything. Documentation
selects nothing; changes under `src/<area>/` map via coarse area tables (`AREA_TESTS`,
`AREA_CTEST_LABELS`) to the directly relevant `tests/own/` suites and CTest `area:<dir>` labels.
Later: ycxx's own query engine (§9.2.3).

## Keeping the feature map current

The case inventory comes from the pinned draft's `tests/draft/examples.tsv` and the
`coverage_tests` lists in `tools/feature-map/features.toml`. The inventory counts each distinct
test once. The audit reports skipped draft examples and cases without a unique feature owner.
The map uses a partial feature's attributable draft tests when two or more apply. With fewer
than two, it uses the explicitly selected cases if two or more apply. That denominator is the
set of checked cases. Conditions of the standard without tests still need review.

```sh
tools/feature-map/feature-map measure -j 4
tools/feature-map/feature-map audit --measurements build/feature-map/measurements.json
tools/feature-map/feature-map svg --measurements build/feature-map/measurements.json
```

CI runs the inventory on macOS arm64 and Linux x86-64. It records each outcome, including
expected failures, and treats an unexpected failure, unexpected pass, timeout or infrastructure
error as a failed measurement. The published SVG uses the macOS result for the same revision,
host and case inventory. The website labels its checkout estimates until that result is available.
Run `audit` without a report for the expected counts before building the compiler.

When a feature, a draft pin or its tests change, use the audit as the agent's work list.

1. Start with the highest-ranked partial feature with insufficient evidence. Read its pinned
   clauses, feature note and linked issues. Review unassigned and skipped draft examples for
   distinct behaviors that the inventory misses.
2. Reuse a test that isolates the behavior, or add a minimal `tests/own` case. Include supported
   forms and a known gap where it can be tested. For a new case, verify the intended behavior
   with the draft and applicable black-box oracles.
3. Add the test's exact ID to the feature's `coverage_tests` when the draft sample is too small.
   Link any verified expected failure to its issue. Check host requirements and run `measure`
   again. Review removed or skipped cases as changes to the denominator.
4. Investigate unexpected outcomes before changing an expectation. An unexpected pass usually
   calls for removing an XFAIL and reviewing the feature's status. A crash or timeout needs
   diagnosis. An unmeasurable behavior stays visible in the audit until it has a valid case.

## Writing tests

For a behavior in [the compatibility table](compatibility.toml), exercise each affected
`-fcompat` mode and keep the draft's own expectation in the spec fixture. Use GCC and upstream
Clang as black-box oracles and record the observed versions, target, and evidence for each
mode's behavior. `ctest --test-dir build -R daemon.compatibility` exercises the profiles through
the compiler and editor.

**Unit tests** of ycxx's own components live in `tests/unit/<area>/`, one executable per file,
registered with `ycxxc_unit_test(<name> <source> <libraries>...)` in the area's `CMakeLists.txt`
and run by ctest, so `tools/build` (the driver's build stage, and CI) runs them. They import
`ycxx.unit`: `check(cond, what)` reports each failure with its location, `result(suite)` is the
exit status.
Compile-time properties are `static_assert`s in the same file. The rest of this section is about
the language tests the driver itself runs.

A test's identity is its path under `tests/` (`own/smoke/ok.accept.cpp`): state, sharding and
reports key on it. Its kind comes from its suffix:

| suffix | kind | passes when |
|---|---|---|
| `.accept.cpp` | accept | `-fsyntax-only` succeeds with no error |
| `.reject.cpp` | reject | it fails with errors exactly at the `//!` markers' locations (never the wording) |
| `.pp.cpp` | preprocess | `-E` matches the specified tokens and diagnostics or equals the oracle's output after normalization |
| `.run.cpp` | run | it builds and runs with the expected exit status and stdout |
| `.diff.cpp` | diff | the compiler under test agrees with Clang and GCC, which agree with each other |
| `.incr` | incremental | each state's incremental result equals a cold run of it |

**Error markers:** `//! error` expects an error on its own line, `//! error@+1` / `@-2` on a
relative line, `@12` on line 12; `:5` adds a column (`//! error@+1:5`). Every expected location
must get an error and every error must be expected. Markers in a header the test includes with
`#include "..."`, or with `#include <...>` from an `-I` or `-isystem` directory of its `FLAGS`,
expect errors in that header. Locations are parsed from
`file:line:col: error:` lines. A crash (a signal, or an exit status above 1) is never a rejection. Leave the column out where Clang and GCC disagree on it.

A compiler name in brackets limits an error expectation to that compiler under test. For example,
`//! error[gcc]` requires an error on that line from GCC, and `//! error[gcc]@+1:5` requires one on
the next line at column 5. Use `gcc`, `clang` or `ycxx` in brackets.

**Warning markers:** `//! warning`, with the same `@` and `:` forms, expects a warning. An accept
or reject test with any warning marker must get warnings exactly at its warning markers, from
`file:line:col: warning:` lines; a test without one does not look at warnings.

**Directives** (`// KEY: value` lines):

- `REQUIRES: syntax run darwin` — features of the compiler under test, or a platform: `darwin`,
  `linux`, or a host name (`linux-x86_64`) for a test of one machine's facts.
- `PARITY: #N` or `PARITY: by design: <why>` — required with `REQUIRES: darwin`, `linux` or a
  host name: the issue that makes the test run on the other OS, or the host fact it is about
  (that host's C library headers, its ABI). `tools/check-os-gates` (in `tools/check-policy`) also requires an
  issue for host-qualified `ycxx.xfail` entries, host-limited features in `ycxx.txt`, and a
  `# PARITY:` comment directly above a platform `if()` in `tests/**/CMakeLists.txt` that adds
  CTests (#659).
- `XFAIL: ycxx,gcc <reason>` (or `*`) — expected to fail with that compiler: reported XFAIL; a
  pass is XPASS, which fails the run, so the mark goes when the cause does.
  `gcc@darwin-arm64` (or `*@linux-x86_64`) limits the expectation to a host (`darwin-arm64`,
  `linux-x86_64`), for an oracle whose answer differs between them.
- `FLAGS: -O2`, `TIMEOUT: 120` (seconds per command), `TIER: nightly`.
- `DRAFT-PART: name.part-1.cpp` (repeatable) checks each sibling independently and reports one
  result for the primary syntax or preprocessing test. Each part carries its own diagnostic
  markers. Preprocessing parts also carry their own `PP-EXPECT` token spellings.
- `DRAFT-UNIT: name.unit-1.cpp M:Part` (repeatable) compiles the sibling units in order for an
  accept, reject, or run test. Give a module name after a file that provides a module interface
  or partition. The driver keeps compiled module files in the test's private working directory,
  checks each unit's diagnostic markers, and links the objects for a run test. The primary
  file lists the units and reports their one shared result. List a sibling `.h` with
  `@include` for a textual header or `@header` for a user header unit built before its importer.
  Textual headers are checked through their including source file. Native tests precompile supported
  primary interfaces and map each artifact for the units that follow. Providers outside that artifact
  projection are still checked by their object compilation.
  An ordered reject case can qualify every error marker with compiler names. A compiler with
  no matching marker must successfully compile each unit and produce its required artifacts.
- An ordered `.pp.cpp` test uses `DRAFT-UNIT` with `PP-MODULES`. Each source with
  `PP-EXPECT` is preprocessed before the driver builds any artifact it provides. Native tests
  load the header source during preprocessing. GCC and Clang prepare the listed module
  interfaces and header units in the test directory.
  `DRAFT-PP-IMPORTS: source.cpp provider.h` names earlier providers in the order Clang receives
  their PCM mappings. A generated unit lists those earlier indices in `imports` and puts its
  token snapshot in `output`. Use `oracle_output = { clang = "..." }` for a measured token
  difference. The generator emits those lines as `PP-EXPECT[clang]`.
- `DRAFT-DIAGNOSTICS: importer.cpp provider.cpp` assigns the provider's `//! error` markers
  to the importer's compile step in an ordered reject test. Both files must be listed as
  `DRAFT-UNIT`s, with the provider first. The diagnostics must name the provider's original
  source locations. A generated case can set `diagnostics_from = [2]` on the reporting unit
  to use markers from the second translation unit in its ordered list.
  Add `gcc` or `clang` after the source file to assign those locations to an additional step
  for that compiler. In the generator, use `oracle_diagnostics_from = { gcc = [2] }` on that step.
- Proposal tests: with `FLAGS: -fproposal=<list>`, an oracle compiles the output of
  `ycxx rewrite --keep-lines` (which keeps lines and names the test in `#line` directives) with
  `-I` the support headers, and GCC also gets `-freflection` (docs/design/p2688-match.md).
- Run tests: `EXIT: 3` (default 0); `STDOUT: line` (repeatable), or a `<test>.stdout` file.
  When one executable tests multiple behaviors, give each independent observation a name.
  Use `CHECKS: first second` for an executable that reports those observations on
  lines `YCXX-CHECK first PASS` or `YCXX-CHECK first FAIL`. Declare each name once.
  `tests/own/coverage-checks.h` buffers these results so output cannot affect the checks.
  `tools/test` enables this output with `-DYCXX_TEST_REPORT_CHECKS=1`. Direct freestanding
  runs still enforce the program's exit verdict without needing a stdout library.
  For an existing stdout comparison, `STDOUT-CHECKS: setup*2 result` assigns its first
  two expected lines to `setup` and the third to `result`. The complete stdout and exit
  status still have to match. Each program builds and runs once per measurement.
  Keep independent observations running after a mismatch. A check that protects a later
  dereference or another unsafe step may stop that step. The driver reports any declared
  checks it never reaches as `NOTRUN`.
  A feature-map entry for the test path includes all named checks. Add `#check-name`
  to select one observation for a particular feature.
  On hosts where the program is expected to fail, the map records a single XFAIL for the
  program. Its individual checks may not be reached.
  Append `@host` or `@architecture` to a `CHECKS` name for an observation compiled only
  on that host or architecture. Emit the plain name from the executable.
  `CHECK-XFAIL: check-name ycxx@linux-x86_64 #123 reason` records an expected failure for
  one observation and keeps the other results. A missing or unexpectedly passing check
  still fails the test. Use an exit status of 1 when a named observation fails.
  When termination is itself an observation, `EXIT-CHECK: check-name` uses the process
  status for that declared name. The fixture emits its other results before terminating.
  Named checks without feature attribution count towards the overall case inventory.
  CI builds that inventory from the suite's `report.json` files. Use
  `tools/feature-map/feature-map measure --test-report report.json` to reuse a complete,
  clean run from the same revision, repeating the option for each shard.
  Run `tools/feature-map/feature-map groups` to survey the suite's named checks, stdout
  snapshots, numbered return values and feature-map attribution.
  Repeated `PEER: name.c` or `PEER: name.cpp` directives add companion objects to the link in
  declaration order for mixed-object ABI tests (DECISIONS §5.4). The peer compiler uses C23
  for a lowercase `.c` suffix and C++26 for C++ sources, including uppercase `.C`. Companions
  go next to the test and can call back into its functions. The oracle Clang is the default
  peer. `PEER-WITH: apple-clang` selects Apple Clang (`xcrun clang++`) for tests of
  `-fclass-call-abi=apple` (§1.6).
- Preprocess tests: `ORACLE: gcc` (default Clang); `PP-COMPARE: exact` keeps whitespace
  (default: line markers and blank lines dropped, whitespace runs collapsed).
  Repeated `PP-EXPECT: text` lines specify the expected preprocessing tokens directly.
  The driver also checks any `//! error` markers in the source at preprocessing time.
  `PP-MODULES:` enables GCC module preprocessing and compares Clang's processed directive
  keywords using their standard spellings in token expectations.
- Diff tests: `DIFF: run` (default: verdict, exit status and stdout), `verdict` or `preprocess`.
- Incremental tests: `ACTION: syntax|preprocess|run`, `MAIN: main.cpp`.

**Incremental tests** hold the base state's files and the edits in one file; the format and the
hook for ycxx's incremental mode are in [`tests/driver/incremental.py`](../tests/driver/incremental.py):

```
// ACTION: syntax
--- main.cpp
#include "a.h"
int main() { return f(); }
--- a.h
inline int f() { return 0; }
=== edit
--- a.h
inline int f() { return missing; } //! error
=== edit
--- a.h
inline int f() { return 1; }
--- b.h
int g();
=== edit
--- delete b.h
```

With `ACTION: syntax` each state's cold result must also match the markers in its files; with
`run` or `preprocess` every state must build. Clang and GCC have no
incremental mode: for them the incremental side edits one directory in place and compiles it
cold, which exercises the format and the comparison. ycxx's side is its resident daemon (daemon
design §8.2): a private daemon per test sees each state as file changes. Each request is also
repeated and must execute no engine cell, and an edited state may not execute more cells than a
fresh daemon does for it.

The daemon's own tests are ctest programs in [`tests/daemon`](../tests/daemon): `compare.py`
(daemon versus in-process over `tests/own`, byte for byte) and `process.py` (an edit mid-build,
killed clients and daemons, a restart, concurrent clients), each on a private daemon.

[`tools/incr-fuzz`](../tools/incr-fuzz) generates random token edits over `.incr` tests or C++
files, compares the daemon with a cold compile on every state (`-fsyntax-only`), and writes each
divergence, delta-minimized, as a `.incr` regression test.

**Results:** PASS, FAIL, XFAIL, XPASS, UNSUPPORTED, TIMEOUT, and UNRESOLVED (the test is
malformed, or the oracles disagree: a differential test whose oracles disagree tests nothing
until it is fixed). All but PASS, XFAIL and UNSUPPORTED fail the run.

**The draft suite** (`tests/draft`) is generated from the working draft's examples by
`tools/draft-examples`; it is regenerated, never edited. How, its skips and the oracles'
disagreements: [`tests/draft/README.md`](../tests/draft/README.md).

The driver's own tests are fixtures in `tests/driver/fixtures/`, each saying in a `// FIXTURE:`
line which result it must get.
