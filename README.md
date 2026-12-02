# ycxx

**An independent, resident C++26 compiler.** [ycxx.org](https://ycxx.org) · its standard library: [libycxx.org](https://libycxx.org)

ycxx is being built to compile C++26 from source to linked executables by itself: preprocessor,
front end, constant evaluator, code generator, object writer and linker. It is designed not to
run once per translation unit and exit, but to stay resident, hold the whole program's analysis
in memory, and, when a file changes (reported by a file-system watcher, an editor or a build
tool), recompute only what that change can affect.

## Watch mode demo

Vim edits trigger live rebuilds in ycxx's interactive trace. The demo follows a function through
L1 IR, lowered L2 IR, and codegen byte and relocation counts. A source error shows its file,
line and column. After recovery, objdump shows the emitted x86-64 instructions and the Linux
executable passes its self-check.

![Vim and ycxx watch mode showing a live error and recovery, L1 and L2 IR, and x86-64 instructions](docs/media/ycxx-watch-ir-codegen.gif)

[View the GIF at full size](docs/media/ycxx-watch-ir-codegen.gif)

## Status

**Pre-0.1** (as of 2026-12-01). ycxx compiles a substantial subset of C++ (C-like code, classes,
templates and constant evaluation) on macOS arm64, from source to a signed, running executable,
with no external compiler, assembler or linker. It also builds static executables from a
freestanding C++ subset for x86-64 Linux. On macOS arm64, `<iostream>` hello
(`std::cout << "hello " << 42 << '\n'`) compiles, links with libycxx and runs, an output stream
tests as bool (`if (std::cout << x)`), and `std::cin >> x` reads an `int`. Most of the standard
library is still out of reach, and on Linux `<iostream>` does not build yet
([#1905](https://github.com/yrashk/ycxx/issues/1905)); the gaps are mapped in
[#776](https://github.com/yrashk/ycxx/issues/776). The plan is in
[DECISIONS.md](DECISIONS.md), the details of the code in [STATUS.md](STATUS.md), and the work in
[GitHub issues](https://github.com/yrashk/ycxx/issues) and the
[roadmap](https://github.com/yrashk/ycxx/issues/12).

The [C++26 feature map](https://github.com/yrashk/ycxx/issues/282) lists every language feature
with its status on `main`, ranked by how much real code uses it. Its map, below, sizes each
feature by that use and colors it from missing (red) to done (blue); click it for the table.

<p align="center">
<a href="https://github.com/yrashk/ycxx/issues/282">
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-dark.svg">
  <img width="640" alt="The C++26 feature map: every feature sized by its use in real code and colored by how complete it is in ycxx" src="https://raw.githubusercontent.com/yrashk/ycxx/feature-map-assets/feature-map-light.svg">
</picture>
</a>
</p>

### What you can do today

**Select a compatibility mode.** Pass `ycxx cxx -fcompat=spec|gcc|clang` when compiling a
translation unit, or put the flag in its `compile_commands.json` entry for editor checks.
The default `spec` mode follows the pinned C++26 draft and published ABI. Documented extensions
remain available in each mode for system and libycxx headers. The `gcc` and `clang` modes
select the implemented GCC 16 and upstream Clang 23 behaviors. Use consistent modes
when exchanging objects that depend on these ABI differences. The
[compatibility table](docs/compatibility.toml) tracks support for each divergence by mode.

**Try C++29 pattern matching.** `-fproposal=p2688r6` accepts
[P2688R6](https://wg21.link/p2688r6)'s `match` selections, `match(x, case P)` tests and
`if (case P = x)` conditions. ycxx itself compiles value, declaration, wildcard and
or-patterns, guards and conditions. `ycxx rewrite -fproposal=p2688r6 file.cpp` turns the whole
proposal into C++26 that GCC 16 and Clang 23 build. Use
`-I "$(ycxx rewrite --print-support-dir)"`, and with GCC add `-freflection`. Each original
construct is kept in a comment, and `ycxx rewrite --restore` gives the source back. See the
[design](docs/design/p2688-match.md).

In `ycxx build`, a C++ target takes `compat = "gcc"` (or `"spec"`, `"clang"`) and
`proposals = ["p2688r6"]`. A library's `public_proposals` also applies to its dependents.

**Embed the query engine or compiler.** Build the components as static or shared libraries
with CMake. Choose libycxx or GCC's system libstdc++ for the host build. See the component
APIs and examples in the [embedder guide](docs/EMBEDDING.md).

**Build a small project.** Run `ycxx build app` from the directory with `build.ycxx`.
Use `ycxx show --targets` to list the workspace's declared target names and rule
kinds before a build. Add `--format=html` for a catalog with links to their
declarations in the manifest.
Use `ycxx show app --format=html` to follow resolved library and named
artifact dependencies back to their declarations. Add `--against before.json`
to compare dependency counts with a saved JSON plan.
The resident engine builds executable targets from C++ source groups and declared external
generators. The executable goes in `.ycxx/out/app`. Use `--trace-engine=interactive`
or `--trace-engine=json` to inspect the tool steps and native compiler queries.
Use `ycxx build app --watch` to rebuild after workspace edits.
Use `ycxx build app --target=arm64-apple-darwin` or
`--target=x86_64-pc-linux-gnu` for a separate native output under
`.ycxx/targets/<triple>/out/app`. Pass the same option to `ycxx show app` to
inspect that variant.
Generators and witnesses can use `target_triple()` and `host_triple()` in
`args` or `environment` to pass canonical triples to the tool.
A generator can take the executable output of a `cpp.host_executable` rule
as an input. ycxx builds the tool for the host even when the app targets
another platform. [Native host tool example](examples/project-build/native-host-tool/README.md)
Host tools and target apps can share disk-backed C++ libraries through `deps`.
[Shared library diamond example](examples/project-build/host-cxx-libraries/README.md)
Host executables can declare `generated_headers` from ordinary generators
that run before the host compile. They can also put an artifact from such a
generator in `sources`, alongside disk paths and globs.
[Generated host header example](examples/project-build/host-generated-headers/README.md) ·
[Generated host source example](examples/project-build/host-generated-sources/README.md)
Libraries linked into a host tool can also declare generated headers. A
shared library can use the same declaration in a native scanner and a
foreign app. [Generated host library header example](examples/project-build/host-library-generated-headers/README.md)
Host-linked libraries can also mix disk sources and generated C++ artifacts.
[Generated host library source example](examples/project-build/host-library-generated-sources/README.md)
A typed witness can select the native artifact directly with
`tool = input("name")` or use an executable generated from it.
[Native host witness](examples/project-build/native-host-witness/README.md) ·
[Host producer chain](examples/project-build/host-producer-witness/README.md)
Rule packages can read generated inventories from the same host tool chains
through `plan_inputs`. [Host planning input example](examples/project-build/host-planning-inputs/README.md)
The build trace and resolved plan show named C++ module imports, their
project providers, ambiguity, and cycles for the selected target.
Run `ycxx show app --format=html > plan.html` and find **Module graph** in the
report to follow links from imports to their provider declarations.
Use `ycxx show app --format=json` to read these dependencies and their physical
source locations as a structured `module_graph`. Run
`ycxx show app --against before.json --format=html > changes.html` to compare
module dependencies with a saved JSON plan and follow links into the current
graph. Named-module compilation and BMI support are tracked in
[#319](https://github.com/yrashk/ycxx/issues/319).
The bundled C++ rule package builds from source. A workspace can replace its C++ rules with
`use plugin("tools/custom/rules") as cpp`.
`ycxx show app` describes the resolved plan and how each input was selected. Its JSON snapshots
can be compared with the checkout and rendered as a standalone HTML report.
In the HTML report, **Target dependencies** lets you follow producers and
open their use sites in `build.ycxx`.
The **Graph** view lets you expand a target's dependencies and dependents
and inspect each connection's declaration in the same standalone report.
In an incomplete plan, you can also explore resolved components that are
disconnected from the selected target.
`ycxx build app --probe-toolchain` measures the selected rule compilers. Inspect the
observations with `ycxx show app`.
The native leaf example pins `cxx("ycxx")` and measures native shared-library linking
and loading. [Native leaf rule example](examples/project-build/native-leaf-rule/README.md)
Import `builtin:capabilities` to project selected observations into a generated
C++ header with `constexpr` values.
A source-built rule package can run its own witness and export a support
state or a structured fact to a consumer using `value("target", "field")`.
The plan's **Value bindings** section links each resolved binding to its
use in `build.ycxx`. In a saved plan comparison, **Value binding changes**
shows which bindings were added or removed.
The shader examples publish bundles through `runtime_assets`. Each successful
build switches the target's runtime asset set together and removes obsolete
owned names. The shader bundle plans its modules from a generated inventory
using a named `plan_inputs` binding. The reflection
example uses a compiled shader's uniform buffers and fixed-size sampler arrays
to generate `constexpr` C++ bindings. Shader edits with the same layout reuse
the native executable.
Libraries can pass ordered generated static archives through their dependencies.
The native link reuses equal archive bytes. A source-built example rule wraps
a Make-based C library as one build action and links its archive into the app.
Native host tools can link ordered generated archives through `link_inputs`
and inherit `public_link_inputs` from libraries, including when the selected
app targets another platform. A shared library can choose explicit
`host` and `target` archives, generated headers, or generated sources
at the same position.
Generators and witnesses can track helper executables by path and run
generated executables selected as named artifact inputs.
[Runnable build examples](examples/project-build) · [Build design](docs/design/build.md) · [#1251](https://github.com/yrashk/ycxx/issues/1251)

Ordinary function pointers and references preserve concrete `noexcept` type identity.
A nonthrowing function can be used where the corresponding potentially throwing type is expected.
The unary `noexcept` operator checks whether calls and constructions can throw.
Member function template specializations preserve bare `noexcept` in their function types.
[#729](https://github.com/yrashk/ycxx/issues/729)
Ordinary constructor declarations and definitions check that their concrete exception specifications agree.
Function templates, member function templates and members of class templates, constructors
included, substitute a dependent exception specification when it is needed. A function
template's condition can use the nonthrowing construction and assignment traits for arithmetic
types and supported written class move operations.
[#713](https://github.com/yrashk/ycxx/issues/713) [#828](https://github.com/yrashk/ycxx/issues/828) [#1762](https://github.com/yrashk/ycxx/issues/1762) [#218](https://github.com/yrashk/ycxx/issues/218)
A lambda's noexcept-specifier, including one that depends on an enclosing template's
parameters, is part of its call operator's type. [#807](https://github.com/yrashk/ycxx/issues/807)
Constructors and constructor templates, in classes and class templates, can be `explicit` or
`explicit(condition)`. A condition that depends on a constructor template's own parameters is
evaluated after deduction. Constructor templates check their `requires` constraints.
[#715](https://github.com/yrashk/ycxx/issues/715) [#1398](https://github.com/yrashk/ycxx/issues/1398)
Mem-initializers can expand packs, as in `value(static_cast<A&&>(args)...)`, `value{args...}`,
and base-class packs such as `Bs(x)...` or `Leaf<Is, Ts>(x)...`, alongside pack expansions in
class template base-specifier lists (`struct Derived : Bases...`).
[#1400](https://github.com/yrashk/ycxx/issues/1400) [#1645](https://github.com/yrashk/ycxx/issues/1645)
[#1267](https://github.com/yrashk/ycxx/issues/1267)

Class templates deduce their arguments from an initializer: `Box b(3)`, `n::pair p(1, 2.0)`,
`auto x = Box{4}` and `new Box(5)`. Deduction uses the constructors, the copy deduction candidate
and the deduction-guides declared at namespace scope, including `explicit` and constrained ones.
A guide's result can take a value-dependent conditional argument, such as
`-> sub<I, S, (sized_range<R> || …) ? kind::sized : kind::unsized>`.
[#316](https://github.com/yrashk/ycxx/issues/316) [#1781](https://github.com/yrashk/ycxx/issues/1781)

Templates can take values of named flat aggregates with public integral fields as constant
arguments. On Linux x86-64, equivalent values share a parameter object across translation
units. A class template's ordinary member alias can use those fields directly or in a
guarded integral argument such as `V.ok ? V.num : 0`. An alias template can
use a namespace-qualified `consteval` call with explicit type arguments to
produce the structural argument, as in `Box<detail::make<T, U>()>`.
[#317](https://github.com/yrashk/ycxx/issues/317)

An explicitly specialized class can name a flat structural argument directly, as in
`template<> struct Pick<Key{1}>`. A later use with an equivalent named constant
selects the same specialization. [#1248](https://github.com/yrashk/ycxx/issues/1248)

Templates can declare `auto`, `decltype(auto)` and `auto...` non-type parameters. Each argument
keeps its own type, so `v<1>` and `v<sizeof(char)>` are different specializations.
Constrained `C auto` and `auto*` or `auto&` parameters are not supported yet.
[#1244](https://github.com/yrashk/ycxx/issues/1244) [#1401](https://github.com/yrashk/ycxx/issues/1401)

Classes and class templates can declare member alias templates, used as `C::M<args>`,
`typename Q::template M<args>` and as template template arguments. They can also declare static
data member templates (`template<class T> static constexpr bool v = …;`), used in the class, as
`C::v<args>` and as `object.v<args>`. They cannot be partially or explicitly specialized yet.
[#340](https://github.com/yrashk/ycxx/issues/340) [#1594](https://github.com/yrashk/ycxx/issues/1594)

A class template's static data members, and its static data member templates, can be defined
outside the class (`template<class T> int X<T>::n = sizeof(T);`). Each specialization that uses
one instantiates the definition, which every unit that uses it defines as a weak symbol, as Clang
and GCC do. A member class's cannot be defined outside the class yet, and a nonconstant initializer
is not supported yet. [#256](https://github.com/yrashk/ycxx/issues/256)
[#1187](https://github.com/yrashk/ycxx/issues/1187) [#368](https://github.com/yrashk/ycxx/issues/368)
A static constexpr or inline array member can take a braced initializer in any class, and its
bound from that initializer, even one that expands a pack:
`static constexpr std::size_t sizes[] = {sizeof(Ts)..., 0};`. A declaration without an
initializer still needs its bound. [#1783](https://github.com/yrashk/ycxx/issues/1783)
[#1773](https://github.com/yrashk/ycxx/issues/1773)

A class template can grant private access to the class passed as a type argument using
`friend Authority;`. Each specialization grants access to its own authority.
[#689](https://github.com/yrashk/ycxx/issues/689)

**Compile and run programs on macOS.** `ycxx cxx a.cpp -o a` (also `-c`, `-fsyntax-only`, `-E`, `-I`,
`-D`, `-std=c++26`, and `-fclass-call-abi=apple` to pass classes as Apple Clang does) builds an executable with ycxx's own front end, IR, AArch64 code generator
and Mach-O linker on arm64 macOS, where `arm64-apple-darwin` is the default target. It also links
object files from Clang or GCC, and static archives (`.a`) made by the system `ar`. Programs
link libycxx's runtime by default, so `<cstdio>` works (`-nostdlib++` leaves it out)
([#842](https://github.com/yrashk/ycxx/issues/842)). Variadic functions can be defined with `<cstdarg>` or `<stdarg.h>` on both
macOS and Linux ([#647](https://github.com/yrashk/ycxx/issues/647)). Errors are reported as
`file:line:col: error: …`.
Errors during replay of a written default member initializer point to the initializer.
[#806](https://github.com/yrashk/ycxx/issues/806)

The arm64 Mach-O linker preserves supported cleanup-free and cleanup-only DWARF frames from input objects.
[Mach-O unwind support #72](https://github.com/yrashk/ycxx/issues/72)
It resolves PC-relative GOT words at nonzero offsets in independently assembled objects.
[#782](https://github.com/yrashk/ycxx/issues/782)

On arm64 macOS, `ycxx cxx -shared -fPIC -nostdlib leaf.cpp -o libleaf.dylib`
builds a signed freestanding dylib with strong function exports. It can be
loaded by a platform executable or the ycxx rule worker. Set its install name
with `-Wl,-install_name,<name>`. [Leaf dylib support](docs/design/darwin-shared-output.md)

Link a native arm64 executable against a leaf dylib with
`ycxx cxx main.cpp staging/libprovider.dylib -o app`. The loader uses the
provider's recorded install name. [Explicit dylib inputs](docs/design/darwin-dylib-input.md)

```sh
tools/build
build/bin/ycxx cxx hello.cpp -o hello && ./hello
```

`tools/build` builds ycxx in Debug. A Release build (`YCXX_BUILD_TYPE=Release
YCXX_BUILD_DIR=build-release tools/build`, [docs/BUILDING.md](docs/BUILDING.md#release-builds))
builds and passes its tests on both hosts, and compiles a 40,000-statement function in 0.4 s
instead of Debug's 5.3 s on an M-series Mac ([#726](https://github.com/yrashk/ycxx/issues/726)).

**Check YCXX Policies.** Opt in with `-fcheck-policies` in a syntax check or a
build. YCXX checks registered resource policies across branches and loops, ends shared borrows
after their last reachable use, and verifies declared effect bounds and usage grades across direct
calls in checked sources and explicit objects. Applications can compose typed C++ declarations
and reflection annotations. The standalone C++20 package provides runtime ownership guards, scoped
capability tokens, effect budgets, and scoped handlers for GCC and Clang builds.
[YCXX Policies package](packages/ycxx-policies/README.md)

Single-expression `auto(x)` and `auto{x}` perform decay-copy of scalars, pointers and classes,
including array and function decay, also with dependent operands in requires-expressions. Non-type template parameters can have enumeration types
([#774](https://github.com/yrashk/ycxx/issues/774)), and defaults that depend on earlier parameters
through concept-ids, variable template-ids and conditionals over them, as in `std::ranges::subrange`
([#1779](https://github.com/yrashk/ycxx/issues/1779)). Function-template bodies can defer supported dependent operands to
instantiation, and a function template whose signature holds a dependent variable-template-id
or its negation compiles to an object ([#773](https://github.com/yrashk/ycxx/issues/773)). C++26
pack indexing selects an element of a pack: a type with `T...[I]`, and a function parameter or a
non-type template argument with `t...[I]`, also in `decltype` and in signatures ([#297](https://github.com/yrashk/ycxx/issues/297)). Concrete constant template arguments can use braced conversions such as
`Tag<auto{7}>` and integer-literal-led parenthesized conversions such as `Tag<auto(7)>`.
[#286](https://github.com/yrashk/ycxx/issues/286)

A template argument is a type-id only when it parses as one. Functional casts such as `B<U(3)>`
(with a typedef-name `U`), `B<ns::I(4)>`, `B<typename T::type{4}>`, `B<bool(&g)>` and `B<int((n))>`
are constant expressions, while `F<int(int)>`, `F<U (&)[3]>` and `F<typename T::type(T)>` stay
types. [#1190](https://github.com/yrashk/ycxx/issues/1190) · [#810](https://github.com/yrashk/ycxx/issues/810)

A class template's base can use a braced conversion in a template argument, including
`Base<int{4}>` and `Base<typename T::type{4}>`.
[#1454](https://github.com/yrashk/ycxx/issues/1454)

Fixed reference and single-pointer arguments can deduce through a unique most-derived
base that matches a named class-template parameter.
[#1144](https://github.com/yrashk/ycxx/issues/1144)

Functional conversions can construct namespace-qualified class-template specializations with
parentheses or braces, including through namespace aliases. [#697](https://github.com/yrashk/ycxx/issues/697)

Class templates at namespace scope can delete their copy assignment on its first in-class
declaration, including with an lvalue or rvalue ref-qualifier. Specializations retain the deleted
overload. [#709](https://github.com/yrashk/ycxx/issues/709) · [#311](https://github.com/yrashk/ycxx/issues/311)

Member functions and member templates of class templates can carry `&` and `&&` ref-qualifiers,
as in `T base() &&` next to `const T& base() const&`. Calls choose the overload by the object's
value category, and members defined outside the class keep their qualifier.
[#311](https://github.com/yrashk/ycxx/issues/311)

A binary operator chooses among the left operand's member operators and the non-member ones
together, so a better non-member wins over a viable member, as in `std::cout << "hello "`.
[#1851](https://github.com/yrashk/ycxx/issues/1851)

In a class template, and in a member defined outside it, a member of a nondependent base hides a
template parameter of the same name. [#800](https://github.com/yrashk/ycxx/issues/800) An
unqualified name of such a member, as in `load()` or `ex = 1`, uses the current object.
[#1793](https://github.com/yrashk/ycxx/issues/1793)

Inside a class template, its own name with template arguments names that specialization, as in
the converting constructor `template <class U> A(const A<U>&)`, in parameter and return types and
in `A<U>::member`. [#1567](https://github.com/yrashk/ycxx/issues/1567)

C++26 reflection annotations on class heads and ordinary function declarations accept
constant payloads and retain their types for compiler consumers.
[#662](https://github.com/yrashk/ycxx/issues/662)

Constant evaluation can dispatch immediate virtual functions on supported completed
local objects. Base reference calls select the final overrider and keep the statically
selected default arguments. Qualification calls the named implementation.
[#1097](https://github.com/yrashk/ycxx/issues/1097)

**Preprocess binary resources.** Both targets support `#embed` and `__has_embed` with the standard
parameters. [#125](https://github.com/yrashk/ycxx/issues/125)

**Compile for x86-64 Linux.** A ycxx build for x86-64 Linux defaults to `x86_64-pc-linux-gnu`
and uses the System V AMD64 backend. `--target` overrides either host default. A build with no
supported host default requires an explicit target. Use `-c` to write an ELF object or
`-nostdlib` to link C++ sources, ycxx-generated `.o` files, or a mixture into a static executable.
The startup runs namespace-scope
initializers, then calls `int main()` or `int main(int, char**)` and passes its return value to Linux
as the exit status. A program without such initializers can supply its own `_start`. Given
`example.cpp` containing
`int main() { return 0; }`, run the following on x86-64 Linux.

```sh
build/bin/ycxx cxx -c example.cpp
build/bin/ycxx cxx -nostdlib example.o -o example
./example
```

Without `-nostdlib`, a ycxx built on x86-64 Linux links a hosted executable against glibc and
libycxx's runtime, so `build/bin/ycxx cxx example.cpp -o example` works there too. The C
library, `new`, guarded statics and exceptions work at run time. The standard library
headers do not compile on Linux yet. [#1905](https://github.com/yrashk/ycxx/issues/1905)
[#390](https://github.com/yrashk/ycxx/issues/390)

`-ffreestanding` defines `__STDC_HOSTED__` as `0` for runtime and library builds. Objects may omit
an entry point. On x86-64 Linux, `-nostdlib` selects the existing executable startup convention
described above. [#973](https://github.com/yrashk/ycxx/issues/973)

With the pinned libycxx headers, ordinary `std::source_location::current()` calls on
Linux x86-64 capture the presumed filename, line, byte column and enclosing function.
The recorded location remains available after the call returns.
[#327](https://github.com/yrashk/ycxx/issues/327)

`-fno-exceptions` diagnoses active `throw` and block `try` constructs. Native objects retain
ordinary destruction and eligible plain unwind frames. [#980](https://github.com/yrashk/ycxx/issues/980)

`-fno-rtti` disables `typeid` and RTTI-dependent casts. Owned Itanium vtables keep virtual dispatch
and use a zero typeinfo word. `-frtti` restores the default mode, and the last RTTI flag takes
effect. [#982](https://github.com/yrashk/ycxx/issues/982)

Fixed-prototype calls (free and member functions, lambdas, function templates and calls
through pointers) support passing and returning records trivial for calls by value under the
System V AMD64 classification: integral, enum, pointer, reference, `float` and `double` members,
through bases, member classes, arrays and unions, in GPRs and XMM registers. Trivially
copyable records over 16 bytes pass on the stack and return through memory. Fixed direct calls
also support naturally laid out one-byte empty classes as parameters and results, including
captureless closure results. Supported classes that are not trivial for calls pass through
memory, as on macOS. Records holding `long double` or bit-fields are not supported yet.
[Linux integer aggregate ABI](docs/design/linux-integer-aggregates.md)

Static x86-64 Linux executables resolve `R_X86_64_GOTPCREL` through GOT slots. A slot for an
unresolved weak symbol contains zero. [#979](https://github.com/yrashk/ycxx/issues/979)

For mixed Linux objects, the pinned libycxx `<cstddef>` byte operator uses the same Itanium
linkage name in ycxx, GCC and Clang. [#64](https://github.com/yrashk/ycxx/issues/64)
Static links of explicit x86-64 ELF objects keep the first COMDAT group for each signature, including
its code, data and relocations. [#422](https://github.com/yrashk/ycxx/issues/422)

On Linux x86-64, statement-position `asm("int3");` and `asm volatile("int3");` emit
a breakpoint that can resume at the next instruction.
[#950](https://github.com/yrashk/ycxx/issues/950)

On x86-64 Linux and arm64 macOS, GNU `asm volatile("" ::: "memory");` and the
form without `volatile` give a compiler memory barrier that emits no instruction.
[#1121](https://github.com/yrashk/ycxx/issues/1121) Input operands before the clobber, as in
`asm volatile("" : : "r"(p) : "memory");`, are evaluated first, so `<cstring>` compiles.
[#1890](https://github.com/yrashk/ycxx/issues/1890)

**Package Linux objects into a static library.** `ycxx archive -o libexample.a example.o`
creates or replaces a deterministic indexed GNU archive from supported x86-64 ELF objects.
Static links accept these archives and compatible archives from system `ar`. Place an archive
after the inputs that reference its members, and include at least one source or ordinary object.
Resident links reread explicit archives on each request.
[#389](https://github.com/yrashk/ycxx/issues/389), [#388](https://github.com/yrashk/ycxx/issues/388),
[#951](https://github.com/yrashk/ycxx/issues/951)

Static x86-64 ELF links accept supported objects and selected archive members with GNU IBT and
SHSTK properties when the inputs have no such feature in common.
[#1367](https://github.com/yrashk/ycxx/issues/1367)

For x86-64 Linux, `-fPIC` selects explicit position-independent object mode and defines
`__PIC__` and `__pic__` as `2`, and `-fpic` defines them as `1`. arm64 Darwin code is always
position independent: both are always `2`, and the PIC options change nothing, as with Clang.
The last of `-fpic`, `-fPIC` and `-fno-pic` wins.
[#983](https://github.com/yrashk/ycxx/issues/983), [#1089](https://github.com/yrashk/ycxx/issues/1089)

An explicit dynamic link uses ycxx's startup and the target loader. Supply the absolute target
interpreter path and explicit, self-contained shared objects with GNU or SysV hash tables and
slash-free SONAMEs. The executable can directly call their exported, unversioned functions. The
loader must be able to find each SONAME when the executable runs. [#390](https://github.com/yrashk/ycxx/issues/390)

```sh
build/bin/ycxx cxx --target=x86_64-pc-linux-gnu -nostdlib --dynamic-linker="$target_loader" \
  example.cpp "$target_library" -o example
```

On x86-64 Linux, `-shared` emits a loadable leaf shared library from position-independent C++
or supported ELF object inputs. Its strong, default-visible function definitions are available
to `dlopen` callers and to native and system linkers. The SONAME defaults to the output basename.
Use `-Wl,-soname,NAME` to specify a different one. [#391](https://github.com/yrashk/ycxx/issues/391)

```sh
build/bin/ycxx cxx --target=x86_64-pc-linux-gnu -shared -fPIC -nostdlib provider.cpp -o libprovider.so
```

Linux objects pass and return `bool`, 8-, 16-, 32- and 64-bit integers and enums, pointers and
references. Direct and function-pointer variadic calls accept promoted integer and pointer
arguments. Ordinary free variadic definitions with scalar INTEGER and SSE signatures support
`<cstdarg>`, including `va_arg(ap, double)`. A System V `va_list` can be passed between ycxx
and separately compiled code.
Use the host linker to link these objects with libc.
[#417](https://github.com/yrashk/ycxx/issues/417), [#412](https://github.com/yrashk/ycxx/issues/412),
[#399](https://github.com/yrashk/ycxx/issues/399), [#196](https://github.com/yrashk/ycxx/issues/196)

Fixed-prototype definitions and direct calls on x86-64 Linux also move `float` and `double`
arguments and results, directly and through function pointers. Variadic calls support the same
scalar floating values and promote an unnamed `float` to `double`. Direct call result types can
be deduced from `auto` or `decltype(auto)`. Runtime addition, subtraction, multiplication,
division and unary negation work for `float` and `double` at their evaluation width. Both types
support the six comparisons, conversion to `bool`, conversions to and from every integer type,
`double` to `float`, and `__builtin_fabs`. [#643](https://github.com/yrashk/ycxx/issues/643)
x87 `long double` does the same with x87 instructions, and its fixed-prototype arguments and
results pass as GCC's do ([#645](https://github.com/yrashk/ycxx/issues/645)). Not yet: a
`long double` through an ellipsis or `va_arg` ([#1909](https://github.com/yrashk/ycxx/issues/1909)),
a class holding one by value ([#1910](https://github.com/yrashk/ycxx/issues/1910)), and x87
arithmetic in constant expressions ([#1908](https://github.com/yrashk/ycxx/issues/1908)).
[Linux scalar floating-point ABI](docs/design/linux-scalar-floating-point.md) ·
[Linux scalar floating-point operations](docs/design/linux-scalar-floating-point.md#runtime-arithmetic) ·
[Linux scalar variadic floating-point ABI](docs/design/linux-floating-variadic-calls.md) ·
[#441](https://github.com/yrashk/ycxx/issues/441)

On x86-64 Linux, the System V indirect result convention also covers an ownership wrapper
whose by-value member makes its implicit destructor nontrivial. The returned object is
constructed in the caller's storage. [#661](https://github.com/yrashk/ycxx/issues/661)

ELF and Mach-O objects support static pointer initializers naming variables, array elements,
or functions. The referenced symbol may be defined in a separate translation unit.
[#101](https://github.com/yrashk/ycxx/issues/101)

Both targets support UTF-16, UTF-32 and wide string literals (`u`, `U` and `L`), including raw
strings, constant evaluation, and initialization of matching character arrays.
[#288](https://github.com/yrashk/ycxx/issues/288) · [#1117](https://github.com/yrashk/ycxx/issues/1117)

Ordinary namespace-scope references to supported scalar and array storage can bind at compile time
or during ordered startup initialization. On Linux, generated code can access bindings and
referents with internal linkage. [#367](https://github.com/yrashk/ycxx/issues/367)

Linux x86-64 programs can read and write data and take the address of data and ordinary
functions defined in another translation unit. Native static executables and host-linked objects
support those addresses. [#414](https://github.com/yrashk/ycxx/issues/414)
· [#407](https://github.com/yrashk/ycxx/issues/407)

On both targets, direct calls and saved pointers across translation units share one address for
simple external inline functions, with ycxx's linker or the system's. Ordinary namespace-scope
functions can use GNU hidden visibility, including coalesced inline and `constexpr` definitions.
Ordinary external non-inline namespace variables also preserve GNU hidden visibility across
declarations.
[#422](https://github.com/yrashk/ycxx/issues/422) · [#602](https://github.com/yrashk/ycxx/issues/602)
· [#124](https://github.com/yrashk/ycxx/issues/124) · [#936](https://github.com/yrashk/ycxx/issues/936)
· [#1085](https://github.com/yrashk/ycxx/issues/1085)

Both targets also link eligible in-class nonvirtual functions of namespace-scope class-template
specializations across objects. Members of a specialization with a translation-unit-local type
argument keep their code local. [#1051](https://github.com/yrashk/ycxx/issues/1051)

Both targets link eligible nonthrowing, nonvirtual in-class and implicit destructors across
separate objects. A class-template destructor's explicit specialization can coalesce when its
own declaration is inline. Specializations naming translation-unit-local types retain local
destructor symbols.
[#1025](https://github.com/yrashk/ycxx/issues/1025) · [#1040](https://github.com/yrashk/ycxx/issues/1040)

On both native targets, class-template members can use the address of a named namespace object
or an ordinary static data member as a template argument. Pointers to translation-unit-local
objects give each translation unit its own specialization. [#1055](https://github.com/yrashk/ycxx/issues/1055)
A fixed pointer parameter can also take a whole-object address converted to cv `void*` or
the address of an array completed after its first declaration.
[#1070](https://github.com/yrashk/ycxx/issues/1070)

On both targets, an ordinary external namespace-scope function can use GNU `weak` so a
strong definition in another object takes precedence. This covers the pinned libycxx
debugger provider. [#937](https://github.com/yrashk/ycxx/issues/937)
· [#1085](https://github.com/yrashk/ycxx/issues/1085)

On Linux x86-64, an ordinary external object declaration can use GNU `weak` for an undefined ELF
reference, as in the pinned allocator's marker test. [#984](https://github.com/yrashk/ycxx/issues/984)

On both targets, an ordinary external non-inline function can inherit GNU visibility
from its enclosing namespace declaration and use it at an out-of-line definition.
[#940](https://github.com/yrashk/ycxx/issues/940) · [#1085](https://github.com/yrashk/ycxx/issues/1085)

On Linux x86-64, namespace-scope `asm((expression));` can apply one `.hidden` directive to
an ordinary ELF symbol. The expression supplies constant-evaluated `size()` and `data()`
accessors. [#974](https://github.com/yrashk/ycxx/issues/974)

External inline namespace variables and in-class static constexpr members of ordinary namespace-scope
classes share one object across translation units on both targets when their initial values need
no relocations or runtime work. On Linux this lets two freestanding units using libycxx `<cstddef>`
link with the pinned static library. [#432](https://github.com/yrashk/ycxx/issues/432)
· [#903](https://github.com/yrashk/ycxx/issues/903)

Constant-initialized arithmetic `static constexpr` data members of namespace-scope class
templates have one address per externally linked specialization across translation units. Members of a
specialization with an unnamed-namespace template argument keep their storage local.
[#1038](https://github.com/yrashk/ycxx/issues/1038)

ycxx ELF objects record function types and code sizes. The ELF linker accepts supported
system-assembled objects with function symbols and the GNU-built libycxx static linkage-marker
object. Symbol names can share suffixes in an input string table.
[#428](https://github.com/yrashk/ycxx/issues/428), [#419](https://github.com/yrashk/ycxx/issues/419),
[#484](https://github.com/yrashk/ycxx/issues/484)

On x86-64 Linux and arm64 macOS, an exception thrown by hosted peer code can unwind through
eligible cleanup-free ycxx functions with fixed scalar parameters and reach a handler in peer code.
This includes calls through function pointers with fixed scalar prototypes, calls in selected default
member initializers of automatic scalar aggregates, and calls while producing trivial scalar
aggregate results through the target's supported ABI.
[#572](https://github.com/yrashk/ycxx/issues/572) · [#737](https://github.com/yrashk/ycxx/issues/737) ·
[#849](https://github.com/yrashk/ycxx/issues/849) · [#851](https://github.com/yrashk/ycxx/issues/851) ·
[#853](https://github.com/yrashk/ycxx/issues/853)

On x86-64 Linux, an eligible ycxx function can also throw an `int` to a hosted peer's handler.
A hosted GCC or Clang handler can also catch by const reference a named trivial record thrown
by a ycxx ELF object when the record is initialized explicitly and has one public `int` field.
This works with either producer RTTI flag. [#1237](https://github.com/yrashk/ycxx/issues/1237)
A host-linked ycxx function can use one `catch (...)` to return an integer literal when
a direct call on its parameter to an externally defined `int(int)` function throws.
It can also use one `catch (int value)` to return the caught integer and let exceptions of
other types reach the hosted caller.
A supported union constructor can destroy its active member when its body call throws and
propagate an exception from its initializer before the member's lifetime begins.
[#578](https://github.com/yrashk/ycxx/issues/578)
· [#583](https://github.com/yrashk/ycxx/issues/583) · [#919](https://github.com/yrashk/ycxx/issues/919)
· [#738](https://github.com/yrashk/ycxx/issues/738)

On both hosts, a system-linked void function can destroy one initialized aggregate local
on both exits from an external `void()` call and let the original exception reach a peer handler.
[#663](https://github.com/yrashk/ycxx/issues/663) · [#781](https://github.com/yrashk/ycxx/issues/781)
On x86-64 Linux, a function's locals and temporaries with destructors are destroyed when a
call in their scope throws, and the exception continues out of the function. Constructors,
partly built aggregates and some other constructs still give their functions no unwind
information, and neither do most functions with nothing to destroy, so an exception through
them terminates. When ycxx still refuses such a call, the error points at that call.
[#1929](https://github.com/yrashk/ycxx/issues/1929) · [#1931](https://github.com/yrashk/ycxx/issues/1931) ·
[#1932](https://github.com/yrashk/ycxx/issues/1932) · [#1938](https://github.com/yrashk/ycxx/issues/1938)

Both targets support cooked integer user-defined literals through namespace-scope literal
operators with an `unsigned long long` parameter, including constant evaluation.
[#289](https://github.com/yrashk/ycxx/issues/289)

Both targets support typed constant addresses and reads within named namespace-scope constexpr
arrays of supported scalar types, including arithmetic on saved pointers just past a nested row.
[#111](https://github.com/yrashk/ycxx/issues/111)

A block-scope `constexpr` array of scalars can be initialized from a braced list, including a
pack expansion, and used in later constant expressions of its function.
[#1860](https://github.com/yrashk/ycxx/issues/1860)

A block-scope `static constexpr` array, and a `constexpr` character array initialized by a string
literal, can be used in later constant expressions of its function, including from a lambda.
[#1901](https://github.com/yrashk/ycxx/issues/1901)

A `constexpr` variable without an initializer is accepted when its class type is
const-default-constructible, and its value is usable in constant expressions.
[#1825](https://github.com/yrashk/ycxx/issues/1825)

Both targets support `constexpr` constructors in class definitions and plain out-of-class
definitions for runtime construction. Ordinary in-class constructor declarations support
bare `explicit`. Eligible inline constructors link across separate objects on both targets.
A class or class template can explicitly default its default, copy and move constructors, its
copy and move assignment operators and its nonvirtual destructor as their first declarations in
the class. Nontrivial ones run each base's and member's own operation, and work in constant
evaluation. Outside the class, a non-union class with no bases, no virtual functions and only
scalar members can default the same members. Local classes and defaulting outside the class
for other classes are not done.
[#157](https://github.com/yrashk/ycxx/issues/157) · [#1096](https://github.com/yrashk/ycxx/issues/1096)

An explicit class return can select a written move constructor for an eligible named local
or parameter. [#749](https://github.com/yrashk/ycxx/issues/749)

An ordinary call returning a class by value preserves the result's cv-qualification for
`decltype` and overload resolution. [#679](https://github.com/yrashk/ycxx/issues/679)

An ordinary class object can be destroyed explicitly through a reference or pointer with
`object.~Class()` or `pointer->~Class()`. Templates can use a dependent class name, and unary
`noexcept` uses the destructor's exception specification. [#722](https://github.com/yrashk/ycxx/issues/722)

Both targets construct a class prvalue selected by the built-in conditional or comma operator
directly into an automatic variable, its ordinary aggregate field, or its fixed-array element.
The supported initializers keep temporaries alive through later initializer clauses and destroy
them in reverse order. A selected arm may call a potentially throwing function in a frame
without unwind cleanups, where an exception would terminate
([#1879](https://github.com/yrashk/ycxx/issues/1879)). A native by-value return can construct the result directly
from a nonthrowing built-in conditional, including a checked copy from a same-class lvalue,
`const` or not (`c ? cref : T()` is a `const T`).
[#740](https://github.com/yrashk/ycxx/issues/740), [#1876](https://github.com/yrashk/ycxx/issues/1876)

In-class conversion functions can name a class type alias as their conversion target,
including a dependent alias in a class template. A named `static_cast` can call a
conversion function for an exact non-class value type, including ordinary `&`- and
`&&`-qualified conversion functions. In-class conversion functions of classes and class
templates accept bare `explicit`; conditions, `!`, `&&`, `||`, `?:` and `static_assert` call an
`explicit operator bool`, and copy-initialization does not.
Copy-initialization (`B b = a;`, `int i = s;`, a call argument) calls the source class's
non-explicit conversion functions and conversion function templates, including constrained
and `&`/`&&`-qualified member templates of class templates, deducing the template's arguments
from the target. Conversion functions inherited from a base class, virtual bases included, are
candidates too, so a stream tests as bool through `basic_ios`'s `explicit operator bool`
(`if (os << x)`, `!os`; input streams still need [#1892](https://github.com/yrashk/ycxx/issues/1892)).
References bound directly to a conversion function's result and explicit conversion function
templates are not supported yet.
[#339](https://github.com/yrashk/ycxx/issues/339) [#1468](https://github.com/yrashk/ycxx/issues/1468)
[#1761](https://github.com/yrashk/ycxx/issues/1761) [#340](https://github.com/yrashk/ycxx/issues/340) [#1723](https://github.com/yrashk/ycxx/issues/1723)
[#1724](https://github.com/yrashk/ycxx/issues/1724) [#1891](https://github.com/yrashk/ycxx/issues/1891)
A member access can name a non-template conversion function by its conversion-function-id,
`x.operator T()` or `p->operator T()`, including in a requires-expression with a dependent object
and a qualified template-id (`d.operator ::std::basic_string_view<C>()`).
[#1770](https://github.com/yrashk/ycxx/issues/1770)

Both targets accept leading `[[…]]` attributes on ordinary data and function member declarations.
[#190](https://github.com/yrashk/ycxx/issues/190)

Ordinary named namespace-scope classes and structs support class-head `alignas` requests up to
16 bytes, and so do namespace-scope class templates and their partial specializations, with
dependent requests such as `alignas(T)` evaluated for each specialization. Non-static object
members support leading `alignas` in the same range, including dependent requests evaluated
during class instantiation. The alignment applies to layout and
storage on both targets. [#303](https://github.com/yrashk/ycxx/issues/303)
A lone GNU `__attribute__((aligned(N)))` after such a class's closing brace, as the macOS SDK
writes it, raises the class's alignment to N and never lowers it.
[#1830](https://github.com/yrashk/ycxx/issues/1830)

Both targets accept nonempty standalone unnamed enum definitions at namespace scope, including
fixed underlying types and definitions inside `extern "C"` blocks.
[#157](https://github.com/yrashk/ycxx/issues/157)
Nonempty standalone unnamed enum definitions introduce their enumerators into the enclosing
class. Class template specializations evaluate dependent enumerator lists when the class
is instantiated. [#859](https://github.com/yrashk/ycxx/issues/859) · [#894](https://github.com/yrashk/ycxx/issues/894)

Qualified value lookup can read earlier static data members and injected unscoped enumerators
while their current class is incomplete. [#857](https://github.com/yrashk/ycxx/issues/857)
An ordinary class's in-class static data initializer can use an unqualified inherited static
member. Class and base declarations take precedence over names in an enclosing namespace.
[#967](https://github.com/yrashk/ycxx/issues/967)

Both targets support named nested enum definitions followed by ordinary fields in the same
member declaration, including scoped enum field initializers. [#500](https://github.com/yrashk/ycxx/issues/500)
An enum with a fixed underlying type keeps that layout while its enumerators instantiate other
enum definitions. [#897](https://github.com/yrashk/ycxx/issues/897)
A named scoped enum in a class template has a fixed type available for layout. Looking up an
enumerator replays the full list with that specialization's template arguments.
[#893](https://github.com/yrashk/ycxx/issues/893)
Scoped enumerators stay in their enumeration's scope, so class members and class template
members may reuse their names. [#725](https://github.com/yrashk/ycxx/issues/725)
A class can bring an enumeration's enumerators in as members with `using enum E;`.
[#1816](https://github.com/yrashk/ycxx/issues/1816)
Nested unscoped enumerators conflict with other non-type members regardless of declaration order.
They can hide an enum name in ordinary lookup while leaving it available as a qualifier.
[#731](https://github.com/yrashk/ycxx/issues/731)
Qualified elaborated specifiers such as `enum Box::State` find the enum despite a same-name
enumerator. [#761](https://github.com/yrashk/ycxx/issues/761)
An unqualified `struct X` naming no visible class in a member's parameter type, such as a template
argument, declares X in the enclosing namespace. [#1246](https://github.com/yrashk/ycxx/issues/1246)
Initializers in a nested enumeration can use preceding enclosing class members by unqualified
name. Earlier enumerators take precedence over enclosing class names within their enumeration.
Unevaluated operands can name a preceding non-static data member without an object, including
`sizeof(member)` in an initializer and `decltype(member)` as an underlying type. A call in an
unevaluated operand can select a preceding static member from an overload set.
[#760](https://github.com/yrashk/ycxx/issues/760)
Named unscoped member enums in class templates can use value-dependent initializers. Each
specialization evaluates its enumerators and determines an inferred underlying type.
[#861](https://github.com/yrashk/ycxx/issues/861) · [#882](https://github.com/yrashk/ycxx/issues/882)

Automatic declarations of ordinary non-template classes with only scalar fields and no bases
or unions can use default member initializers in `S s;` and `S s{…};`. A default runs in
declaration order and can call a function or read an earlier field through `this`. An explicit
initializer takes precedence. The same rules apply to ordinary non-inline namespace objects,
whose dynamic initialization runs in definition order.
[#118](https://github.com/yrashk/ycxx/issues/118)
An array member of scalars with a constant default member initializer, such as `T w[N] = {};`
in a class template or an ordinary class, is initialized by `S s;`, `S{}`, `new S` and aggregate
initialization that omits it, with omitted elements zero. Constant evaluation of an object with
an array member is not supported yet.
[#1418](https://github.com/yrashk/ycxx/issues/1418) · [#1140](https://github.com/yrashk/ycxx/issues/1140)

An out-of-line constructor evaluates a default member initializer with the namespace names
visible where the initializer was written and lookup in the complete enclosing class.
[#764](https://github.com/yrashk/ycxx/issues/764)
Later class members can also hide namespace names in defaults that evaluate to scalar constants.
[#763](https://github.com/yrashk/ycxx/issues/763)
YCXX checks the non-dependent parts of a written default member initializer once the class is
complete, even if no initialization selects that default.
[#732](https://github.com/yrashk/ycxx/issues/732)
In non-template code, ordinary scalar aggregates evaluate written defaults in temporaries such
as `S{4}`, empty value-initialization such as `S()`, return values, and by-value arguments.
These runtime defaults can use built-in scalar operations and ordinary nonthrowing calls,
including reads of earlier fields. Required constant aggregate initialization also uses the
completed class to resolve scalar defaults.
[#818](https://github.com/yrashk/ycxx/issues/818)
Function templates also use the completed-class defaults when initializing eligible ordinary
scalar aggregate types. [#846](https://github.com/yrashk/ycxx/issues/846)
Constant aggregates with base classes, such as `inline constexpr` function objects deriving
from their callable (libycxx's ranges algorithm objects), have their bases and members in
static storage. [#1874](https://github.com/yrashk/ycxx/issues/1874)

Automatic declarations such as `Point p(3, 4);` can initialize flat aggregates with public
arithmetic fields. Supplied expressions initialize the fields in declaration order. Omitted
fields use their default member initializer when available and otherwise get zero. A runtime
declaration can also initialize one flat public direct base from an exact-type lvalue or an
unqualified braced prvalue such as `B{7}`. Omitted trailing arithmetic fields of that aggregate
can use call-free default member initializers that read the initialized base. Fields with no
written default member initializer are value-initialized.
[#301](https://github.com/yrashk/ycxx/issues/301)

**Language on macOS.** Programs can use:
- the fundamental integer, character and floating types, pointers, arrays, references and
  enumerations, including opaque declarations of named enums in their namespaces; `float`,
  `double` and `long double` with literals, arithmetic, comparisons and
  conversions giving Clang's results bit for bit, and passing and returning them (classes of
  floating members included) by Clang's calling convention;
  equality and ordering of pointers to matching complete arrays whose elements differ in
  `const` or `volatile` qualification. Comparisons and conditional expressions involving
  object pointers and `void` pointers combine the pointee qualifiers, and one with an unscoped
  enumeration and an integer promotes the enumeration
  ([#1833](https://github.com/yrashk/ycxx/issues/1833)). Statements include
  `switch`, labels and `goto` (including jumps past vacuous initialization), declarations in conditions
  including `if constexpr`, init-statements in `if` and `switch`, and range-based `for` with optional
  init-statements.
  Ranges can be arrays or classes with member `begin` and `end` or free `begin` and `end` found
  by argument-dependent lookup. Unqualified calls can find and rank functions in associated
  namespaces, including those of class template type arguments in ordinary calls. Functions
  support default arguments, recursion, operator overloading and calls through pointers.
  Default arguments that depend on template parameters are instantiated only when a call uses
  them. This holds for function templates, member function templates, and members and constructors
  of class templates, including virtual functions.
  Ordinary free binary operators use argument-dependent lookup, including associated base namespaces.
  Supported dependent binary operators on ordinary non-template classes also find associated
  nonmember candidates at instantiation. Unary operators, prefix increment and compound
  assignments can find hidden friends by argument-dependent lookup.
  Nonmember operators can be called explicitly by name, including with namespace qualification.
  [#219](https://github.com/yrashk/ycxx/issues/219)
  A class's `operator[]` takes a C++23 subscript list (`m[i, j]`, `m[]`, `m[args...]`), and
  static `operator[]` and `operator()` work, also on temporaries.
  [#296](https://github.com/yrashk/ycxx/issues/296)
  Overloaded free functions can take braced arguments for arithmetic parameters
  and ordinary aggregates with arithmetic fields. A braced argument to a known function can
  initialize a class temporary for a reference parameter, including `const std::initializer_list<int>&`
  with libycxx. A pointer or reference target type can select a free or static member overload.
  Member defaults and exception specifications of classes and class templates (including member
  templates of ordinary classes, [#1607](https://github.com/yrashk/ycxx/issues/1607)) can refer
  to members declared later in the class.
  Namespace function definitions can inherit C language linkage from a matching earlier
  declaration, including definitions written inside their namespace and qualified definitions
  outside it. [#426](https://github.com/yrashk/ycxx/issues/426),
  [#455](https://github.com/yrashk/ycxx/issues/455)
  A single `extern "C"` or `extern "C++"` declaration gives an ordinary namespace `const`
  variable the linkage and definition rules of a written `extern` storage specifier.
  [#942](https://github.com/yrashk/ycxx/issues/942)
- ordinary scalar `new` and single-object `delete` for integral and pointer objects, including
  cv-qualified objects. Scalar allocation uses the global Itanium allocation functions.
  Single objects of class type, also in templates and with placement `new`, are constructed by
  `new` with each form of initialization and destroyed by `delete`, except through a virtual
  destructor. A throwing
  constructor does not release the storage yet; the exception terminates the program
  ([#1135](https://github.com/yrashk/ycxx/issues/1135)).
  Syntax checking also covers one-dimensional scalar `new T[n]` and `delete[] p`.
  Unary `noexcept` accounts for the selected global array allocation function.
  On arm64 macOS and Linux x86-64, functions can default- or value-initialize one-dimensional
  integral and ordinary pointer arrays with any integer bound no wider than `size_t`, evaluated
  at run time. A bound whose array would exceed `SIZE_MAX` bytes, or a negative one, asks the
  allocator for `SIZE_MAX` bytes, as Clang does; `std::bad_array_new_length` is
  [#1878](https://github.com/yrashk/ycxx/issues/1878). The allocation returns the original
  address. `delete[] p` releases it through the unsized global deallocator, including for
  zero-length arrays. Arrays of classes and array cookies are not supported yet (#293).
  The usual aligned scalar allocation and deallocation signatures support explicit calls with
  `std::align_val_t`. Written nonthrowing global scalar and array overloads with a final
  `const Tag&` support explicit calls, including `std::nothrow_t` and user-defined class tags.
  The usual global `operator new[]` and `operator delete[]` signatures
  support explicit calls and typed address selection.
  The four written C++26 non-allocating placement functions support explicit calls, including
  in constant expressions.
  Runtime placement `new` supports integral and ordinary pointer objects with one placement
  argument and a visible written reserved allocation function.
  [#293](https://github.com/yrashk/ycxx/issues/293) · [#854](https://github.com/yrashk/ycxx/issues/854)
- pointers and references to arrays of unknown bound, and template partial specializations
  that match unknown-bound array types. [#222](https://github.com/yrashk/ycxx/issues/222)
- implicit lvalue copy assignment for ordinary classes without bases, including class members
  with their own assignment operators. [#360](https://github.com/yrashk/ycxx/issues/360)
- copy and move assignment defaulted in the class, for ordinary classes and class templates.
  The written operator keeps its access and assigns supported members in declaration order.
  [#244](https://github.com/yrashk/ycxx/issues/244)
- first-declaration in-class deleted move assignment for unconstrained, nonvirtual members of
  ordinary classes and class templates. Assignment diagnoses use of the selected deleted overload.
  [#244](https://github.com/yrashk/ycxx/issues/244)
- deleted definitions of any member function in its class (`void f(double) = delete;`,
  `operator int() const = delete;`, `S& operator=(nullptr_t) = delete;`, `= delete("reason")`);
  calls that select one are diagnosed. [#1716](https://github.com/yrashk/ycxx/issues/1716)
- user-declared copy and move assignment govern the availability of implicit constructors.
  [#244](https://github.com/yrashk/ycxx/issues/244)
- ordinary namespace-scope classes without bases can implicitly move from an rvalue when their
  implicit copy is deleted. This covers scalar fields and class fields with proven nonthrowing
  initialization and destruction.
  [#747](https://github.com/yrashk/ycxx/issues/747)
- ordinary named unions with a written destructor can hold nontrivially destructible members.
  The member's copy constructor can be trivial or deleted. An explicit union constructor
  initializes its selected member. A nonthrowing constructor works on both targets, and the
  hosted Linux subset above can unwind the construction. [#203](https://github.com/yrashk/ycxx/issues/203) ·
  [#738](https://github.com/yrashk/ycxx/issues/738)
  GCC mode accepts empty union allocation when the tested variant's nested member or base
  has a usable trivial defaulted constructor. [#1483](https://github.com/yrashk/ycxx/issues/1483)
- namespace-scope union templates, and named unions nested in classes and class templates,
  support the same rules for concrete nontrivially destructible variants after instantiation.
  [#203](https://github.com/yrashk/ycxx/issues/203) · [#1756](https://github.com/yrashk/ycxx/issues/1756)
- classes and unions: data and static members, named data members of unnamed nested class or union type,
  anonymous union members of classes and class templates,
  member functions, constructors including delegation (in class templates too, to a
  constructor template or through `C<T>(…)`, [#1139](https://github.com/yrashk/ycxx/issues/1139)), and destructors
  with RAII, aggregate and designated initialization, namespace-scope objects initialized by
  code before `main` and destroyed after it, block-scope `static` variables initialized once, passing and returning them by value with
  Clang's calling convention, so ycxx and Clang objects call each other; access control
  (`public`, `protected`, `private`) and friend functions and classes. Unqualified friend
  definitions in namespace-scope classes and class templates, in classes nested in non-template
  classes, and friend function templates defined there, are found by argument-dependent lookup or through a matching namespace
  declaration. Those a class template defines can have a trailing requires-clause, which overload
  resolution checks for each specialization. A class or class template can befriend a class template
  (`template <class U> friend class X;`), granting access to all its specializations, and a
  class template can befriend classes, including ones that depend on its arguments.
  [#259](https://github.com/yrashk/ycxx/issues/259)
  A class or class template can befriend a namespace's function template by declaring it,
  `template <class U> friend R f(…);`, before or after the namespace declares it, granting access
  to all its specializations; ADL finds it through the class. A class template's deleted friend
  operators are errors to select.
  [#1179](https://github.com/yrashk/ycxx/issues/1179), [#1181](https://github.com/yrashk/ycxx/issues/1181)
  A non-template class can default `operator==` and `operator<=>` as a member or a friend, and a
  defaulted `auto operator<=>` returns the common comparison category. `a <=> b` works on
  arithmetic, enumeration and object pointer operands and with a user-declared `operator<=>`.
  `!=`, reversed `==`, `<`, `<=`, `>` and `>=` are rewritten from `==` and `<=>`. The `==` a
  defaulted `<=>` declares implicitly, and conversions between comparison categories, are not done
  yet. [#295](https://github.com/yrashk/ycxx/issues/295) · [#1196](https://github.com/yrashk/ycxx/issues/1196) ·
  [#339](https://github.com/yrashk/ycxx/issues/339)
- explicit specialization of a class template's written nonvirtual destructor selects the specialized
  destructor for that class instance. The specialization's declaration determines its inline status.
  [#1027](https://github.com/yrashk/ycxx/issues/1027)
- Linux x86-64 can emit the base constructor and destructor entries for an ordinary class
  with scalar fields, no bases, and written out-of-line definitions. A separately compiled
  GCC or Clang caller can construct and destroy the ycxx-defined base as a subobject.
  [#136](https://github.com/yrashk/ycxx/issues/136)
- named `int` and `unsigned int` bit-fields of width 1 through 32 in ordinary unpacked,
  non-template classes without bases;
- single and multiple inheritance (not virtual): base classes laid out as Clang does, member
  lookup through bases, derived-to-base conversions and base initializers. Unqualified
  injected class names respect base access in ordinary member bodies. Those bodies and ordinary
  in-class alias declarations also check access to inherited aliases. [#1001](https://github.com/yrashk/ycxx/issues/1001)
  A class, class template or partial specialization can bring a base's member functions into its
  own overload set with a using-declaration, including from a dependent base
  (`template<class Fn> struct D : Fn { using Fn::operator(); };`). Its own functions with the same
  parameters hide the base's. [#1150](https://github.com/yrashk/ycxx/issues/1150)
  A base-clause can name the class being defined (CRTP: `struct X : B<X>`, also in class
  templates). [#1280](https://github.com/yrashk/ycxx/issues/1280)
- virtual base classes, in classes and class templates with several bases: the Itanium layout,
  lookup and conversions through the shared subobject, so code can use objects of such classes
  that GCC or Clang constructed, such as libycxx's `std::cout`. Constructing them natively is not
  supported yet. [#310](https://github.com/yrashk/ycxx/issues/310) · [#1780](https://github.com/yrashk/ycxx/issues/1780)
- namespaces, nested (`namespace a::b`) and inline ones, including namespaces inside inline
  namespaces with inline namespaces of their own, typedefs and aliases, including
  function type and function pointer aliases with qualified return types, `using` declarations
  and directives. A block-scope `using N::E;` makes `E` available as a qualifier in `E::member`.
  [#953](https://github.com/yrashk/ycxx/issues/953)
- named function-pointer declarations with qualified return types, qualified names in grouped
  declarators, and unnamed function-pointer parameters;
- parenthesized direct initialization from functional conversions such as `S b(S(1));` and
  `Holder h(Tag(n), 2);`, including an additive expression inside a grouped operand as in
  `Holder h(Tag(n), Tag(n + 1));`. [#769](https://github.com/yrashk/ycxx/issues/769) · [#813](https://github.com/yrashk/ycxx/issues/813)
- the leading GNU `__extension__` marker on declarations and class members, as glibc writes it
  on `typedef struct`, `extern` functions, members and C-linkage blocks, and the GNU alternate
  keyword spellings `__inline`, `__inline__`, `__const`, `__volatile__`, `__signed__`, `__asm__`
  and their siblings. [#791](https://github.com/yrashk/ycxx/issues/791) · [#1904](https://github.com/yrashk/ycxx/issues/1904)
- `[[…]]` attributes, the GNU attributes and `asm` labels the macOS SDK's headers use, the
  GNU pointer qualifiers glibc uses, and the type-trait built-ins libycxx's headers use
  (`__is_same`, `__remove_cv`, …), and the 128-bit integer types `__int128` and
  `unsigned __int128` (with `__SIZEOF_INT128__`), in constant evaluation and in native code on
  both targets. Their division, remainder and floating conversions call the compiler runtime
  (`__divti3` and its siblings), which macOS's system library provides and which a Linux link
  takes from libgcc or compiler-rt.
  [#1172](https://github.com/yrashk/ycxx/issues/1172) `__is_destructible`, `__is_nothrow_destructible`, and
  `__is_trivially_destructible` give true for references, non-enum scalars, and bounded arrays
  of those scalars. They give false for cv `void`, function types, and arrays of unknown bound.
  [docs/EXTENSIONS.md](docs/EXTENSIONS.md)
- `__PRETTY_FUNCTION__` in ordinary namespace-scope function bodies gives a static,
  NUL-terminated spelling. A function template includes the canonical arguments of its
  specialization, as needed by libycxx's type comparisons. [#1361](https://github.com/yrashk/ycxx/issues/1361)
- templates: function, class and variable templates, deduction, partial ordering, explicit and
  partial specializations with substitution checks for dependent type arguments (an explicit
  specialization of a variable template also by a qualified name, as in
  `template <> constexpr bool ranges::enable_borrowed_range<V> = true;`,
  [#1854](https://github.com/yrashk/ycxx/issues/1854)), static constexpr
  members of class templates, member function and
  constructor templates, parameter packs and fold expressions, alias templates, template
  template parameters, concepts and requires-expressions (including `{ e } noexcept;` and
  parameter packs among their parameters) in overload
  resolution and in choosing partial specializations, including
  explicit trailing type packs in ordinary constrained function overloads. Directly named
  non-dependent primary class specializations with explicit type or value arguments check
  constraints. [#908](https://github.com/yrashk/ycxx/issues/908)
  Class templates and class partial specializations accept parenthesized requires-clause
  operands joined by `&&` or `||`. Members of class templates, constructors, prospective
  destructors and defaulted or deleted special members included, take trailing requires-clauses:
  a member is a candidate only while satisfied, the more constrained one wins, and an ineligible
  special member does not count for the class's triviality.
  [#1417](https://github.com/yrashk/ycxx/issues/1417)
  A failed dependent type requirement can end substitution before later requirements
  instantiate their types. [#1283](https://github.com/yrashk/ycxx/issues/1283)
  Non-template code outside requires-expression bodies also checks constraints on directly named
  primary namespace variable templates with explicit non-dependent type arguments. Directly
  written namespace alias-template IDs check constraints before expansion in non-template code
  outside requires-expressions when all type arguments are explicit and non-dependent.
  [#1227](https://github.com/yrashk/ycxx/issues/1227)
  Templates support `if constexpr`, deferred template static assertion failures, and two-phase lookup, with
  Itanium names identical to Clang's. Native function templates can call an unambiguous
  externally linked target supplied as a function pointer argument, including a concrete
  `noexcept` signature. The compiler supports Clang's `__make_integer_seq`. Template type
  arguments can use terminal namespace-qualified alias specializations that expand to
  dependent member types. [#406](https://github.com/yrashk/ycxx/issues/406) · [#630](https://github.com/yrashk/ycxx/issues/630)
  Dependent calls through class and alias template qualifiers expand argument packs, including
  packs preceded by an ordinary template parameter. [#890](https://github.com/yrashk/ycxx/issues/890)
  Namespace variable template initializers can recurse with a dependent integral argument such as
  `extent<T, I - 1>`. [#1091](https://github.com/yrashk/ycxx/issues/1091)
  Fixed braced initializer lists can use this replay while inferring a scalar array's bound.
  [#1168](https://github.com/yrashk/ycxx/issues/1168)
- dependent `__is_same`, `__is_reference`, `__is_const`, `__is_volatile`, `__is_array`,
  `__is_pointer`, `__is_function`, `__is_enum`, `__is_union`, `__is_class`, `__is_object`, and the
  three member-pointer predicates as `bool` template arguments or defaults, including through
  alias templates
  [#209](https://github.com/yrashk/ycxx/issues/209);
- dependent concept-ids as template arguments, such as `typename conditional_t<C<I>, A, B>::type`
  in alias templates, member aliases and function signatures, and dependent comparisons such as
  `(sizeof(I) > 4)` in namespace alias templates and member aliases of class templates
  [#1548](https://github.com/yrashk/ycxx/issues/1548);
- operators on value-dependent operands as template arguments in function template signatures,
  such as `std::constant_wrapper`'s hidden-friend operators returning `constant_wrapper<(+T::value)>`;
  a failed substitution removes the candidate
  [#1748](https://github.com/yrashk/ycxx/issues/1748); also calls through a dependent qualified
  name, as in `bool_constant<(G::min() < G::max())>`
  [#1855](https://github.com/yrashk/ycxx/issues/1855), and unqualified static members of the
  current instantiation, as in `constant_wrapper<(value = R::value)>` and a data member of type
  `__subrange_size<size_type, _StoreSize>` [#1775](https://github.com/yrashk/ycxx/issues/1775);
- dependent non-type template arguments from parameterless namespace `consteval` function
  templates with explicit type arguments, including fixed namespace-qualified calls. An
  unqualified call to a single ordinary external `consteval` function can also use direct
  integral template-parameter operands.
  [#209](https://github.com/yrashk/ycxx/issues/209)
- Dependent `alignof(type-id)` in integral class-template base arguments, including forwarding
  through alias templates. [#1067](https://github.com/yrashk/ycxx/issues/1067)
- Dependent `alignof(type-id)` and `sizeof(type-id)` arguments to namespace variable templates
  replay when an initializer or a nested record's direct field array bound needs them. This
  includes pack expansions. [#1371](https://github.com/yrashk/ycxx/issues/1371)
- Pack expansions whose packs appear only inside `decltype`, as in
  `tuple<decltype(get<I>(u))...>`, in function bodies, generic lambdas and member aliases of class
  templates. [#1819](https://github.com/yrashk/ycxx/issues/1819)
- A class template's non-static array member can use any value-dependent constant expression
  as its bound: `sizeof(T)`, a static member constant, `sizeof...`, a conditional or arithmetic,
  as in `C buf[len]` and `int a[sizeof...(A) == 0 ? 1 : sizeof...(A)]`. Each specialization
  evaluates and checks the bound when it is completed. [#1191](https://github.com/yrashk/ycxx/issues/1191)
- `__array_rank(T)` counts array dimensions and supports dependent operands in template arguments
  and variable-template initializers. [#1082](https://github.com/yrashk/ycxx/issues/1082)
- `__is_constructible`, `__is_nothrow_constructible` and `__is_trivially_constructible` for
  supported scalar (including pointer-from-pointer-reference), reference, function and `void`
  queries, including argument packs in
  class-template base and variable-template initializer replay.
  [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- `__is_assignable`, `__is_nothrow_assignable` and `__is_trivially_assignable` for arithmetic
  operands, including dependent operands in supported class-template bases and variable-template
  initializers. [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- `__is_convertible` and `__is_nothrow_convertible` for arithmetic values, arithmetic references,
  cv `void`, object and multi-level pointers (derived-to-base, `void*`, qualification conversions,
  `bool`) and references to pointers, including dependent operands in the same template contexts.
  `__is_convertible` also follows user-defined conversions: converting constructors and a class's
  own non-template conversion functions, as libycxx's `string_view` constraints use them
  ([#1717](https://github.com/yrashk/ycxx/issues/1717) for the rest).
  [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- `__reference_converts_from_temporary` and `__reference_constructs_from_temporary` for arithmetic
  and reference-related class operands. [#218](https://github.com/yrashk/ycxx/issues/218)
- `__is_base_of` for known class hierarchies, including private and ambiguous bases and dependent
  operands in supported class-template bases, variable-template initializers, function template
  bodies and atomic constraints (concepts and requires-clauses, nested-requirements inside them
  included), as libycxx's `std::derived_from` needs. The other convertibility, assignability,
  constructibility and destructibility traits defer dependent operands in constraints too.
  [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- `__builtin_is_virtual_base_of`, `__is_pointer_interconvertible_base_of` and
  `__is_layout_compatible` for known classes, enumerations and other types, including dependent
  operands, as libycxx's `<type_traits>` uses them.
  [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- `__is_empty`, `__is_standard_layout`, and `__is_final` accept dependent operands in supported
  class-template bases and variable-template initializers. The emptiness query accounts for
  inherited data members. Finality queries require complete class operands, including unions and
  class template specializations.
  [Extension guide](docs/EXTENSIONS.md) · [#218](https://github.com/yrashk/ycxx/issues/218)
- unqualified dependent `bool` variable template-ids as `bool` template arguments, and
  logical negation of a qualified dependent `bool` variable template-id in a `bool` template
  argument or default
  [#209](https://github.com/yrashk/ycxx/issues/209);
- a single nonvirtual, nonpolymorphic base in a primary class template or a partial
  specialization, including an alias-selected dependent base, a value-dependent template argument
  (`B<T::value>`, `conditional_t<!bool(B1::value) || sizeof...(Bn) == 0, B1, …>`), a
  decltype-specifier (`decltype(select<T>())`) and qualified lookup of its static members, and the
  bases of explicit specializations.
  [#308](https://github.com/yrashk/ycxx/issues/308) · [#1134](https://github.com/yrashk/ycxx/issues/1134)
- `decltype(e)::` before a member type or a member, dependent or not
  (`typename decltype(pick<Ts...>())::type`), in class members, function bodies and
  namespace-scope alias templates.
  [#1243](https://github.com/yrashk/ycxx/issues/1243)
- placeholder types: `auto` and `decltype(auto)` variables (`const auto&`, `auto*`, `auto&&`),
  deduced and trailing return types, in templates too. A function template's trailing
  `decltype` can name a dependent call, member call or operator, found by argument-dependent
  lookup where it is instantiated, with Clang's and GCC's names
  ([#1884](https://github.com/yrashk/ycxx/issues/1884)). Ordinary block variables with an
  `= expression` initializer can use `Concept auto` with a prior unqualified type concept.
  Abbreviated function templates (`int f(auto x)`, `Concept auto`, `auto... xs`) at namespace
  scope and as member functions, also of class templates, with Clang's and GCC's names.
  [#286](https://github.com/yrashk/ycxx/issues/286)
- lambdas in function bodies: captures by copy and by reference, capture-defaults, `this` and
  `*this`, init-captures, `mutable`, conversion to a pointer to function, generic lambdas (`auto`
  parameters) and template lambdas (`[]<class T>`, `[]<class... U>(U... xs)`), and closures passed
  to and called from function templates, with Clang's names for closure types
  ([#1856](https://github.com/yrashk/ycxx/issues/1856)); an enclosing constant named for its
  value needs no capture, also when its initializer depends on a template parameter
  ([#1826](https://github.com/yrashk/ycxx/issues/1826));
- lambdas in the initializers of namespace-scope variables, static data members (of class
  templates too) and variable templates, and in constraints; constexpr lambdas, except captures by
  reference ([#338](https://github.com/yrashk/ycxx/issues/338)); lambdas in `decltype` and other
  unevaluated operands of alias-declarations, alias templates, member aliases of class templates
  and function declarators, except a function template's
  ([#1269](https://github.com/yrashk/ycxx/issues/1269));
- casts, including `static_cast<T&&>` from a compatible object lvalue and runtime `static_cast`
  downcasts of object pointers, lvalue references and base xvalues through accessible,
  unambiguous nonvirtual base paths, `sizeof`/`alignof` (classes included), direct-member `offsetof` for
  ordinary standard-layout classes, `decltype`, and calls through pointers to functions.
  Named `const_cast` changes cv-qualification on matching ordinary pointer types and scalar
  glvalues while retaining the original address.
  Named `reinterpret_cast` converts between object and function pointers, between pointers and
  pointer-width integers, and between object glvalues of different types, in templates too.
  Qualified functional casts check access to aliases and typedefs declared directly in an
  ordinary class. A statement that can be a declaration is one: `N::T(x);` declares `x`, and in a
  template `s::value_t<I> v(x);` declares `v` when the alias template names a dependent member
  type. [#711](https://github.com/yrashk/ycxx/issues/711) · [#199](https://github.com/yrashk/ycxx/issues/199) ·
  [#216](https://github.com/yrashk/ycxx/issues/216) · [#248](https://github.com/yrashk/ycxx/issues/248)
- equality and inequality between `std::nullptr_t` values and between a `std::nullptr_t`
  value and a pointer. [#199](https://github.com/yrashk/ycxx/issues/199)
- constant evaluation on ycxx's own interpreter: `constexpr`, `consteval`, `constinit`,
  `static_assert` and `if consteval`, with errors that explain why something is not constant.
  Native objects can omit eligible private static constexpr helpers used only by the
  constant-evaluated arms. [#1174](https://github.com/yrashk/ycxx/issues/1174)
  Class member assertions are checked when the containing class needs completion.
  [#257](https://github.com/yrashk/ycxx/issues/257)
  Scalar `&&`, `||` and `?:` expressions keep scalar reference-argument temporaries alive
  until the end of the full-expression on each executed path. [#902](https://github.com/yrashk/ycxx/issues/902)
  Ordinary virtual calls dispatch on a completed fieldless local object with implicit default
  construction, including through its single public nonvirtual base. The final overrider must
  be constexpr and defined before evaluation. [#322](https://github.com/yrashk/ycxx/issues/322)
- ordinary namespace-scope `consteval` definitions with neither static locals nor closures
  can supply compile-time results without requiring a native function body.
  [#1006](https://github.com/yrashk/ycxx/issues/1006)
  Nonvirtual `consteval` member functions and function template specializations with the
  same body restrictions also link without a native definition when used only in constant
  evaluation. [#1097](https://github.com/yrashk/ycxx/issues/1097)
  Ordinary nonvirtual member calls with void or supported integral and enum results use
  immediate evaluation, including eligible flat local records as receivers.
  [#1175](https://github.com/yrashk/ycxx/issues/1175)
  `consteval` constructors work, including the implicit conversion libycxx's comparison
  categories use for their literal `0` operand, and `constexpr` and `consteval` constructors of
  classes without bases or class-typed fields evaluate at compile time.
  [#102](https://github.com/yrashk/ycxx/issues/102)
  A constant evaluation can bypass a block-scope static aggregate. [#872](https://github.com/yrashk/ycxx/issues/872)
  Scalar enumeration values work in constexpr variables, calls, casts and switch conditions.
  A flat static constexpr aggregate member initialized with `T{...}` has addressable storage
  and runtime field access. Direct-list braces also work for aggregates of public integral
  fields in namespace-scope classes without bases.
  [#262](https://github.com/yrashk/ycxx/issues/262)
  Inline static integral, pointer, and supported floating-point members can use constant
  direct and copy lists in those classes, including fixed arrays of those types.
  [#964](https://github.com/yrashk/ycxx/issues/964)
  Constant expressions can read non-mutable integral and enumeration fields of flat
  namespace-scope constexpr aggregates.
  [#862](https://github.com/yrashk/ycxx/issues/862) · [#876](https://github.com/yrashk/ycxx/issues/876)
  A default member initializer in a flat constexpr aggregate can directly read an earlier
  integral or enumeration field. [#895](https://github.com/yrashk/ycxx/issues/895)
  Constant expressions can read integral and enumeration fields of a flat aggregate temporary,
  such as `Limits{42}.quota`. [#900](https://github.com/yrashk/ycxx/issues/900)
  Class-template static constexpr members can use these reads in their initializers.
  [#991](https://github.com/yrashk/ycxx/issues/991)
  Constant expressions can iterate over a named local array of flat aggregate records
  initialized with braced lists for their integral or enumeration fields.
  [#1642](https://github.com/yrashk/ycxx/issues/1642)
  Constant expressions can also initialize, read and write fixed one-dimensional scalar
  arrays in supported named automatic aggregates, and return, copy and store records with
  fixed scalar array fields. [#1140](https://github.com/yrashk/ycxx/issues/1140)
  A constant expression can return a named empty or flat aggregate and use the result,
  including an initialized fixed-size `char` member array.
  [#975](https://github.com/yrashk/ycxx/issues/975)
  Namespace-scope `constexpr` pointers to `void` can retain scalar and array element addresses.
  `__builtin_addressof`, used by libycxx's `std::addressof`, bypasses overloaded `operator&`.
  It supports runtime addresses and constant expressions such as a scalar global's address.
  `__builtin_unreachable`, used by libycxx's `std::unreachable`, ends a path in a `[[noreturn]]`
  or value-returning function; reaching it in a constant expression is an error.
  [#330](https://github.com/yrashk/ycxx/issues/330)
  `__builtin_constant_p` reports whether it can prove a scalar or string operand constant
  without executing it. [#1065](https://github.com/yrashk/ycxx/issues/1065)
  The checked add and multiply builtins report overflow and store the converted signed
  `intmax_t` result during constant evaluation. In constant expressions and native code they also accept
  standard unsigned operands and a writable unsigned destination with widths up to 64 bits.
  [#1077](https://github.com/yrashk/ycxx/issues/1077) [#1636](https://github.com/yrashk/ycxx/issues/1636)
  `__builtin_strlen`, used by libycxx's exception headers, scans character storage in constant
  expressions and native code. [#531](https://github.com/yrashk/ycxx/issues/531)
  Unary `__builtin_ctzg` counts trailing zero bits in a nonzero `unsigned int` in constant
  expressions and native code. [#1381](https://github.com/yrashk/ycxx/issues/1381)
  `__builtin_ctz`, used by libycxx's `<charconv>`, converts its argument to `unsigned int`
  and counts trailing zero bits as an `int`. [#1479](https://github.com/yrashk/ycxx/issues/1479)
  `__builtin_clzll` converts its argument to `unsigned long long` and counts leading zero bits
  as an `int` in constant expressions and native code. [#1539](https://github.com/yrashk/ycxx/issues/1539)
  `__builtin_ctzll` does the same for trailing zero bits. [#1564](https://github.com/yrashk/ycxx/issues/1564)
  `__builtin_isnan`, `__builtin_issignaling` and `__builtin_signbit` classify a `float`,
  `double` or `long double` (binary64 or x87) in constant expressions and native code, and
  `__builtin_bit_cast` converts between the binary32 and binary64 types and the unsigned
  integers of their width, and an x87 `long double` to and from a 16-byte class of unsigned
  members. [#1911](https://github.com/yrashk/ycxx/issues/1911)
  [#1824](https://github.com/yrashk/ycxx/issues/1824)
  It also converts to and from classes whose members are unsigned integers or arrays of them,
  such as `<charconv>`'s byte view of a floating value. [#1875](https://github.com/yrashk/ycxx/issues/1875)
  `__builtin_memchr`, `__builtin_memcmp`, `__builtin_memcpy`, `__builtin_memmove`,
  `__builtin_memset`, `__builtin_strchr`, `__builtin_strpbrk`, `__builtin_strrchr` and
  `__builtin_strstr`, used by libycxx's `<cstring>`, string searches and containers, call the
  C library's functions at run time. `__builtin_strcmp` does the same for libycxx's runtime
  `type_info` comparisons. `__builtin_memchr` and `__builtin_memcmp` also search and compare
  character arrays in constant expressions.
  [#248](https://github.com/yrashk/ycxx/issues/248) [#1093](https://github.com/yrashk/ycxx/issues/1093)
  [#1092](https://github.com/yrashk/ycxx/issues/1092) [#1170](https://github.com/yrashk/ycxx/issues/1170)
  `__builtin_operator_new` and `__builtin_operator_delete`, used by libycxx's `std::allocator`,
  call the replaceable global `operator new` or `operator delete` their arguments select,
  including one the program replaces, at run time. [#1681](https://github.com/yrashk/ycxx/issues/1681)
  `__builtin_LINE()` reports the presumed line, including the call site of an omitted ordinary
  function argument. [#327](https://github.com/yrashk/ycxx/issues/327)
  The GNU `__atomic_*` built-ins libycxx's streams and locales use (loads, stores, exchange,
  compare-exchange, add, subtract, AND, OR, XOR and fences, with the `__ATOMIC_*` orders) work
  on naturally aligned 1-, 2-, 4- and 8-byte integers and enumerations, as LSE atomics on arm64
  macOS and locked instructions on Linux x86-64.
  [#328](https://github.com/yrashk/ycxx/issues/328) [#1293](https://github.com/yrashk/ycxx/issues/1293)
- `extern "C"` functions from libSystem, including `printf` with integers, characters,
  floating values, pointers and strings as arguments, and the SDK `<math.h>`'s built-ins
  (`__builtin_fabs`, `__builtin_inf`, `__builtin_huge_val`, `__builtin_nan`).

**Preprocessing.** All of translation phase 4: includes, object-like and function-like
macros, conditionals, `_Pragma` and the predefined macros. `ycxx cxx -E` matches Clang's output.
`ycxx cxx -E --target=x86_64-linux-gnu` selects Linux macros and resource headers. On native
x86-64 Linux it also searches glibc's multiarch include path and preprocesses glibc's `<stdio.h>`.
`<stdarg.h>` supplies `va_list` and its macros on both targets. On Linux, direct `<float.h>` and
`<limits.h>` provide the target's numeric limits. On native Linux, glibc's `<stdint.h>` and the pinned libycxx's
hosted `<cstdint>`, `<cinttypes>`, and `<inttypes.h>` compile. A Darwin target can use the configured
SDK or one selected by `SDKROOT`. Cross-target builds can also supply target headers with `-I` or
`-isystem`. When no target `<stdint.h>` is available, `<cstdint>` uses compiler predefines.
`-nostdinc` omits the automatic include directories and keeps the explicit ones.
`-nostdinc++` omits only the automatic libycxx source and generated include directories.
[#251](https://github.com/yrashk/ycxx/issues/251) · [#997](https://github.com/yrashk/ycxx/issues/997) ·
[#475](https://github.com/yrashk/ycxx/issues/475) · [#657](https://github.com/yrashk/ycxx/issues/657) ·
[#664](https://github.com/yrashk/ycxx/issues/664) · [#690](https://github.com/yrashk/ycxx/issues/690)

The driver and editor recognize `-Wall`, `-Wextra` and the sized-deallocation and attribute
warning controls used by freestanding libycxx. `-Wno-multichar` suppresses the
multicharacter-literal warning. `-Wpedantic` and `-Wno-pedantic` are accepted and select no
warning. [#1014](https://github.com/yrashk/ycxx/issues/1014) · [#1172](https://github.com/yrashk/ycxx/issues/1172)

`ycxx cxx` reports the text of `#error` and `#warning` directives in source files and included
headers. [#172](https://github.com/yrashk/ycxx/issues/172)

`ycxx -dumpmachine` prints the selected target triple and `ycxx -print-file-name=include` prints
its compiler resource include directory. Both accept `--target` and run without a project.
[#970](https://github.com/yrashk/ycxx/issues/970)

`-ftrivial-auto-var-init=uninitialized` explicitly selects the default automatic-variable
initialization behavior. [#1015](https://github.com/yrashk/ycxx/issues/1015)

**Incremental builds through a resident daemon.** `ycxx cxx` hands its work to a per-project
`ycxx daemon` (`YCXX_NO_DAEMON=1` runs in-process), which watches the files it has read and keeps
its analysis between commands. A repeated build re-runs nothing, and an edit re-runs only what
it affects, through code generation and the link. The daemon serves concurrent requests on a
thread pool, and its output is byte for byte that of a cold, in-process build. The daemon, its file
watcher (FSEvents on macOS, inotify on Linux), the engine trace and the LSP server below work the
same on both hosts. [#659](https://github.com/yrashk/ycxx/issues/659)
A unit without virtual functions is analysed a top-level item at a time, and an item's analysis
is reused while what it read is unchanged. Measured on 2026-11-22 (Release ycxx, arm64 macOS, 18
cores) with a generated 1 MB file of 290 modules and 11,311 functions (`playground/genbig.py`): a
cold build takes 1.00 s, changing one module's constant rebuilds in 0.32 s, and a comment or blank
lines in 0.20 s. Only that module is analysed again, and only the two functions that read the
constant are compiled again ([#938](https://github.com/yrashk/ycxx/issues/938),
[#947](https://github.com/yrashk/ycxx/issues/947)).

**Share source preparation across builders.** Compatible compiler processes can share immutable
source snapshots and opt in separately to file-backed query arenas. See
[Engine storage](docs/engine-storage.md) for configuration, benchmark commands and scope.

**See what the engine does.** `ycxx cxx --trace-engine a.cpp` (or `YCXX_TRACE_ENGINE=stream`)
prints every query the build went through as a colored tree on stderr: what ran, what was
reused, verified green or cut off early, how long it took and on which worker, and how much
memory each cell allocated and retains, with sums per subtree, per query kind and per build. A second build
shows everything reused. A compile error is marked red at the cell where it starts, and its
message is shown up to the root. Diagnostic details include the file, line and column where
available. `--trace-engine=interactive` opens a browser of the trace that fills in while the
compile runs, through the daemon or in-process: cells appear as they start, with their time so far,
and settle as they end, while the view follows the newest activity. It has a tree
with each function's IR and assembly, a timeline of the pool's workers, and filters. It fits any
terminal from 80 columns, with tabs, toggles that show their keys, a key bar per view and `?` for
the rest. It follows the terminal's size and takes the mouse: click to select, fold and sort by a column, use the
wheel to scroll, and drag to resize the pane. It copies a cell, a subtree, selected rows or any
selected text of the IR and instructions to the clipboard, over SSH too. Its histogram view charts
self and total time, memory, runs, cache hits and waits by query kind, source file or child, and a
bar opens its cells; cells show and filter by their source position
([docs/TRACE.md](docs/TRACE.md#the-interactive-browser)).
`--trace-engine=json` writes the whole trace as JSON Lines, for tools and agents. Cells that
come from source (a file, a unit, a function's IR and code) carry their file and lines.
`ycxx cxx --watch` stays attached and builds again whenever a file the build read changes,
headers included; with `--trace-engine` each rebuild shows what it re-ran, and
`--trace-engine=interactive` keeps the browser open and adds each rebuild live. `ycxx ctl trace
[--interactive]` attaches to the daemon and shows every request it serves, and `ycxx ctl status`
reports its memory, with what each query kind retains.

**Editor support.** `ycxx lsp` is a language server that reports ycxx's errors as you type,
including those in the headers a file includes, and goes to the definition of a name used in a
function body, through the daemon, without unsaved text ever reaching a build. Each file is
checked with the flags of its last build, or else with its line in the project's
`compile_commands.json`.

Syntax checking enforces ordinary destructor access for automatic class objects and
explicit construction expressions. [#259](https://github.com/yrashk/ycxx/issues/259)

**Pointer-to-member declarations.** Data and function member-pointer types can appear in
declarations, type traits and requires-expressions. Syntax checking covers ordinary data member
addresses, typed nulls and same-class `.*` and `->*`. [#238](https://github.com/yrashk/ycxx/issues/238) · [#411](https://github.com/yrashk/ycxx/issues/411)

Ordinary non-template member functions in namespace-scope classes can use `&` and `&&`
to distinguish lvalue and rvalue receivers. [#311](https://github.com/yrashk/ycxx/issues/311)

Member functions and member function templates can take an explicit object parameter
(`int get(this const S& self)`, `template <class Self> auto&& get(this Self&& self)`), called
through `s.get()`, `p->get()` and operators, with `&S::get` an ordinary function pointer and
Clang's and GCC's symbol names. Lambdas and overload sets that mix them with other members are not
done yet. [#312](https://github.com/yrashk/ycxx/issues/312) · [#1791](https://github.com/yrashk/ycxx/issues/1791)

**Virtual declarations.** Syntax checking accepts virtual members and inline definitions in
ordinary root classes. Ordinary pure virtual declarations define abstract interfaces through a
single nonvirtual base at each level. Ordinary virtual members can use `final` to prevent
further overrides. Ordinary named namespace-scope classes and structs, class templates and their
explicit and partial specializations can use class-head `final` to prevent derivation. Derived classes also support unqualified base initializers with parentheses
or flat braces. On Linux x86-64 and arm64 macOS,
pointer and reference consumers can call virtual functions with fixed integer signatures on
peer-owned objects with an ordinary root, including a derived class with that single public
base, at most one integral field and at most one override. Consumers can upcast those derived
views, access ordinary integral members, and query `sizeof` and `alignof` for the Itanium layout.
A translation unit can also define one non-key virtual member of an eligible root out of class.
For that case, the peer provides the key function, virtual table and RTTI. A caller can
also dispatch through a peer-owned abstract interface with one or two
public pure virtual slots using fixed integer signatures and bare `noexcept`.
[#309](https://github.com/yrashk/ycxx/issues/309)

**Linux borrowed runtime casts.** `dynamic_cast<cv void*>(p)` accepts a pointer to
an admitted peer-owned polymorphic root. The cast preserves the pointee's qualifiers, returns
null for a null operand, and recovers the most-derived address from a live subobject.
On Linux x86-64, `dynamic_cast<D*>(p)` also supports a fieldless root `B` and its fieldless
derived class `D` with one public nonvirtual base `B`. Each class declares one public virtual
`int` member with no arguments, and `D` overrides that member. The hosted C++ peer defines
both key functions and links the consumer with their RTTI and the cast runtime.
The cast also supports a keyless `B` with one public pure `int f()` and a `D` with its public
override and one public `int` field. The consumer emits weak base RTTI, and the hosted peer
supplies the derived key, its RTTI, and the cast runtime.
[#294](https://github.com/yrashk/ycxx/issues/294) · [#930](https://github.com/yrashk/ycxx/issues/930)

**Structured bindings.** Local bindings can copy or alias scalar-element arrays, including
multidimensional arrays. They can also copy or alias ordinary non-template classes without
bases and bind to their public, addressable data members, including array and reference
members. [#285](https://github.com/yrashk/ycxx/issues/285)

**Nested classes.** On arm64 macOS and Linux x86-64, a class defined in an ordinary
non-template class is a member class: defined in its class, or declared there (`class failure;`) and
defined later, also out of class (`class O::I : public B { … };`), with members defined as
`O::I::f`. Its members find the enclosing classes' types, static members and enumerators, and
the enclosing class's own name, also after that class declares constructors. It can have virtual
functions. Class templates and their specializations support in-class definitions
of non-template member classes, and a primary class template's member class can also be defined
outside it (`template <class T> class O<T>::I { … };`). An implicit instantiation checks the member
definition when a use requires the member class to be complete.
[#306](https://github.com/yrashk/ycxx/issues/306) · [#1187](https://github.com/yrashk/ycxx/issues/1187) · [#1853](https://github.com/yrashk/ycxx/issues/1853)

**Local classes.** A class can be defined in a function body, a lambda, or a member function of
a class template: named or unnamed, with declarators after it, constructors, a destructor that runs
when the block exits, member functions and default member initializers. Its members use the
block's types and constants, and the function's access. Each specialization of a templated
function has its own local class. Block-scope enumerations and local classes with virtual
functions are not supported yet.
[#117](https://github.com/yrashk/ycxx/issues/117) · [#1442](https://github.com/yrashk/ycxx/issues/1442) ·
[#1155](https://github.com/yrashk/ycxx/issues/1155)

**Virtual functions.** On arm64 macOS and Linux x86-64, ordinary classes and specializations of
class templates with external linkage and nonvirtual bases (several, nonpublic or nonpolymorphic
ones included) can declare virtual functions, virtual destructors and pure virtuals, and programs
using them compile and run. Calls through a secondary base reach the final overrider through
this-adjusting entries. Virtual functions can take and return classes by value, through either
kind of table. Descriptors of classes with several bases are `__vmi_class_type_info`. Objects are constructed by
implicit or written constructors, copied and destroyed; virtual calls dispatch to the final
overrider, and calls during construction and destruction use the class being built or torn down.
Virtual members can be defined out of class. The unit defining the key function emits the vtable
and RTTI, and classes without one get weak tables where they are constructed or destroyed. The objects link and interoperate
with Clang and GCC objects. A class template can have polymorphic, dependent bases, and each
specialization's table and virtual members are weak, instantiated where the table is used.
Internal-linkage and local classes, specializations for them, virtual bases' tables, `delete` through a virtual destructor and `typeid` are not supported
yet. [#309](https://github.com/yrashk/ycxx/issues/309) · [#1153](https://github.com/yrashk/ycxx/issues/1153) ·
[#1154](https://github.com/yrashk/ycxx/issues/1154) · [#1155](https://github.com/yrashk/ycxx/issues/1155)

Ordinary classes can also declare immediate virtual functions, including pure virtual
declarations and immediate overrides. These declarations contribute to polymorphism
and abstractness. Their definitions need no native symbol or vtable entry, and ordinary
virtuals still dispatch. Evaluated calls to immediate virtual functions remain unsupported.
[#1097](https://github.com/yrashk/ycxx/issues/1097)

**Virtual tables.** On Linux x86-64 and arm64 macOS, a translation unit with the key definition emits the vtable and
RTTI for an ordinary root with one public integral field and two fixed integer virtual
signatures. A peer supplies the second virtual. Both targets also support ordinary
automatic default initialization (`Root root;`) for that shape with an implicit default
constructor, a trivial destructor and no field initializer. The local object's vptr uses the
same table whether the key definition is in this translation unit or a peer. A plain automatic
derived object can also use a table from the same unit or a peer when its public abstract base
has one pure `int f()` and the derived class has one public `int` field and one override. The
unit defining the override out of class emits the derived table and both RTTI descriptors. The
caller can bind the base reference and expose it to the peer. On macOS the base class's RTTI
follows Apple's arm64 convention for non-unique type names.
[#309](https://github.com/yrashk/ycxx/issues/309) · [#650](https://github.com/yrashk/ycxx/issues/650)

Both targets emit all three virtual destructor entries for a fieldless, baseless root when
a peer defines its earlier key function. Complete and base destruction restore the root's
vptr before calling the nonthrowing observer. The deleting entry then uses global sized
`operator delete`. [#136](https://github.com/yrashk/ycxx/issues/136)

On Linux x86-64, an empty out-of-line virtual destructor can own the derived table and RTTI
for a class with one public nonvirtual base and no added fields. The base has one pointer field
and a peer-owned virtual destructor and RTTI. This is the shape of libycxx's fundamental
`type_info` configure probe. [#999](https://github.com/yrashk/ycxx/issues/999)

### Not yet

- The standard library and its headers. On macOS, C headers such as `<stdio.h>` compile without
  warnings and `printf` runs. libycxx's `<cstdio>` is still tracked under [#133](https://github.com/yrashk/ycxx/issues/133).
  `<cmath>` (which `<math.h>` includes) does not compile yet. [#349](https://github.com/yrashk/ycxx/issues/349)
- Native code generation for member-pointer values and general member-pointer expressions.
  [#411](https://github.com/yrashk/ycxx/issues/411)
- 128-bit integers through an ellipsis ([#1247](https://github.com/yrashk/ycxx/issues/1247)),
  and enumerations with a 128-bit underlying type or initializer ([#1176](https://github.com/yrashk/ycxx/issues/1176)).
- Lambdas in default member initializers and default arguments
  ([#338](https://github.com/yrashk/ycxx/issues/338)),
  tuple-like structured bindings, structured bindings to bit-fields or inherited members,
  and inheriting constructors.
- Broader native construction, virtual dispatch and table emission, constructing classes with
  virtual bases ([#1780](https://github.com/yrashk/ycxx/issues/1780)),
  `typeid`, other `dynamic_cast` forms, and virtual destruction for other class shapes.
  [#309](https://github.com/yrashk/ycxx/issues/309) · [#310](https://github.com/yrashk/ycxx/issues/310) ·
  [#294](https://github.com/yrashk/ycxx/issues/294) · [#136](https://github.com/yrashk/ycxx/issues/136)
- Member class templates, and constraints on class
  templates outside the directly named primary case and constraints on members.
- Native throwing beyond the Linux `int` slice, typed and multiple handlers, cleanup during
  source-level unwinding, and unwind discovery in ycxx-linked programs.
  [#89](https://github.com/yrashk/ycxx/issues/89) · [#558](https://github.com/yrashk/ycxx/issues/558)
- Optimization (`-O`) and the extended floating-point types (`std::float16_t`, …).
- Automatic Linux CRT and library selection and general-purpose ELF object interoperability.
  [#390](https://github.com/yrashk/ycxx/issues/390)
- Namespace-scope destruction for x86-64 Linux. [#400](https://github.com/yrashk/ycxx/issues/400)
- Parity between the two native back ends. x86-64 Linux does not yet pass classes with
  floating members by value, trivially copyable classes over 16 bytes as arguments, or x87
  `long double` through an ellipsis. AArch64 macOS does not yet have native `int` throws, unwinding through ycxx
  frames or native array `new`, which x86-64 has. The
  full table is [#639](https://github.com/yrashk/ycxx/issues/639).

### In progress

- Optimizer groundwork includes the bounded linear constraint model, FlatZinc export, and
  reproducible solver builds. The [optimizer experiments](docs/BUILDING.md#optimizer-experiments)
  cover a solver round trip, extraction comparisons, and export timing. Other C++26 projects
  can install or vendor the [YCXX Bench package](packages/ycxx-bench/README.md).
- On x86-64 Linux, `-fycxx-optimize=heuristic` enables unsigned power-of-two division
  rewrites. `-fycxx-optimize=solver` also enables quotient/remainder fusion.
  [Model, validation and tracing](docs/design/optimization.md#93-unsigned-division-on-x86-64).
- Standard headers, starting with `<cstdio>` ([#133](https://github.com/yrashk/ycxx/issues/133)).
  The pinned library work includes scalar type traits in class-template bases and variable
  templates, including triviality and POD queries for non-record types, narrow-character object
  representations, and supported reference-temporary queries
  ([#218](https://github.com/yrashk/ycxx/issues/218), [#1318](https://github.com/yrashk/ycxx/issues/1318)).
- ι: statements and declarations, the C++98/11 core: default arguments, block-scope statics,
  casts and arrays ([#337](https://github.com/yrashk/ycxx/issues/337)).
- `auto` and lambdas ([#278](https://github.com/yrashk/ycxx/issues/278)): placeholder types,
  lambdas, generic lambdas and constexpr lambdas are done; captures by reference in constant
  evaluation wait on the interpreter ([#262](https://github.com/yrashk/ycxx/issues/262)).

- x86-64 ↔ AArch64 back-end parity ([#639](https://github.com/yrashk/ycxx/issues/639)), one
  gap per PR in priority order.

Next come exceptions ([#89](https://github.com/yrashk/ycxx/issues/89)).

## Goals

- **The C++26 working draft as the specification.** Core language ([lex] through [except]),
  preprocessing ([cpp]) and the resolutions of the Core Working Group's issues list.
- **Resident and incremental.** A query-based engine with recorded dependencies, early cutoff
  and futures: an edit costs work proportional to what it changes, not to the size of the
  translation units that include it. Template instantiations, parsed headers and module
  interfaces are shared across translation units.
- **Highly parallel, still deterministic.** Output (objects, diagnostics, their order) is
  bit-identical regardless of thread count or scheduling.
- **The whole loop in one program.** No external assembler, linker or archiver. Targets in order:
  AArch64 Mach-O (macOS), x86-64 ELF (Linux), then AArch64 ELF.
- **Optimization by search, measured against the competition.** Optimized forms are memoized
  and improved while the compiler is idle. The optimizer uses equality saturation, solver-backed
  instruction selection, register allocation and scheduling, and cost models measured on real
  hardware. Every result is verified before use, and builds stay reproducible. A benchmark corpus
  tracks ycxx against Clang and GCC on every commit.
- **Itanium C++ ABI compatible.** Objects link and interoperate with those of Clang and GCC.
- **A drop-in `c++` front.** A thin client accepts the usual command-line interface and forwards
  to the resident compiler, so existing build systems and test suites can drive it. An LSP server
  sits on the same engine.

## Relationship to libycxx

ycxx is written in C++26 against [libycxx](https://github.com/yrashk/libycxx), an independent
C++26 standard library built the same way. libycxx is a git submodule at
[`deps/libycxx`](deps/libycxx). It is also the standard library ycxx ships for the programs it
compiles. Until ycxx can compile itself, it is built with GCC 16 (with reflection and
contracts enabled) and libycxx, and uses as much of C++20–26 as that compiler allows.

## How it is written

ycxx is implemented by AI agents (Claude, directed by the author) from the C++ working draft,
the CWG issues list, WG21 papers, the Itanium C++ ABI, the target architectures' and object
formats' published specifications (Arm and Intel architecture manuals, AAPCS64, the System V
psABI, ELF, Mach-O, DWARF) and cppreference.com. During development the agents have no access to
the sources of other C++ compilers, assemblers or linkers (Clang/LLVM, GCC/binutils, MSVC, EDG,
lld, mold, ld64, Zig's compiler) and do not read their generated code. Compilers are used as
black-box oracles: their outputs and accept/reject behaviour are compared with ycxx's. Their
conformance test suites may be run unmodified as external oracles, and their *test* files read
to triage failures. Nothing from them is copied into this repository.

This is not a clean-room claim in the legal sense. The models the agents run on were trained on
public code that very likely includes those compilers, so no separation from them can be shown,
only that no implementation source was consulted while ycxx was written. A similarity analysis
in the style of libycxx's (`deps/libycxx/docs/similarity/METHOD.md`) is planned. See
[DECISIONS.md §2](DECISIONS.md#2-provenance).

## License

ycxx is licensed under the **Apache License 2.0 with LLVM Exceptions**
(`Apache-2.0 WITH LLVM-exception`). See [LICENSE](LICENSE).
