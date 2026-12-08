# Build projects

`ycxx build` builds the targets a workspace declares in `build.ycxx`, and `ycxx show` lets you
inspect the resolved plan before and after a build. This guide covers targets, cross-target
builds, generators, host tools, witnesses and C++ modules in the plan.

## Build a workspace

Run `ycxx build app` from the directory with `build.ycxx`. The resident engine builds executable
targets from C++ source groups and declared external generators. The executable goes in
`.ycxx/out/app`.

- Use `--trace-engine=interactive` or `--trace-engine=json` to inspect the tool steps and native
  compiler queries.
- Use `ycxx build app --watch` to rebuild after workspace edits.
- An unknown field in `build.ycxx` points at the field name and suggests a replacement when
  there is one clear match among that target's fields.
- A failed native link reports each linker error. In the interactive trace, select the `Link`
  event for a fresh failure or the `WorkspaceBuild` event when the build reuses that result.
  In interactive watch, press `g` for the latest request and its diagnostics.
- A publication error identifies the target and the output path that failed. If a directory
  occupies the executable path, move it aside and run the build again.

Stdout contains the executable path. Stderr shows the result and elapsed time, including
whether the target was already up to date or outputs were restored from memory.
A terminal shows a single live status line for slower builds. Set `NO_COLOR=1` for
uncolored text. Watch mode shows each rebuild result and a count of watched files.

The bundled C++ rule package builds from source. A workspace can replace its C++ rules with
`use plugin("tools/custom/rules") as cpp`.

### Source paths

Write paths in `sources` from the workspace root. For example, use `"lib/main.cc"` for
`main.cc` in the workspace's `lib` directory. Absolute paths and `..` components are rejected.
YCXX reserves `.ycxx` for build state. Refer to a declared generator output with
`artifact(target, output)`.

### Preview the next build

Run `ycxx build app --dry-run` to see which known generators would run, which results the
resident daemon can reuse, and which steps depend on a tool result or a native input check.
The preview reads current inputs and cached results without running tools, compiling code,
or publishing outputs. A cold workspace with an unresolved rule shows the first rule result
the build needs. Pass `--target` to preview another target configuration.

## List the targets

Use `ycxx show --targets` to list the workspace's declared target names and rule kinds before a
build. Add `--format=html` for a catalog with links to their declarations in the manifest.

## Inspect the plan

`ycxx show app` describes the resolved plan and how each input was selected. Its JSON snapshots
can be compared with the checkout and rendered as a standalone HTML report.

- Use `ycxx show app --tree` for the target's dependency tree in the terminal. Shared
  dependencies are expanded once. The tree marks plans that need more rule results.
- Use `ycxx show app --format=html` to follow resolved library and named artifact dependencies
  back to their declarations.
- Add `--against before.json` to compare dependency counts with a saved JSON plan.
- If library dependencies form a cycle, the report identifies the dependency that closes it and
  lists the dependencies that lead back to it. It underlines an authored `deps` entry when its
  location is available. Select the `ProjectPlan` error in the interactive trace to see those
  locations in color.

### The HTML report

- **Target dependencies** lets you follow producers and open their use sites in `build.ycxx`.
- The **Graph** view lets you expand a target's dependencies and dependents and inspect each
  connection's declaration in the same standalone report.
- In an incomplete plan, you can also explore resolved components that are disconnected from the
  selected target.

## Build for another target

Use `ycxx build app --target=arm64-apple-darwin` or `--target=x86_64-pc-linux-gnu` for a separate
native output under `.ycxx/targets/<triple>/out/app`. Pass the same option to `ycxx show app` to
inspect that variant.

Generators and witnesses can use `target_triple()` and `host_triple()` in `args` or
`environment` to pass canonical triples to the tool.

## Generators and host tools

A generator must leave a separate regular file for each declared output. When a generator runs
after planning, a collection failure names the required output and points to its filename in
`build.ycxx` when it can locate the written value. If two declarations resolve to the same file,
the diagnostic identifies both.

A generator can take the executable output of a `cpp.host_executable` rule as an input. ycxx
builds the tool for the host even when the app targets another platform.

- Host tools and target apps can share disk-backed C++ libraries through `deps`.
- Generators and witnesses can track helper executables by path and run generated executables
  selected as named artifact inputs.
- Rule packages can read generated inventories from the same host tool chains through
  `plan_inputs`.

Examples:

- [Native host tool example](../../examples/project-build/native-host-tool/README.md)
- [Shared library diamond example](../../examples/project-build/host-cxx-libraries/README.md)
- [Host planning input example](../../examples/project-build/host-planning-inputs/README.md)

## Generated headers and sources

Host executables can declare `generated_headers` from ordinary generators that run before the
host compile. They can also put an artifact from such a generator in `sources`, alongside disk
paths and globs.

- Libraries linked into a host tool can also declare generated headers. A shared library can use
  the same declaration in a native scanner and a foreign app.
- Host-linked libraries can also mix disk sources and generated C++ artifacts.

Examples:

- [Generated host header example](../../examples/project-build/host-generated-headers/README.md)
- [Generated host source example](../../examples/project-build/host-generated-sources/README.md)
- [Generated host library header example](../../examples/project-build/host-library-generated-headers/README.md)
- [Generated host library source example](../../examples/project-build/host-library-generated-sources/README.md)

## Static archives and link inputs

Libraries can pass ordered generated static archives through their dependencies. The native link
reuses equal archive bytes. A source-built example rule wraps a Make-based C library as one build
action and links its archive into the app.

- Native host tools can link ordered generated archives through `link_inputs` and inherit
  `public_link_inputs` from libraries, including when the selected app targets another platform.
- A shared library can choose explicit `host` and `target` archives, generated headers, or
  generated sources at the same position.

## Witnesses and toolchain observations

A typed witness can select the native artifact directly with `tool = input("name")` or use an
executable generated from it.

`ycxx build app --probe-toolchain` measures the selected rule compilers. Inspect the observations
with `ycxx show app`. The native leaf example pins `cxx("ycxx")` and measures native
shared-library linking and loading.

- Import `builtin:capabilities` to project selected observations into a generated C++ header with
  `constexpr` values.
- A source-built rule package can run its own witness and export a support state or a structured
  fact to a consumer using `value("target", "field")`.
- If a witness stops on a signal or exceeds its 10-second deadline, the build points to the
  requesting rule and names the tool. Select the `RuleWitness` error in the interactive trace to
  see the same report, including captured stderr when available.
- The plan's **Value bindings** section links each resolved binding to its use in `build.ycxx`.
- In a saved plan comparison, **Value binding changes** shows which bindings were added or
  removed.

Examples:

- [Native host witness](../../examples/project-build/native-host-witness/README.md)
- [Host producer chain](../../examples/project-build/host-producer-witness/README.md)
- [Native leaf rule example](../../examples/project-build/native-leaf-rule/README.md)

## Runtime assets

The shader examples publish bundles through `runtime_assets`. Each successful build switches the
target's runtime asset set together and removes obsolete owned names.

- The shader bundle plans its modules from a generated inventory using a named `plan_inputs`
  binding.
- The reflection example uses a compiled shader's uniform buffers and fixed-size sampler arrays
  to generate `constexpr` C++ bindings. Shader edits with the same layout reuse the native
  executable.

## C++ modules in the plan

The build trace and resolved plan show named C++ module imports, their project providers,
ambiguity, and cycles for the selected target.

- Run `ycxx show app --format=html > plan.html` and find **Module graph** in the report to follow
  links from imports to their provider declarations.
- Use `ycxx show app --format=json` to read these dependencies and their physical source
  locations as a structured `module_graph`.
- Run `ycxx show app --against before.json --format=html > changes.html` to compare module
  dependencies with a saved JSON plan and follow links into the current graph.

Named-module compilation and BMI support are tracked in
[#319](https://github.com/yrashk/ycxx/issues/319).

## Compatibility and proposals per target

In `ycxx build`, a C++ target takes `compat = "gcc"` (or `"spec"`, `"clang"`) and
`proposals = ["p2688r6"]`. A library's `public_proposals` also applies to its dependents.

## Further reading

- [Runnable build examples](../../examples/project-build)
- [Build design](../design/build.md)
- [#1251](https://github.com/yrashk/ycxx/issues/1251)
