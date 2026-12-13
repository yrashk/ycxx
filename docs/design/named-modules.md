# Named module units

The front end and project discovery share a parser for directives marked in phase 4. The
front end uses item boundaries to check the declaration's position and identify the module
purview. The project graph retains source sites for inspection and continues to resolve
configured providers independently of semantic analysis.

The first native slice covers interfaces and partitions that require no imports. An
ordinary namespace function or object attached to a named module carries that module in
its semantic identity. A partition's entities use the containing module's name. Linkage
specifications preserve global module attachment. Internal-linkage declarations stay
translation-unit-local. GCC and Clang use the same `W` name components for module-owned
namespace functions and objects.

An import-free unit with no dynamic initialization emits an empty initializer. In the
GCC 16.2 and Clang 23.1 object probes, the initializer for `sample.core:one.two` is
`_ZGIW6sampleW4coreWP3oneW3two`. The first partition component starts with `WP`. Later
components use `W`. Ordinary declarations within the partition use only `W6sampleW4core`.

An implementation unit without a partition needs the implicit import of its primary
interface. Import resolution and the interface value consumed by semantic lookup are
tracked in [#319](https://github.com/yrashk/ycxx/issues/319). As described in
[the query-engine design](query-engine.md#b10-textual-inclusion-modules-odr), a named
interface has its own preprocessing configuration and declarations. An importer depends
on the configured provider and its interface value. Header units and their macro deltas
are covered by [#320](https://github.com/yrashk/ycxx/issues/320).

The compiler pipeline's `ModuleProviders` resolves edges for the ordered configured
translation-unit IDs. Builds with the same inputs share the graph across output names.
`ModuleProviderReport` adds physical source sites for diagnostics and inspection. The
IDs in `ycxx show --format=json` are local to the report. The configured
provider fixture under `examples/project-build/module-providers` exercises conditional
providers and a diamond.

Build and link select the same semantic translation-unit identity for an importer.
A configured importer has an identity for each ordered provider set while its
preprocessing file stays the same. Units without named imports keep their ordinary
identity. The declaration-group cache uses a source-only key, so configured importers
currently bypass that cache until the key can account for imported declarations.

An ordinary translation unit can use a direct top-level import of a configured
primary interface that exports ordinary namespace functions with builtin parameter
and return types. A public definition can deduce the builtin return type. The source projection
keeps the written placeholder in the declaration and carries the deduced type separately, so a
same-module redeclaration and a call use the corresponding type. The emitted symbol also carries
the completed function type for an address-only reference. Persisting return deduction and
checking the declaration digest when linking separately supplied objects follow in
[#3990](https://github.com/yrashk/ycxx/issues/3990).
A configured primary interface can import another source primary
interface in the same set. Its public projection includes supported declarations
from every transitive re-export, with the original entity and attachment.
Source projections record which exported namespaces are inline. Importers apply
the inline lookup set at the import point, while the bindings and symbols retain
their original namespace.
Configured imports with conflicting inline status for the same namespace path
diagnose at the import where the conflict becomes visible. Clang's distinct
lookup behavior for this case is tracked in [#3961](https://github.com/yrashk/ycxx/issues/3961).
An ordinary import stays visible inside the importing interface and to its same-module
implementation unit. Outside importers see the declarations carried by its re-exports.
Lookup reads the provider's exported declarations after the written import. The
consumer uses the provider's original module-attached entity and emits a startup call
to its module initializer. Repeated imports of the same interface share that call.
The configured importer references the initializer even for an empty interface.
GCC 16.2 and Clang 23.1.6 omit the reference when the provider has no dynamic work.
Both peers reference the same initializer entry when the provider has required dynamic
initialization. The startup work is tracked in #2897.
The interface projection is a separate query, so provider body edits can rebuild the
object and reuse the importer's semantics when the exported declarations agree.
Interfaces with dependencies use the configured provider identity for that query.
The provider graph prevents semantic requests into a cycle. A primary with no
local dynamic initializers calls its direct dependencies from the module initializer.
Exported using-declarations, namespace aliases, and reachable default arguments need
more interface data (#2893 and #2894). Custom symbol names are tracked in #2896.
Imports in linkage specifications are part of the remaining import forms in #319.

## Compiled primary interfaces

`ycxx cxx --precompile example.cppm -o example.ycmi` writes the builtin-function
projection of an import-free primary interface. The artifact starts with a format
signature and version. It carries the module's name, canonical target with its
environment and deployment version, compatibility mode, exceptions and RTTI settings,
namespace bindings and complete supported function types. The payload identifies builtin
types by name. Function bodies and source positions are absent from the payload, so edits
to those alone preserve its bytes.
The current format does not represent inline namespace lookup. Providers exporting an
inline namespace use the configured source path until the format carries that property
[#3960](https://github.com/yrashk/ycxx/issues/3960).

Version 2 records which exported functions already have definitions when the ordinary projection
also covers the primary's implicit bindings. Implementation units use this information to check
redeclarations at their module declaration's import point. Version 1 supplies the supported
declarations for explicit imports. Version 3 adds the names and declaration fingerprints of ordinary
direct compiled dependencies for explicit imports. Object pairing retains the declaration-only
fingerprint across all three versions.

`-fmodule-file=example=example.ycmi` supplies a provider by name to the same configured
module graph used for source imports. The reader checks the file format, module name,
target, compatibility mode, exceptions and RTTI settings before recreating declarations
in the importing world. It reads the artifact from the session file table, so replacing
or removing the mapped file invalidates the relevant importer. Object dependency files
include the artifacts used by their translation units. Matching a compiled interface to
a known provider object is tracked in #2903. Project manifest support is tracked in #2904.
