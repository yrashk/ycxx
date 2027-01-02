# Module conformance inventory

This inventory follows the [draft and CWG pins](PINS). Example IDs refer to the
[ordered example inventory](examples.tsv), including examples that still need a
harness or a native implementation. The evidence column lists a fixture,
measurement or issue. The last column records the checks still needed for
native conformance.

Named module implementation is tracked in [#319](https://github.com/yrashk/ycxx/issues/319)
and its first configured import slice in [#2852](https://github.com/yrashk/ycxx/issues/2852).
Header units and the standard library modules are tracked in [#320](https://github.com/yrashk/ycxx/issues/320).
The ordered fixture work is tracked in [#76](https://github.com/yrashk/ycxx/issues/76),
[#2372](https://github.com/yrashk/ycxx/issues/2372) and [#2854](https://github.com/yrashk/ycxx/issues/2854).
This audit is maintained in [#2864](https://github.com/yrashk/ycxx/issues/2864).

The reviewed #2844 integration at `d2b9ff0e9` records nine passes and eleven
expected failures across 20 selected module and preprocessing fixtures. Cold
and resident outcomes agree. Pinned GCC records 16 passes and four expected
failures, and pinned Clang records 19 passes and one expected failure. The native
compiler emits provider objects that link and run with both pinned peer importers
in all three native modes.
Configured source imports for ordinary functions landed in #3796. Separate-invocation
interface production and loading landed in #3802 and #3807. Implicit imports of the
configured source primary in ordinary implementation units landed in #3836. Other
source dependency forms continue in #2892.

## Pinned requirements

### [module.unit]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `module.unit-1`, project named directive discovery, `daemon.module_attributes` on #2966 | Check module classification and reserved module names, including the libycxx standard library modules. The staged check rejects misplaced standard attributes in spec and Clang modes and accepts them in GCC mode. |
| 2 | `module.unit-1`, project provider conflict reporting | Exactly one primary interface, including zero and duplicate cases with correct diagnostic policy. |
| 3 | `module.unit-1`, `module.import-1` | Unique partitions, direct or indirect export of every interface partition, partition identity and outside access. |
| 4 | `module.unit-1` passed in cold and resident native runs on #2892 and with both pinned peers. `daemon.module_interface_loader` on #3947 and landed #3836 cover ordinary implementation units. | Ordinary implementation units load their configured source primary and the supported bindings of a compiled primary. The artifact case checks source removal, dependency files, object pairing and cold and resident agreement after replacing the interface. Verify the full ordered partition example on main. |
| 5 | #2844 phase-four module placement | Purview and private fragment boundaries as consumed by later rules. |
| 6 | #2844 global fragment and attachment | Compare global declarations from plain TUs and textual includes against module declarations. |
| 7 | #2844 mixed-object C++ linkage probe, #3437 namespace redeclarations, #2896 qualified-friend probe | Keep attachment separate from name linkage and language linkage. Both pinned peers reject qualified and unqualified definitions attached to a named module that would redeclare a global-fragment namespace member, including the inherited C and internal-linkage cases. An explicit linkage specification preserves global attachment. The qualified-friend probe passes with pinned Clang and diagnoses an attachment conflict with pinned GCC. Verify the friend case when the native class projection is available. |
| 8 | `unit.named_module_interface`, `daemon.project_configured_module_import` and project graph checks in landed #3836 cover the implicit source primary for an ordinary implementation unit. `module.unit-2` passed in cold and resident native runs with #2893 and #2897 together and with both pinned peers. | Verify the full ordered example on main with partitions, variable projection and startup. |

### [module.interface]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `module.interface-1`, #2844 export placement | Test export contexts, enclosing namespace requirements and nested exports, including passing controls. |
| 2 | `daemon.project_configured_module_import` on #2852 and `daemon.project_primary_reexports` on #3960 | A configured importer finds the enclosing namespace of an exported ordinary function after the import and rejects that namespace before it. An exported function in an inline namespace participates in enclosing-namespace lookup and keeps its original binding. The pinned peers also pass the fully qualified and using-declaration controls. Persisted inline namespaces, global namespace implications and header-unit implicit export remain. |
| 3 | `module.interface-1`, #2844 export diagnostics | Check the internal-linkage export restriction and the header-unit exception. |
| 4 | `module.interface-1` | Preserve all required rejecting locations and valid nearby constructs. |
| 5 | `module.interface-2`, `module.interface-3`, `daemon.module_using_declarations` on #2893, `unit.named_module_interface` on #3023 | Native and both pinned peers load supported namespace-scope aliases through an exported using-declaration. Conflicting alias types diagnose at their uses. The staged #2894 branch also exports an alias to a class with module linkage. The ordered `module.interface-3` passes cold and resident and with both pinned peers. The staged #2893 branch projects global allocation and deallocation overloads, with a resident edit control and mixed ABI checks. The staged #3023 fix accepts export of an external concept from a global-fragment header and diagnoses an anonymous-namespace concept. Both pinned peers agree and import the positive case. Other scope rebinding cases remain in #2893. |
| 6 | `module.interface-4`, `daemon.module_reachable_classes` on #2894 | All three compilers accept the same-name typedef re-export and reject the class re-export. The native test requires the module-linkage diagnostic, including in cold and resident builds. The rest of the implicit export and namespace redeclaration rules remain. |
| 7 | `module.interface-5`, `basic.link-2`, `daemon.module_using_declarations` on #2893, #3372 | The ordered linkage case checks an exported global-fragment using-declaration and three conflicting redeclarations. Native cold and resident runs and both pinned peers pass. Track TU-local exposure and the conflicting annotation in `module.interface-5` under #3372. |
| 8 | `module.interface-6` | Test exports inherited from namespace and linkage wrappers, including legal and illegal using declarations. |

### [module.import]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | #2844 parser checks, `daemon.module_private_fragment` on #2895, `daemon.module_attributes` on #2966 | The focused case checks independent public and private import sequences. Spec mode accepts a private import after a public declaration and pinned Clang rejects it. Named, partition and header-name attribute controls pass in their measured modes. The resident trace verifies provider reuse after an attribute-only edit. |
| 2 | `daemon.project_configured_module_import` in #3796, `daemon.module_interface_loader` in #3807, `daemon.project_module_artifacts` in #3821 and `basic.lookup.general-1` on #2892 | Both pinned peers and native cold and resident builds use exported ordinary namespace functions from the written import and reject hidden names and uses before import. The source importer follows configured provider replacement, body edits and signature edits. Disk and generated interface inputs cover the ordinary-function subset in separate invocations and project builds. Further declaration kinds and lookup versus reachability remain in #2893 and #2894. |
| 3 | `module.unit-1`, `daemon.module_import_sets` on #2892, `daemon.header_unit_declarations` on #2937 | The header's ordinary named import uses the configured provider, including after replacement in a resident project. Check the source loader on main and extend these cases to persistent interfaces in #2878. |
| 4 | `module.unit-2`, `module.import-1` | Test same-module partition resolution, declaration ordering and outside rejection. |
| 5 | `unit.pp` and `header-unit-macro.incr` in #2887, `daemon.header_unit_declarations` on #2898 | Landed native checks cover independent preprocessing with isolated importer macro and counter state. The staged semantic checks cover repeated resolved paths and declarations visible at import. Library importable headers and physical file identity remain. |
| 6 | `daemon.header_unit_declarations` on #2898, pinned peer probes | Native and both peers reject non-inline external function and object definitions. Direct imports share initialized arithmetic and array storage for repeated resolved paths and diagnose later conflicting declarations. Additional internal definitions and cross-unit ODR cases remain in #2898 and #2896. |
| 7 | `daemon.project_primary_reexports`, `basic.lookup.general-1`, `daemon.module_import_sets` on #2892, `daemon.header_unit_declarations` on #2898 and #2937, `daemon.module_interface_dependency` on #3874 | A configured diamond retains the originating primary's binding across both paths. Its ordinary import is visible to an implementation unit and hidden from outside lookup. Compiled ordinary dependencies check hidden names, direct imports, transitive validation and dependency replacement in driver and project builds. Both pinned peers accept the body-only edit. GCC checks a changed signature during import. Clang accepts syntax checking with the mapped leaf and cannot link the old facade object against the changed leaf. GCC mode exposes ordinary named dependencies of a header unit, and spec and Clang modes keep those names hidden. For re-exported arithmetic storage, spec uses one hidden backing definition and each peer mode uses separate local objects. Cold and resident builds relink the spec provider after an initializer edit with the old consumers. Verify persisted re-exports and header imports under #3874, #2898 and #2904. |
| 8 | `module.import-1` in #2857 and `daemon.module_import_sets` on #2892 | The draft requires rejection of an implementation-partition re-export. Pinned Clang reaches the annotated error and pinned GCC produces the primary interface. Both peers compile, link and run the separate interface-partition control. Native ordered runs still need partition loading to reach that control. |
| 9 | `unit.named_module_interface`, `daemon.module_interface_loader`, ordered `module.import-2` | The ordered native harness produces the primary artifact before checking the marked explicit self-import in the implementation unit. Cold and resident native runs and both pinned peers reach the required diagnostic. The ordinary implicit dependency remains available to its implementation unit. |
| 10 | `daemon.module_dependency_cycle` in #3851, `daemon.project_module_graph`, `module.import-3` on #3319, `daemon.project_module_providers` on #2937 | Landed native driver syntax checks cover each named-primary cycle edge and verify that the cycle verdict disappears cold and resident after removing one edge. Read-only project inspection checks changes to the resolved cycle graph. Both pinned dependency scanners report all three named cycle edges and both peers compile after removing the closing edge. The ordered pinned example is pending in #3319. Partition and mixed header-unit cycles remain in #2874. |

### [module.global.frag]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | #2844 phase-four tests | Test declarations attached to the global module without leaks into the interface. |
| 2 | `module.global.frag-2`, #2854 | Test direct and transitive declaration reachability, including default arguments, dependent calls and the effects of deduction guides. |
| 3 | `module.global.frag-2`, #2854 | Test discarding from later units and ADL. |
| 4 | `module.global.frag-1` | Test guaranteed dependencies, avoiding observations of unspecified reachability. |
| 5 | `module.global.frag-2`, #2854 | Test template-dependent calls in the implementation unit and preserve peer diagnostic source location. |

### [module.private.frag]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `daemon.module_private_fragment` on #2895, `module.private.frag-1` | Focused controls check an accepted single-unit private fragment and reject a fragment in a partition, an implementation unit or a nested context. The additional-unit constraint is ill-formed with no diagnostic required. |
| 2 | `daemon.module_private_fragment` on #2895 | The private definitions of previously exported functions and variables link, while private names and ordinary dependencies stay out of importer lookup. Cold and resident tests cover a private-body edit. Native and Clang objects interoperate in both directions on Linux x86-64. The pinned example needs class declarations in #2893 and reachability in #2894. |
| 3 | `daemon.module_private_fragment` on #2895 | Spec rejects missing inline function and variable definitions and checks redeclarations on either side of the boundary. The compatibility catalog records GCC's unsupported fragment and Clang's omissions in the measured definition-domain cases. |

### [module.context]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | #2854 combined [module.context] example | Targeted ADL versus semantic reachability by program point. |
| 2 | #2894 defaulted-comparison probe | Both pinned peers run an exported defaulted comparison whose field uses a dependency from an ordinary, non-re-exported import. They reject written lookup of that dependency in the importer. Native named-module coverage remains. |
| 3 | #2894 nested-specialization probe | Both pinned peers find the later declaration when a nested specialization performs dependent lookup. Both also accept the direct-template control and reject a call that spells the function in the importer. Verify the pinned instantiation points independently of those peer results. |
| 4 | #2894 defaulted-comparison probe | The implicit comparison in the peer case instantiates a field's hidden friend, which makes the dependent call. Verify the context contribution in native cold and resident builds. |
| 5 | #319 | Test ordinary point of instantiation with positive and negative lookup. |
| 6 | #3091 pinned GCC probes | Test points inherited from constant evaluation when instantiating a construct. Native coverage depends on #324. The pinned Clang probe depends on reflection availability. |
| 7 | #319 | Test current point in a non-instantiation context. |
| 8 | #3091 pinned GCC probes | Test excluded points with portable negative controls. Native coverage depends on #324. |
| 9 | `module.context-1`, #2854 | Require f(0). Document the optional reachability used by g(0) and the peers. |

### [module.reach]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `module.reach-2`, #2894 pinned peer probes | Native and both peers use a complete class through a function signature after an ordinary transitive import and reject written lookup of the class. Cold and resident native results agree after a layout change and reversion. The staged #2896 fixture checks that a directly imported definition in an implementation partition completes the class independently of import order, and that importing only its forward partition leaves the type incomplete. |
| 2 | `module.reach-2`, #319 | The staged #2896 loader uses the necessarily reachable units in spec and Clang modes for the partition control. GCC mode includes the same module’s optional implementation-partition definition. The measured GCC order-dependent lookup remains a separate compatibility gap. |
| 3 | `module.reach-1`, #319 | Test same-unit order, discarded declarations, other reachable units and private fragment exclusion. |
| 4 | `module.reach-3`, #319 | Test at least one instantiation context point and independent ordinary name visibility. |
| 5 | `module.reach-2`, `daemon.module_opaque_classes` on #2893, #2894 pinned peer probes | Native and the pinned peers agree that an ordinary implementation unit can define the previously declared class and that an outside importer can use opaque handles but cannot take the class size. Native cold and resident results agree across implementation layout edits. Native and both peers also accept completion from the primary interface. The tested data-only class supports construction, assignment and by-value return. Plain implementation-partition definitions and reachable redefinition diagnostics pass the staged #2896 tests. Default arguments, initializers and definitions with further semantic dependencies remain in #2894. |
| 6 | `module.reach-3`, #2894 pinned peer probes | Native and both peers use the complete type through an exported alias and reject lookup of the underlying name. The staged branch removes the native expected failure for the ordered case after cold and resident verification. |

### [cpp.pre]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | existing preprocessor suite | Test the header-unit macro capability from [cpp.import]. |
| 2 | `cpp.pre-1` remains skipped in the ordered harness, `unit.pp` passed on #3056 | The native phase-four test checks the exact directive-token markings with prepared header units. The pinned peers can preprocess the file. Only Clang exposes the markings in its text output. |
| 3 | `cpp.pre-2` | Test invalid preprocessing file under the pinned wording and non-directive named tokens. |
| 4 | existing preprocessor suite | Audit the shared preprocessing behavior for embed parameter names if it changes. |
| 5 | #2844 global fragment text modes | Test both text lines and pp-import in the global fragment before expansion. |
| 6 | existing conditional preprocessing, #2844 module scanner | Test skipped malformed and inactive directives while preserving phase-four classification. |
| 7 | existing preprocessor suite | Test module/import directive whitespace rules and note open CWG 2002. |
| 8 | `cpp.pre-3`, `cpp.module-1` | Test ordinary directive macro rules and explicit exceptions. |

### [cpp.module]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `cpp.module-1` through -5 | Test names, partition dots, attributes, line continuation and no expansion of names. |
| 2 | `cpp.module-1` through -5 | Test marked module/export keyword tokens and surviving line. |
| 3 | `cpp.module-1` through -5 | Keep compiled peer comparisons synchronized with pinned defects and outcomes. |

### [cpp.import]

| Paragraph | Evidence or tracking issue | Coverage to verify |
| --- | --- | --- |
| 1 | `unit.pp` in #2887, header isolation peer witness in #320, import-control-line probe in #3912 | Landed tests cover independent macro introduction. The peer witness checks quoted and angle header imports after expansion and named imports without macro introduction. Native spec and GCC modes observe the directive's terminating newline. The staged #3912 change matches the pinned Clang suffix rescan in the cold and resident edit tests. |
| 2 | `unit.pp` and `daemon.module_import_inclusion` in #3876, #3151 spelling and artifact probe | Check nested named and header-unit imports from textual inclusion. Spec diagnoses both in the named module group. GCC mode diagnoses them during compilation and prints them during preprocessing. Clang mode permits the included directives. Pinned GCC also rejects an include that it translates in the named module group, with a separate include-translation diagnostic. Pinned Clang keeps the observed includes textual. Native configured translation remains in #3151. |
| 3 | `unit.pp` in #2887, #3945 and #3949 | Marked import tokens and reconstructed header names are tested. Spec drops boundary whitespace, GCC keeps a leading space, and Clang keeps both boundary spaces. For a whitespace-only angle operand pinned GCC emits an empty quoted import and `__has_include` can find a one-space filename. Pinned Clang selects that filename for both. When a single macro supplies the angle delimiters and substitutes its own argument, spec and Clang introduce the header macros. GCC retains the ordinary angle tokens. Complete operands, quoted operands, pasted names and textual includes pass as controls. The fixtures compare cold and resident operand edits. Additional forwarding shapes remain in #3945. |
| 4 | `unit.pp` in #2887, header isolation peer witness in #320 | Landed tests cover introduced macro definitions, nested undefinition, reimport without reactivation, and importer versus command-line state. The complete directive keyword exclusion and definition-identity matrix remains in #320. |
| 5 | `unit.pp` in #2887, header isolation peer witness in #320 | Landed tests cover definition and undefinition order across independent imports, including repeated imports. Extend the same-spelling importer-local definition cases. |
| 6 | `unit.pp` in #2887 and #3992, `cpp.import-1` on #2882 | Conflicting active definitions can exist without use. Spec and GCC diagnose spelled parameter and replacement differences. Clang compares replacement tokens by spelling or parameter position at expansion and warns on any disagreeing pair. The fixture covers standard variadic parameters, pasting, stringizing, three competing definitions and a header edit and restoration in a resident session. Written redefinitions still compare parameter spellings. Further import orders remain tracked in #320. |
| 7 | [Ordered `cpp.import-1`](cpp/cpp.import-1.pp.cpp), #2882 | Spec and GCC 16.2 diagnose the redefinition in b and conflicting Z in e. Clang 23.1.6 diagnoses the redefinition and expands Z to a with the listed A and D PCMs. Native Clang mode follows introduction order and expands Z to c with a warning. Native cold and resident runs and both pinned peers expand Y in f and leave Y unexpanded in its importer. The later non-inline definition restriction is covered under [module.import]/6. |

## Cross-clause coverage

| Requirements | Coverage to verify |
| --- | --- |
| [dcl.link], [module.unit]/7 | `daemon.module_function_linkage_edits` on #3954 compares object symbols after independent and resident language-linkage edits. A function named inside a C linkage block uses its C symbol in all three modes. GCC and Clang mode still treat the corresponding C and C++ function types alike. The check covers named and textual units, a repeated build, and restoring the original linkage. |
| [basic.lookup], [temp.point], [temp.dep.candidate] | The eight-unit `temp.dep.candidate-4` harness in #3100 distinguishes declarations from a textual global-fragment header and a header unit. Pinned Clang accepts the textual-header consumer. The isolated header-unit consumer on #3086 needs a direct header import to compile with Clang. Pinned GCC reaches the required textual-header rejection, then also rejects the header-unit consumer. Verify native reachability against the pinned expectation on #3086, #2894 and #320. |
| [basic.link]/13–19 | #3372 covers TU-local exposure in interfaces and partitions, cross-unit references and the header-unit exception. Pinned GCC rejects provider emission for inline calls to a TU-local function, a deduced TU-local return type, a constexpr pointer to a TU-local function and an inline call in an implementation partition. Pinned Clang emits all four BMIs with exposure warnings. Both peers accept the non-inline body control. Native spec emits objects silently for the inline call, constexpr pointer and partition. Its deduced-return case stops at class support (#2893). The Clang private-fragment control passes, while pinned GCC and native spec report their unsupported private fragments (#2895). Check spec diagnostics and cold and resident agreement after linkage edits. [Provider probes](https://github.com/yrashk/ycxx/issues/3372#issuecomment-7520441934) |
| [basic.link]/14–17 | #3372 compares an evaluated pointer or reference to a TU-local entity, a helper-returned address and a conditional that selects null. GCC rejects the exposure at emission. Clang warns on some written references and accepts the resulting interfaces. The native fixture reproduces the missing diagnostic on the preceding compiler. Candidate verification is pending. [Peer probes](https://github.com/yrashk/ycxx/issues/3372#issuecomment-7661736327) |
| [basic.link], [basic.def.odr], [dcl.link], Itanium C++ ABI | #2898 verified source header-storage symbol ownership on Linux x86-64, Linux arm64 and Darwin arm64, and tested mixed Linux x86-64 objects with both pinned peers in their compatibility modes. The staged #2893 checks cover class attachment, ambiguity and module prefix substitutions for three target triples. All twelve Linux x86-64 mixed opaque-class links with the pinned peers ran, across three native modes and both link directions. Clang rejects an inferred type when both same-spelling module classes are imported. That compatibility gap remains in #2894. Another twelve Linux x86-64 mixed links verify a plain complete class returned by value through a bridge that ordinarily imports its definition. #2896 adds 24 mixed Linux x86-64 links across two partition import orders, checking the class-parameter symbol on all three target triples. Extend entity matching and module ownership coverage to persisted artifacts and textual includes. Preserve the no-diagnostic-required treatment of the applicable ODR examples. |
| [basic.start.dynamic] | `daemon.module_initialization` in #2897 checks dependency order, repeated paths, equivalent cold and resident behavior after a provider edit, and separate object links. #2937 covers a named initializer reached through direct and nested header units, including the observed Clang link-order difference. Both paths have mixed-object Linux x86-64 coverage with the pinned peers. Persistent interface tests remain. Module tests for thread storage depend on #292. |
| [basic.start.dynamic]/2–3 | The #2897 compiled dependency diamond verifies that the shared leaf and each sibling run once and that both siblings finish before the consumer. GCC 16.2 prefers reverse written sibling order. Clang 23.1.6 prefers written order on x86-64 and AArch64. Spec permits either for indeterminately sequenced siblings. Native object generation with both an ordinary dependency and local dynamic initialization remains open. [Peer and native baseline](https://github.com/yrashk/ycxx/issues/2897#issuecomment-7661870472) |
| [std.modules]/1–3, /6 | Pinned GCC and Clang compile and run separate Linux x86-64 `std` and `std.compat` consumers against the pinned libycxx. The checks exercise `std::vector<int>`, `std::strlen`, `::strlen` through `std.compat`, and the absence of `EOF` after either import. The #2844 base alone still rejects the full providers in all three native modes. #2899 tracks the independently verified prerequisites, export projection and full native interface builds. [Provider and consumer probes](https://github.com/yrashk/ycxx/issues/2899#issuecomment-7520470890) |
| [std.modules]/4–5 | Check one entity across a textual include, a header unit and a library module, including both include and import orders. Both pinned peers accept the `<cstring>` and `std.compat` function identity control. The `<vector>` combination succeeds with a preceding include on pinned Clang, and the broader mixed inputs encounter peer failures documented in #2899. |
| Native BMI production and loading | `daemon.module_interface_producer` and `daemon.module_interface_loader` on #2878 check deterministic producer bytes after body edits, separate-invocation import with the source removed, artifact path changes and replacement, deletion, restoration, corrupt input, target and mode checks, dependency files and macro independence. Native cold and resident runs agree in all three modes. All twelve Linux x86-64 mixed-object links and runs with pinned GCC and Clang pass for ordinary functions, including a literal operator. Linux AArch64 native builds and six mixed Clang builds run under QEMU. The consumer's provider references agree across Linux x86-64, Linux AArch64 and Darwin arm64 object files. AArch64 Clang inputs use the freestanding ELF metadata flags tracked in #489. The #2903 pairing tests check known object pairs, including a stale return type with the same mangling, selected archive members and compatible body and declaration-order edits. The #3946 ordered harness self-test builds a native primary interface and passes the artifact to a separate importer before linking its object. #3874 verifies the ordinary compiled dependency subset, including direct and transitive mapping replacement. Compiled re-exports and broader declaration projection remain. |
| Configured project module artifacts | `daemon.project_module_artifacts` in #3821 checks explicit disk and generated artifacts, a separately supplied provider object, and source-free consumers. It compares cold and resident replacement, removal and restoration in all three native modes. CI passed on Linux x86-64, Linux AArch64 and macOS Arm64 on the verified merged tree. [Exact integration](https://github.com/yrashk/ycxx/actions/runs/49015330302) |

## Core language issue checks

The [pinned CWG list](cwg-issues.tsv) identifies resolved issues and their
subclauses. The module audit needs tests for export and attachment changes
(2443, 2491, 2597, 2921, 2990 and 3090), unnamed declarations and reachability
in the global fragment (2783), and preprocessing and header import changes
(2667, 2732, 2927, 2947, 3074, 3075 and 3077).

- CWG 2588 and 3171 affect linkage and ownership in #2896. Check the linkage
  of a friend definition in an exported class, the effect of a reachable
  prior declaration, and the attachment requirement for cross-unit entity
  matching under [basic.link]/8. Keep the C language linkage rule and the
  status of CWG 3220 in view when testing corresponding declarations.
- CWG 2990 reverses the CWG 2921 exception for exporting redeclarations with
  an explicit linkage specification. Both pinned peers accept the reduced
  `extern "C++"` case in #3437. Spec mode follows [module.interface]/6 at the pin.
- CWG 2541 is NAD at the pin and supplies no defect resolution. CWG 2480 and
  2988 are unresolved. The qualified-enumerator reachability and dependent-lambda
  concept results are in [#2864](https://github.com/yrashk/ycxx/issues/2864#issuecomment-7504311130).
- CWG 3126 makes a header name a token in phase 7. Check that the reconstructed
  header name reaches the phase-7 import grammar in #2898.
- CWG 2684 affects deferred dynamic initialization of non-block thread-local
  variables. The general thread-storage implementation is tracked in #292.

At the pin, 2002, 2607, 2727, 2971, 3147, 3185, 3220 and 3222 are unresolved. Use the
pinned wording for their cases and record peer differences separately. For
rules where the draft leaves a choice to the implementation, record the chosen
behavior and pair it with a test of the portable guarantee.

## Implementation choices and diagnostic requirements

- [module.import]/5 leaves the set of importable headers implementation-defined
  and requires it to include the importable C++ library headers. Repeated
  imports of the same header in one translation unit share a header unit.
  Cross-unit sharing is unspecified. #2898 records the narrower native storage
  policy and the peer observations. #2899 tracks the pinned library coverage.
- [cpp.include]/10 leaves translation of an importable include to an import
  implementation-defined. Native unconfigured includes remain textual. The
  #3151 probe verifies GCC's spelling-sensitive selection and reuse of a
  compiled macro value after source edits until the BMI is rebuilt. Clang
  keeps the observed includes textual with a loaded PCM. #3086 compares the
  header-unit and textual-include paths in an ordered example.
  [Probe results](https://github.com/yrashk/ycxx/issues/3151#issuecomment-7662096719)
- [module.global.frag]/2 leaves several declaration-reachability substitutions
  unspecified. [module.reach]/2 permits additional units on which the program
  point has an interface dependency to be reachable. #2854 and #2894 track
  witnesses for the required dependencies and the observed peer choices.
- [module.unit]/1–3 and [module.private.frag]/1 include ill-formed cases with
  no diagnostic required. The inventory separates those cases from required
  diagnostics for module tokens, import cycles, and private-fragment placement.
