# Compiler tuning

A tuning profile is a project-owned JSON file that opts a build into specific compiler
strategies. A rule ties a strategy to a compiler build, a target, a baseline, and a shape in
the compiler's intermediate representation (IR). Keep accepted profiles with the workloads
you measured and pass them with `-fycxx-tuning=PATH`.

On x86-64 Linux, the heuristic baseline supports division fusion and shorter `i64`
constant encodings. With the `-O0` baseline, x86-64 Linux, AArch64 Linux, and arm64
Darwin support the same L2 rewrite for unsigned division and remainder by powers of two.
Each rule names the phase, versioned input representation, and target triples where it can apply.

## Capture and replay an exact rule

From the ycxx checkout, use `ycxx` from the build you want to tune. Capture a cold JSON Lines
trace and export an exact rule for the example's `shard_index` function.

```sh
YCXX_NO_DAEMON=1 ycxx cxx --target=x86_64-pc-linux-gnu \
  -fycxx-optimize=heuristic --trace-engine=json \
  -c spikes/optimization/division/workload.cpp -o baseline.o 2>baseline.ndjson
tools/tuning-profile baseline.ndjson --function shard_index >division.tuning.json
ycxx tuning show division.tuning.json
```

The exporter reads the compiler build from `CompilerTuning` and the full typed L2 graph from
`Codegen`. Use `--event ID` in place of `--function` if a name identifies more than one
event. An exact rule compares graph contents, including types, constants, and operand wiring.
The exporter defaults to division fusion. Specify
`--decision ycxx.x86_64.codegen.constant-materialization.v1` to capture a rule for shorter
constants and `--id ID` to give the rule a project-specific name.
To inspect one rule, pass `--rule ID`. Use `ycxx tuning show --format=json PROFILE` for a
validated, normalized profile that another tool can read or replay.

Compile the same input with the profile and inspect the observed decisions.

```sh
YCXX_NO_DAEMON=1 ycxx cxx --target=x86_64-pc-linux-gnu \
  -fycxx-optimize=heuristic -fycxx-tuning=division.tuning.json --trace-engine=json \
  -c spikes/optimization/division/workload.cpp -o tuned.o 2>tuned.ndjson
ycxx tuning coverage tuned.ndjson
ycxx tuning coverage --format=json tuned.ndjson
```

Check that the rule applied to `shard_index`, then run your workload's tests and benchmark
the baseline and tuned builds with the same inputs and settings. `savedBytes` measures code
size. Use the benchmark to measure execution time.

## Cover more shapes with a pattern

An `l2-block-pattern` matches up to eight instruction steps in order within one L2 block.
Other instructions may appear between steps. Each step specifies an opcode and can constrain
the type of its first result or the operands. An `inputs` array lists operands in order.
Repeating a name requires the same SSA value, and JSON `null` leaves that operand unconstrained.

For example, replace the exported rule's `match` object with this pattern to try the same
strategy in units where a 64-bit unsigned divide precedes a 64-bit unsigned remainder in the
same block.

```json
{
  "kind": "l2-block-pattern",
  "nodes": [
    {"op": "udiv", "resultType": "i64"},
    {"op": "urem", "resultType": "i64"}
  ]
}
```

The pattern selects the strategy for the unit. The solver checks which operations can fuse.
An exact graph match takes priority over a block pattern. A tie at the highest matching
priority uses the baseline for that decision. If the match budget runs out before resolving
potentially competing patterns, the baseline applies unless an exact rule wins. Rules for
different decisions can apply to the same unit independently.

Run the tuned compile and coverage commands again after editing a rule. Use a broad pattern
only after checking its matches, rejections, and benchmark results on the intended workload.

## Share a profile across targets

Put target triples in `requires.targets` on each rule. A profile can contain independent
rules for several backends, or one rule shared across backends. For example, the following
profile requests the L2 rewrite on two Linux targets and arm64 Darwin. Replace the example
compiler fingerprint with the value from your trace.

```json
{
  "format": "ycxx.tuning",
  "version": 1,
  "rules": [
    {
      "id": "unsigned-division",
      "phase": "l2-optimize",
      "input": "ycxx.l2.graph.v1",
      "decision": "ycxx.l2.optimize.unsigned-division.v1",
      "requires": {
        "compilerBuild": "00000000000000000000000000000000",
        "targets": ["x86_64-pc-linux-gnu", "aarch64-unknown-linux-gnu", "arm64-apple-darwin"],
        "baseline": "none"
      },
      "match": {
        "kind": "l2-block-pattern",
        "nodes": [{"op": "udiv", "resultType": "i64"}]
      },
      "action": {"kind": "apply-rewrite", "strategy": "unsigned-power-of-two"}
    }
  ]
}
```

Compile with `-O0 -fycxx-tuning=PATH` on each target and check its coverage and benchmark
results before sharing the rule. The pattern selects the unit. The rewrite independently
checks each operation, requires a single-use power-of-two constant, verifies the new L2,
and checks target emission and code size before accepting it.

To start with an exact capture, use `-O0 --trace-engine=json` and pass
`--decision ycxx.l2.optimize.unsigned-division.v1` to the exporter. The exporter scopes
each rule to the trace's target. Use separate rules when targets produce different exact
graphs. Target triples are open-ended. Listing a Wasm or later target records a scope
that can be used once that compiler backend implements the decision.

## Read decisions in the engine tree

Run the tuned compile with `--trace-engine=interactive` in place of `--trace-engine=json`
and leave the trace connected to the terminal. Press `/`, enter `kind:TuningDecision`,
and select a result under `Codegen`. The detail pane shows the rule IDs, decision outcome,
reason, and any fused pairs and bytes saved. Filter for `kind:CompilerTuning` to check
whether the profile loaded for the request.

For an agent, `ycxx tuning coverage --format=json TRACE` reports per-rule counts for
application, rejection, ambiguity, shadowing, and exhausted match budgets. Each rule also
reports its `loadStatuses`, including `eligible`, `stale_compiler`, `target_mismatch`,
`unsupported_target`, `baseline_mismatch`, and `compiler_unavailable`. Request-level
statuses appear in `profileStatuses`. The coverage command accepts `-` to read
standard input. For combined traces, each rule's `byTarget` counts show where it
loaded and applied. For the decision, reason, and byte counts on individual units, read the
`tuning_result=` JSON payload in the `TuningDecision` event's `value`.

Coverage counts events present in the trace. Use `YCXX_NO_DAEMON=1` when measuring a whole
workload because a resident compile can reuse a parent query and skip its children.

[Engine trace format and controls](../TRACE.md)

## Keep and refresh a profile

- Save an accepted profile with the project. Pass it on object or source-link invocations.
  Relative paths resolve from the invocation directory, and `-MD` adds the profile to the
  dependency file.
- Put a report path or identifier in the rule's optional `evidence` field. `tools/tuning-profile`
  can set it with `--evidence`. Record which tests ran and the baseline and tuned measurements.
- If a rule reports `stale_compiler`, capture a baseline with the current compiler,
  review each affected rule, and replay the tests and benchmark before updating the stored
  profile. If an exact rule stops matching, compare the new L2 graph with its previous capture.
- If `ycxx tuning show` reports a validation error, use its source range and JSON Pointer
  to locate the failed field. The schema is also installed as
  `share/ycxx/schemas/tuning-profile.schema.json` under the SDK prefix.

[JSON Schema](../design/tuning-profile.schema.json) ·
[Profile format reference](../design/optimization.md#profile-file-format) ·
[Compiler diagnostics](diagnostics.md)
