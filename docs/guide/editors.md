# Editors and policies

This guide covers the ycxx language server for editors and the opt-in YCXX Policies checks.

## Editor support

`ycxx lsp` is a language server. It:

- reports ycxx's errors as you type, including those in the headers a file includes
- goes to the definition of a name used in a function body

It works through the [daemon](./resident.md), without unsaved text ever reaching a build. Each
file is checked with the flags of its last build, or else with its line in the project's
`compile_commands.json`.

Compiler diagnostics include source ranges and related declarations or failed requirements when
available. The language server takes those locations from the same source snapshot as the
compiler, including unsaved buffers.

Editors that support versioned code actions can apply a quick fix when the compiler has a
verified insertion. For example, select **Insert ';'** on a class missing its final semicolon.
The editor applies the change to the document version that produced the diagnostic.
[#2221](https://github.com/yrashk/ycxx/issues/2221)

## Check YCXX Policies

Opt in with `-fcheck-policies` in a syntax check or a build, for any target: arm64 macOS, x86-64
Linux or AArch64 Linux. YCXX:

- checks registered resource policies across branches and loops
- ends shared borrows after their last reachable use
- verifies declared effects and per-call limits across direct calls in checked sources and
  explicit objects
- shows the earlier use of a consumed resource and explains per-call effect limits, with the
  contract and contributing calls where available. If a called function supplies no finite limit,
  the diagnostic points to that declaration too.

A checked shared borrow needs a stable owner. Bind a `const` reference to a live named owner or
to a local shared reference already bound to that owner. Give a temporary result a local owner
before borrowing it. If a condition selects the owner, put the borrow and its use inside the
corresponding branch. A declaration like `const Permit& view = view;` names the reference being
declared, even if an outer reference has the same name.

A parameter that transfers ownership into a checked function takes the registered resource by
value. To inspect a caller's resource through a reference, use a registered observer. Keep local
borrows inside the function and return a non-resource value, such as an integer copied by an
observer. Use a registered factory when the function's purpose is to issue a new resource.

To borrow an owner stored in a fixed array, write an in-bounds integer literal at each index in
the owner path. Choose among elements with a branch, then use the selected element's literal
index inside that branch. This lets the checker track each element's lifetime independently.

A checked call requires a declared effect contract on the function it calls. The caller must
permit every effect listed by that contract. If a call fails this check, the diagnostic shows the
call and points to the contracts that establish the obligation. When the call goes through a
scoped handler, it also points to the argument that selected the handler's implementation.
In checked code, construct the local handler with a directly named function and call
`handler.perform(...)` on that variable. The checker needs the named function's effect contract.
If a handler is used through an alias, the diagnostic shows both the use and the original binding.

For a checked link, compile each explicit object with `-fcheck-policies` as well.
If verification fails, the diagnostic names the object with missing or invalid evidence,
or identifies the requiring object and the provider whose contract differs. Use the reported
link mode when deciding whether to rebuild the objects or use a different link invocation.

The standalone C++20 package provides these for GCC and Clang builds:

- runtime ownership guards
- scoped capability tokens
- effect budgets
- scoped handlers

YCXX shows the values used by a failed capability constraint next to its source expression.
`Required = 0` means the request is empty. When the report shows both `Granted` and `Required`,
each requested bit must also appear in the granted mask.

See the [YCXX Policies package](../../packages/ycxx-policies/README.md).

### Resolve checked-link effect conflicts

`fx::contract<Effects>` requires YCXX to check the function definition against the declared
effects. A caller that uses `fx::trusted_contract<Effects>` relies on that bound as a promise.
For a verified contract on an externally linked function, put the contract on the declaration
and provide one non-inline definition among the checked source files. If the definition lives
in another file, include that file in the checked invocation.

When checked objects disagree about the same function, the link report names both objects and
says whether the conflicting object records a verified guarantee or requires a verified definition.

Use the same function declaration and verified contract in the callers and provider, then
rebuild the objects with `-fcheck-policies`. If callers intentionally trust an external adapter,
give them the same function declaration and trusted contract, including the effects and their
per-call limits.

### Declare ownership with annotations

Applications can compose typed C++ declarations and reflection annotations. Place
`resource_mode::affine` or `resource_mode::linear` on the class that owns the resource.
An affine resource can be consumed at most once. A linear resource must be consumed or
transferred along every checked path.

Place `move_constructor::transfers` on an affine or linear class whose move constructor
transfers ownership.
For functions, choose `operation::creates`, `operation::observes`, `operation::consumes`,
`operation::transfers`, or `operation::verified_observes` to match the function's contract.

### Declare per-call effect limits

In an effect set, `fx::at_most<Send, 1>` allows one `Send` per call and a bare `Send` allows
unlimited uses. Choose one limit per effect. Repeating the same entry gives the same limit.
