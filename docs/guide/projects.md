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
- Passing a library or a host tool to `ycxx build` highlights its rule in `build.ycxx`.
  Build an executable that lists the library in `deps`, or use the host tool as a generator input.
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

Paths ending in lowercase `.c` select C23. Other paths, including `.C`, select C++26.
The same suffix rule applies to glob matches and generated source paths. A source record
overrides the suffix, as in `sources = ["main.cc", {path = "bridge.c", language = "c++"}]`.
The accepted values of `language` are `"c"` and `"c++"`. Included headers use the
including source's language.

C23 compilation is experimental. The first subset supports direct `int` functions,
initialized `int` locals, arithmetic and comparisons, an `if` with a return statement,
and direct calls with integer or local address arguments. For example, a C source
can define `int twice(int n) { return n + n; }` for a C++ caller declaring
`extern "C" int twice(int);`. A path through a scalar expression can contain up
to 128 binary operators and parenthesized groups combined.
See [#3419](https://github.com/yrashk/ycxx/issues/3419) for scope and verification.

### Run source checks and policies

Select a catalog for a C++ target with `check_catalogs` and set each rule by
its catalog-qualified ID. Levels are `off`, `warning`, and `error`. Warning
findings are shown on successful builds. An error prevents publication.

```text
cpp.executable "app" {
    sources = ["src/main.cc"]
    check_catalogs = ["checks.json"]
    checks = { "app/no-poll-in-loop" = "error" }
    policies = "warning"
}
```

A catalog is a JSON document validated against Draft 2020-12 JSON Schema.

```json
{
  "schemaVersion": 1,
  "catalog": "app",
  "rules": [
    {
      "id": "no-poll-in-loop",
      "title": "Keep poll calls out of loops",
      "message": "Move this poll call outside the loop.",
      "check": {
        "kind": "match",
        "query": {
          "all": [
            { "callee": "device::poll" },
            { "ancestor": { "any": [{ "kind": "while" }, { "kind": "for" }, { "kind": "do" }] } }
          ]
        }
      }
    }
  ]
}
```

Only rules selected in `checks` run. A target searches analyzed function
bodies in its own source inputs, including generated sources. The primary
location of a finding belongs to one of those source files. Libraries can set
their own selections. Mark a manual or unsupported rule as `unavailable` and
supply its coverage note. The build rejects attempts to enable it. Edits to a
catalog participate in resident and watched builds.
[Semantic node queries](../design/node-queries.md)

`policies = "error"` enables checked ownership and effect verification for
the executable and its source libraries, including checks at link time.
`policies = "warning"` reports policy findings from the source inputs and
permits an ordinary link. A source library can require either level. The
strongest requirement in the dependency graph applies to the executable.
Host executable targets also accept these fields.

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
- An ordinary implementation unit shows an implicit import at its `module example;` declaration.
  Its provider is the configured primary interface for the named module.
- Run `ycxx show app --against before.json --format=html > changes.html` to compare module
  dependencies with a saved JSON plan and follow links into the current graph.
- Set `module_files = [{ name = "geometry", file = "interfaces/geometry.ycmi" }]` on a native
  C++ executable or library to load a compiled primary interface. The `file` can also be
  a declared generator output such as `artifact("geometry_interface", "bmi")`. Link the
  provider object through the ordinary project link inputs, for example through a provider
  archive. The module graph links the configured provider to the binding in `build.ycxx`.

See the [language guide](language.md#named-module-interfaces) for the supported interface subset
and artifact production, and [#319](https://github.com/yrashk/ycxx/issues/319) for further module work.

## Compatibility and proposals per target

In `ycxx build`, a C++ target takes `compat = "gcc"` (or `"spec"`, `"clang"`) and
`proposals = ["p2688r6"]`. A library's `public_proposals` also applies to its dependents.

## Further reading

- [Runnable build examples](../../examples/project-build)
- [Build design](../design/build.md)
- [#1251](https://github.com/yrashk/ycxx/issues/1251)
