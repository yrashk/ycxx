# Run pinned external C23 tests

Use a disposable, isolated runner without credentials. Tests compile and execute native
code. Keep source caches read-only and JSON transcripts outside the checkout because they can
contain upstream source. The runner limits time and captured output but does not sandbox code.

Prepare an external cache with `tools/fetch-c23-suites`, then select `c-testsuite`, `gcc`,
`clang`, `gcc-torture`, or `all`.

```sh
tools/fetch-c23-suites --cache /path/outside/the/checkout
python3 -B tests/daemon/supervise.py python3 -B tools/test-c23-suites all --cache /path/outside/the/checkout -j 2 > /path/outside/the/checkout/c23-results.json
```

The example uses the Linux child subreaper. On other hosts use an isolated
runner with equivalent descendant cleanup. Each adapter owns the process group for
each case command through success, output overflow, timeout and
cancellation. A group that outlives its leader produces a `lifecycle-error`
even if the leader exits zero and the bytes match. The adapter preserves
the exit status and comparison separately. The Linux supervisor drains
detached children at suite exit. Only the outer isolated runner can enforce
containment against programs leaving their process group. Do not reuse the
runner or accept a report from an interrupted invocation.

Compiler, linker and FileCheck invocations have separate 1 MiB limits
on stdout and stderr per command. Capture stops on the first excess byte
and reports `output-limit`. The retained prefix can include that byte.
Preprocessor stdout reaches FileCheck as raw bytes only after successful
capture. Truncation, timeout and lifecycle failures never earn verification
credit. These limits apply to adapter case commands. The outer runner must
also bound tool discovery, files produced by commands and total resources.

The runner verifies every requested inventory before starting any compiler. It uses the C
toolchains that `tools/test` discovers and defaults to YCXX's `spec` profile. The c-testsuite
and GCC adapters target the host. The Clang adapter preserves target flags in selected
upstream recipes. Set `--compat=gcc` or `--compat=clang` for YCXX observations. For Clang's
FileCheck expectations, use `--filecheck /path/to/FileCheck` or put `FileCheck-23` or `FileCheck`
on `PATH`.

When `clang` or `all` is selected, an explicit FileCheck path or command pins the tool
for that run. If it is empty, missing or nonexecutable, the command exits with status 1 before
any adapter runs and writes no JSON report. This prevents an accidental fallback to a
different executable. Omit `--filecheck` to allow automatic discovery. If discovery finds
neither executable, FileCheck recipes stay in the report with a `tool-unavailable`
reference result and no verification credit. Independent cases and suites still run.

For an experimental native replay, point `YCXX` at the exact tested build. Confirm its
C23 preprocessing, syntax, object and native execution routes before enabling the corresponding
test features. Use a temporary copy of `tests/features/ycxx.txt` with `c23-preprocess`,
`c23-syntax` and `c23-run` enabled on Linux x86-64 and set `YCXX_FEATURES` to that file.
Set `LC_ALL=C`, `YCXX_NO_DAEMON=1`, `YCXX_GCC` and `YCXX_CLANG` to select the cold run
and pinned drivers. Run each of `spec`, `gcc` and `clang` with `--compat`, `-j 1` and
`--timeout 60`. Record the binary and feature file hashes. Keep unsupported stages visible.

The JSON report includes archive and inventory digests, executable versions, and the complete
selected case results and deferrals. The `clang` adapter replays reference expectations with
Clang and passes eligible FileCheck and leading no-diagnostics recipes to YCXX's C
preprocessor. Unsupported target and diagnostic verification recipes retain a reason.
The per-case `evidence` field and `evidence_totals` report what each result verifies.
`verified-acceptance` and `verified-output` require the corresponding source check
or output comparison. DECISIONS §2.4 excludes diagnostic wording. Neither compiler
receives borrowed diagnostic verification patterns as expectations. The GCC
adapter still counts a raw expected rejection if the compiler rejected for a
different reason. Its `frontend-guard` and `unverified-rejection` dispositions
carry no capability credit. Compile, link, run, option, and harness failures
remain visible in the full suite denominators.
Compiler and oracle disagreements stay in the report. The command exits successfully when
it writes the report. A missing or changed cache fails before any suite runs.

`gcc-torture` uses the authenticated `gcc` cache. It records the original direct C
execution inventory and runs the six reviewed cases with the pinned host reference
compilers under `-std=c23 -pedantic-errors -O0`. Before dispatch every suite checks each peer's
reported release and default target, and Clang's reported Git revision. The
`peer_toolchains` field records missing tools, version, revision and target mismatches
separately. The GCC cache is
authenticated once when `all` selects both GCC suites. [#3599](https://github.com/yrashk/ycxx/issues/3599)

```sh
tools/fetch-c23-suites gcc --cache /path/outside/the/checkout
tools/test-c23-suites gcc-torture --cache /path/outside/the/checkout > /path/outside/the/checkout/gcc-torture-results.json
```

```sh
python3 -m unittest discover -s tools/c23-suites
```
