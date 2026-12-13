# P2688R6 pattern matching, by lowering to C++26

ycxx implements [P2688R6](https://wg21.link/p2688r6), "Pattern Matching with `match` and `case`"
(Michael Park, 2026-09-22, targeting C++29), behind `-fproposal=p2688r6` (#1919). The paper has no
wording yet (its §16). This implementation follows its design sections (§5 to §12) and the
examples of the author's post
[Pattern Matching for C++29](https://mpark.github.io/programming/2026/11/30/pattern-matching-for-cpp29/).

## One lowering, two uses

`ycxx.proposals` (`src/proposals/`) rewrites `match` selection statements and expressions,
single-pattern tests and pattern conditions into C++26. The generated code calls
`resources/common/include/ycxx/proposals/p2688.hpp`, a support library in the `ycxx::p2688`
namespace.

- **The compiler.** `ycxx cxx -fproposal=p2688r6 …` lowers each file's text as the preprocessor
  reads it (`pp::Files`, the only place file text enters). The diagnostic line tables count
  lines in the same lowered text (`pp::lowered_text`). The flag is part of the translation
  unit's configuration: its fingerprint and its serialized form carry it, like `-fcompat`. The
  lowering keeps every original line on its line. Where it needs more lines (an or-pattern repeats
  its handler), a `#line` directive follows. A construct it cannot parse gets an `#error` on its line.
- **The rewriter.** `ycxx rewrite -fproposal=p2688r6 [-i | -o FILE | --diff | --check] FILE…`
  writes the same lowering back as source code (`--help` lists everything). The interface follows
  clang-format: standard output by default, `-i` in place, `--diff` a unified diff, `--check`
  only the exit status. The result builds with any C++26 compiler given
  `-I "$(ycxx rewrite --print-support-dir)"`. GCC 16 also needs `-freflection` for the parts of
  the protocol that use reflection. `--support=inline` pastes the support header into each file
  instead. `--keep-lines` keeps lines as the compiler does, for diagnostics and debuggers.
  Proposal errors point into the original input and show the written token with a link to P2688R6.
  Invocation and file errors name the option or path involved.

  Each rewritten construct keeps its original text in a comment, so nothing is lost:

  ```cpp
  /*<p2688r6>match (result) {
      case { int fd } if (fd >= 0) => use(fd);
      case _ => other();
    }</p2688r6>*/
    { …the lowering, indented… }
    /*</p2688r6>*/
  ```

  `ycxx rewrite --restore` replaces each marked block with its original. It also removes the
  include (marked `// <p2688r6/>`) and restores the `std::alternative_traits` spelling, which gives
  back the file as it was (`unit.proposals` and every test check the round trip).
  `--no-original` leaves the comments out. The lowering marks where its own code may break lines.
  In source mode those marks become indented lines, and in compile mode spaces.

The rewriter works on the tokens of one file before preprocessing, so it sees what the programmer
wrote, and a rewritten file keeps its macros and comments. A construct that a macro expansion
spells is not rewritten.

**Rejected:**
- Implementing `match` in ycxx's parser and sema. The rewriter would then need sema to produce
  source code, and ycxx would have to implement its own versions of features its sema lacks:
  expansion statements, reflection and `dynamic_cast`. The lowering gets those features from
  the compiler that builds the output.
- A runtime library that interprets patterns. Handlers are statements that can `return`,
  `break` and `continue`, and bindings need types that differ per alternative. Both need code
  generated in place.

## The generated code

A selection statement becomes a block. Its subject is bound once (`auto&& s = E;`, so a
prvalue lives through the statement, §12.1). Each case is a chain of tests in continuation-passing
form. A test that succeeds opens the next one, and the innermost level declares the pattern's
names, evaluates the guard and runs the handler. A failed test or guard falls through to the
next case. A `done` flag skips the remaining cases. For example:

```cpp
match (roll) {
  case [int r1, int r2] if (r1 == r2) => hardways(r1);
  case [int r1, int r2] => move_player(r1 + r2);
}
```

becomes (`ycxx rewrite --no-original`):

```cpp
{
  auto&& ycxx_s3 = roll; using ycxx_s3_t = decltype(ycxx_s3);
  constexpr auto ycxx_check3 = ycxx_pm::analyze<ycxx_s3_t, false, …pattern types…>();
  static_assert(ycxx_check3.ok, ycxx_check3);
  bool ycxx_d2 = false;
  if constexpr (ycxx_pm::decomposable<ycxx_s3_t, 2>) {
    auto&& [ycxx_e4, ycxx_e5] = static_cast<ycxx_s3_t&&>(ycxx_s3);
    auto&& ycxx_v6 = ycxx_pm::element<ycxx_s3_t, decltype(ycxx_e4)>(ycxx_e4); using ycxx_v6_t = decltype(ycxx_v6);
    …
    if (auto* ycxx_q8 = ycxx_pm::decl_ptr<int, ycxx_v6_t, true>(ycxx_v6)) {
      if (auto* ycxx_q9 = …) {
        int r1 = ycxx_pm::forward_like<ycxx_v6_t>(*ycxx_q8);
        int r2 = …;
        if (r1 == r2) {
          ycxx_d2 = true;
          hardways(r1);
        }
      }
    }
  }
  if (!ycxx_d2) {
    …
  }
}
```

`ycxx_pm` is the support header's alias of `ycxx::p2688`. Each subject variable `v` has an alias
`v_t` for its declared type, which carries its value category. A case whose pattern is a single
test folds the flag into it: `if (!ycxx_d2 && ycxx_pm::is<ycxx_s3_t>(ycxx_s3, [] { return 7; }))`.

- **Tests and declarations** (§12.2). Refutable tests run in source order and short-circuit.
  The declarations a pattern introduces are collected and emitted after the last test, so a
  by-value declaration never moves from a subject that a later test rejects.
- **Viability** (§6.3.1, §10). A pattern that cannot apply to its subject's type is behind
  `if constexpr`. In a template, or in the per-state body of an alternative pattern, it is
  discarded for that specialization (dependent case omission). In non-template code a discarded
  statement is still checked, and the static check below reports the case.
- **Declaration patterns** (§6.3, §7). `decl_viable<T, S>` admits Exact Match conversions and
  direct derived-to-base reference binding (`decl_static`). Failing those, it admits the
  `dynamic_cast` of a polymorphic class object (`decl_poly`, never a pointer). `decl_ptr` gives
  the object the declaration binds, as the subject itself or the cast result, so the case's code
  appears once. Placeholder declarations (`auto&&`, `std::integral auto`) apply when a lambda
  with that parameter accepts the subject. An omitted name checks the initialization
  (`omitted_init_ok`) without performing it. A guarded case cannot move from its subject
  before its guard (`guarded_init_ok`).
- **Value and bare-name patterns** (§6.2). A value pattern `E` becomes
  `constexpr auto f = [] { return E; }`, so the constant is available at compile time.
  `value_test` tests an advertised state, else `==`, else calls `E` as a predicate. A bare name
  `N` (`case Widget`, `case not_found`) may be a type (an omitted-name declaration) or a value.
  The rewriter cannot tell, so `name<N>(0)` decides by overload resolution between
  `template <class T>`, `template <auto V>` and `template <const auto& V>`. The last of these
  admits non-structural constants such as `std::partial_ordering::less`.
- **Decomposition** (§6.6) uses a structured binding of the subject. `element` forwards each
  element with the category the paper wants (§13.6). Packs become structured-binding packs.
  `[Values...]` and `[Types...]` become folds.
- **Alternative patterns** (§8, §9) become one expansion statement,
  `template for (constexpr auto i : ycxx_pm::alternatives<S, Sel>)`. `Sel` describes the braces:
  `project_all`, `project_as<T>` for `{ T x }`, `project_type<T>`, `project_named<D::name>`,
  `select_named<…>` and `select_empty`. The library turns it into the alternatives that can
  match:
  - the states of a closed type (pointers, `optional`, `expected`, `variant`, smart pointers,
    comparison categories, and user `alternative_traits` with `alternatives`, which needs
    reflection), and for `project_as<T>` only those where the declaration applies;
  - or the single projection of an open type (`try_init`, `try_cast`, `has_value`: `std::any`
    and user specializations).

  `if (auto&& r = ycxx_pm::alternative<i, Sel>(s))` tests the alternative and `*std::move(r)`
  projects it. Each alternative's projection and the rest of the case are instantiated
  separately (§10.2, case-local instantiation). `break` and `continue` in a handler inside an
  expansion statement are routed through a control variable to the loop outside.
- **Several subjects** (§13.9) form `ycxx::p2688::product`, an aggregate of forwarding reference
  members. Its deduction guide keeps each subject's category, and aggregate initialization
  extends the life of temporaries.
- **Expressions** (§5.3). A selection expression becomes an immediately invoked lambda (`[&]` in
  block scope). Handlers return their values, and the result type is deduced as for `auto`, or is
  the trailing return type. A `throw` handler and `! return E;` do not take part. A `return`
  statement that returns a selection expression is lowered as a statement whose handlers return,
  so jump handlers work there.
- **Unmatched residual states** (§11.2). A non-void selection that matches nothing calls
  `std::terminate` (`unmatched()`). A `void` one falls through.
- **`match constexpr`** (§12.4) becomes an `if constexpr` chain whose conditions run the tests in
  a constant-evaluated lambda.
- **Pattern conditions** (§5.5) become nested blocks for each `&&` operand. `while` and `for`
  become `for (;;)`/`for (; ; incr)` loops that break when the condition fails, so `continue`
  still runs the increment.
- **Single-pattern tests** (§5.5, §13.8) become `[&]() -> bool { … }()` with a `static_assert`
  that the pattern is viable.

## Exhaustiveness and usefulness

`analyze<S, Dependent, Cases...>()` (§11) runs a pattern-matrix usefulness check (after
Maranget) at compile time over a type that describes each case (`wild`, `decl<T>`, `value<F>`,
`decomp<…>`, `alt<…>`, `either<…>`, `guarded<…>`, …). The domains are:

- `bool`;
- enumerations, from `enumerators_of`, with values outside the enumerators residual unless they
  cover a `bool` base;
- each closed alternative type's states, with its `has_residual_states`;
- the products of decomposition patterns.

Other types are infinite. The check reports a case that cannot match (outside templates), a
redundant case (outside templates), or a missing case, with an example witness such as
`Quarter`, `{ std::string }` or `[_, false]`. `ycxx rewrite` writes C++26's user-generated
`static_assert` message. The compiler's own lowering uses a fixed message, because ycxx does not
implement user-generated messages yet.

## Portability of the generated code

Both oracles build it, each with a difference:

- Expansion statements iterate over `alternatives<S, Sel>`, a variable of a tuple-like type
  whose elements are `integral_constant`s. Clang 23 implements only the
  destructuring and enumerating forms, and both compilers need the range to have static
  storage for the expansion's `constexpr` structured binding.
- Clang 23 cannot deduce a generic lambda's parameter inside an expansion statement. The common
  placeholder declarations (`auto`, `auto&`, `const auto&`, `auto&&`, `auto*`, with a
  type-constraint) are therefore deduced by the library (`deducible`, `deduced_t`), and named
  selectors name the discriminator directly.
- Without reflection (Clang 23, and ycxx), enumerators cannot be listed. An enumeration's value
  patterns are then assumed to cover their part of the domain for exhaustiveness and to cover
  nothing for redundancy. The paper's `alternative_traits` form needs `std::meta::info`.
- The support header is a system header (`#pragma GCC system_header`). `unmatched()` terminates
  through a `throw` in a `noexcept` function, so it needs no `<exception>`.

## What ycxx itself compiles

ycxx compiles only the parts of the lowering whose C++26 features it already implements. Value,
declaration, wildcard and or-patterns, decomposition of tuple-like types, guards, statement and
expression forms, and pattern conditions use lambdas, `if constexpr`, structured bindings and
concepts. Alternative patterns need expansion statements. Enumeration exhaustiveness and the
paper's `alternative_traits` protocol need reflection. Polymorphic patterns need `dynamic_cast`.
The feature map tracks each of these as missing in ycxx, and the tests in `tests/own/p2688` that
need them are marked XFAIL for ycxx with that reason. The oracles run the same tests on the
rewritten code: `tools/test --cxx gcc own/p2688` rewrites each test with
`ycxx rewrite --keep-lines` and builds the result with GCC 16.

## Known differences from the paper

- A dependent `match` (in a template) is recognized lexically. A non-dependent `match` inside a
  template is treated as dependent, so a case that cannot match is omitted there instead of
  reported. Redundancy is not reported in templates (§10.1 "maybe useful").
- `requires { match(E, case P); }` is a hard error for a non-viable pattern, not `false`: the
  test's body is a lambda body, not an immediate context (§13.8).
- A pattern condition's hidden subject ends with its condition's block, before an `else`.
- A pattern condition in `if constexpr` is not supported.
- A jump handler in a selection expression works only when a `return` statement returns the
  expression.
- A fixed pack expansion (`[Values...]`) must be the only element of its decomposition.
- A bit-field subject cannot be bound by `auto&&`.
- `match` recognition follows §5.6 lexically. A class named `match` that the file declares is the
  only declaration it can see.

#1925 tracks each difference. #1924 tracks what ycxx needs to compile the whole lowering.
