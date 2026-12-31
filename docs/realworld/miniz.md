# Miniz codec gate on Linux x86-64

[#4402](https://github.com/yrashk/ycxx/issues/4402) measures hosted compilation
and interoperability under [#3427](https://github.com/yrashk/ycxx/issues/3427).
It gives no ISO clause or full ZIP coverage credit.

## Prepare inputs outside the repository

Use the [Miniz 3.1.2 commit archive](https://codeload.github.com/richgel999/miniz/tar.gz/77d0dce8627735138c51770d1799a1ef48f2117d)
(MIT, bundled Catch2 under BSL-1.0 unused). Set `archive` to its absolute
path. Use a fresh private directory, CMake 4.3.0, Ninja and the repository's
pinned peer environment. CMake generates the upstream visibility header.
The offline driver checks both digests before compiling and only copies the
required regular files into a private directory.

```bash
set -eu
rev=77d0dce8627735138c51770d1799a1ef48f2117d
work=$(mktemp -d)
test "$(wc -c < "$archive")" -eq 290464
printf '%s  %s\n' baa14349e7c5efb4a493a03af7d2f29d0ef45d87d488567fe5360edb33f8b7ba "$archive" | sha256sum -c -
tar -xzf "$archive" -C "$work" --no-same-owner --no-same-permissions
cmake -S "$work/miniz-$rev" -B "$work/config" -G Ninja \
  -DCMAKE_C_COMPILER="$YCXX_GCC" -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DBUILD_EXAMPLES=OFF -DBUILD_TESTS=OFF -DINSTALL_PROJECT=OFF
header=$work/config/miniz_export.h
printf '%s  %s\n' dd6af47d51185caca206be009c7261eb85ae8a2b97f11493d9cbafb7cdf336b9 "$header" | sha256sum -c -
```

## Run each lane independently

From the YCXX checkout with a matching build, run each command separately.
Each emits JSON lines and returns failure on any failed or blocked row.
A missing or unauthenticated prerequisite is a setup error.

```bash
driver=tests/daemon/c23_miniz.py
python3 -B "$driver" "$archive" "$header"
python3 -B tests/daemon/supervise.py python3 -B "$driver" "$archive" "$header" --ycxx build/bin/ycxx
python3 -B tests/daemon/supervise.py python3 -B "$driver" "$archive" "$header" --ycxx build/bin/ycxx --stock
```

All providers use strict C23 with `_POSIX_C_SOURCE=200809L` for hosted
declarations. The codec builds unchanged `miniz.c`, `miniz_tdef.c` and
`miniz_tinfl.c` with the documented `MINIZ_NO_ARCHIVE_APIS` and
`MINIZ_NO_STDIO` switches. Each compiler builds and links its own providers
and C23 and C++26 consumers. Only zlib streams cross compiler boundaries.

| Lane | Provider objects | Consumer links | Local encodes | Cross decodes |
| --- | ---: | ---: | ---: | ---: |
| GCC 16.2.0 and Clang 23.1.6, each at O0 and O2 | 12 | 8 | 32 | 128 |
| YCXX spec/gcc/clang, cold and resident | 18 | 12 | 48 | 768 |

The second command includes peer controls. Every encoder runs the empty,
nine-byte, repetitive and multi-block binary cases, checking CRC32, Adler32,
round-trip bytes, truncation and trailer corruption. Each peer stream goes
to every opposite peer consumer and vice versa. Each YCXX consumer exchanges
all four streams both ways with each of eight peer consumers. A missing
provider leaves dependent rows in the denominator.

Nine `provider-pair` rows compare cold and resident SHA-256 digests for
each provider and profile. Missing objects fail their pairs. A mismatch
fails the gate independently of the 18 compile results and the linked
image comparisons, since linking can discard differing object metadata.

Each resident consumer must match its cold executable. Across six
profile/language combinations, a private header changes the successful
exit from 0 to 43 and back. The driver runs the short case after each
edit, unchanged repeat and restoration, checking provider hashes before
and after each build. JSON traces must show an executed Build on both
changes and a reused Build with zero execution on the repeat. The edited
image must change, repeat byte-for-byte, then return to its cold hash.

The consumer link reads objects. To check reuse of the provider builds,
the driver also replays all three original provider requests between the
repeat and restoration while the edit is active. The consumer edit advances
the revision. The first 18 `provider-validation` rows allow a verified Build
when the engine checks unchanged dependencies, or a reused Build on a hit.
Each request is immediately repeated. All 18 `provider-reuse` rows require
a reused Build. Both stages require zero execution and identical output
bytes. For repeats and provider replays, both `executed` and `cutoff` in
the trace summary must be zero. The driver counts every event by outcome
and checks the total and all ten outcome counts against the JSON summary.
This catches a reused root with an executed dependency even if the summary
claims zero executions. A [cutoff](../TRACE.md#the-summary)
means the cell ran and produced an unchanged result. Unavailable pairs,
edits, repeats, replays and restorations count as failures.

The driver records wall seconds per row, cumulative
maximum RSS among finished child processes and the resident daemon's peak
RSS from Linux procfs in KiB. Separate warmup and memory rows check that
the same daemon served the resident builds. Missing memory data fails the
measurement while retaining the cross-decode rows. These measurements include harness overhead
and do not isolate memory use by individual compiler phases.

The third command separately measures cold stock preprocessing, syntax and
object generation. Preprocessing requires nonempty output and reports its
byte count and SHA-256. There are 12 rows per stage across all three YCXX profiles including
`miniz_zip.c` without the two exclusions. Other targets and the historical
36-row per-stage comparison remain tracked in #3427.

## Linux x86-64 results at 335840a55

The [main replay](https://github.com/yrashk/ycxx/issues/4402#issuecomment-8252793753)
at `335840a55af5c60c1803384c4ec8f37cd9b4af4d` passed every codec row
in the table. The binary identifies build revision `ce4675a39`, whose tree
matches the merged revision. This replay predates the stricter trace
checks in #4814. All 9/9 cold and resident provider pairs matched byte for
byte. Consumer edit, repeat and restoration each passed 6/6. Provider
validation and immediate reuse each passed 18/18 with zero reported
executions and early cutoffs. The daemon reported no errors.

Median provider wall time across nine requests per lifecycle was 0.117 s
cold and 0.079 s resident. The daemon peaked at 242408 KiB. Other work ran
concurrently, so these timings cannot establish a speedup.

The stock command exited unsuccessfully. Preprocessing passed 12/12.
Syntax and object generation each passed 0/12. YCXX diagnosed an unsupported
function prototype at `miniz_zip.h:347:113` (#3427).
