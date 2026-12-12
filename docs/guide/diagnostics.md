# Compiler diagnostics

A ycxx report starts with the problem in a single line. The excerpt underlines the code that
caused it. Related notes point to other places that explain the failure, such as a declaration,
a previous use, or the call that instantiated a template. When ycxx can verify an edit, it gives
a fix with a location. When a repair depends on your intent, it describes the choices.

## Read the location and the repair

This class definition needs a semicolon. The caret marks the closing brace. The insertion
location is one column later, so an editor can apply the same fix to the document version it
checked.

```text
record.cpp:1:28: error: expected ';'
  1 | struct Record { int value; }
    |                            ^
help: insert ';' at record.cpp:1:29
see: C++ working draft [dcl.pre] (https://eel.is/c++draft/dcl.pre)
```

A location can also name a command, an option, a target, or an object file. For example,
`ycxx build appp` can point to the declaration of `app` and suggest its spelling. When a dependency
is written in the manifest, the report can mark the name itself.

```text
build.ycxx:3:13: error: unknown target 'libary'
  3 |     deps = ["libary"]
    |             ^~~~~~~~
build.ycxx:6:5: note: this target is declared here
  6 |     "library" {
    |     ^~~~~~~~~
help: did you mean 'library'?
```

[Project builds and target selection](projects.md)

A tuning profile error marks the JSON value or member that failed validation. The note
names its path in the file, using zero-based array indices.

```text
division.tuning.json:12:29: error: expected "select-strategy"
note: in tuning profile field /rules/0/action/kind
```

[Compiler tuning](tuning.md#keep-and-refresh-a-profile)

## Follow template failures to your code

Start with the failing expression, then follow the instantiation notes to the call you wrote.
Here, `send_all(Request{})` requires `Mailbox::send<Request>`, whose body tries to call a member
that `Request` does not have.

```text
./member.hpp:2:54: error: no member named 'count' in 'Request'
  2 |   template<class T> int send(T value) { return value.count(); }
    |                                                      ^~~~~
member.hpp:4:50: note: instantiation of 'Mailbox::send<::Request>' required here
  4 | template<class T> int send_all(T value) { return Mailbox{}.send(value); }
    |                                                  ^~~~~~~~~~~~~~~~~~~~~
member.cpp:3:20: note: instantiation of 'send_all<::Request>' required here
  3 | int run() { return send_all(Request{}); }
    |                    ^~~~~~~~~~~~~~~~~~~
```

Long chains can omit intermediate sites while retaining the outermost call. For a failed
overload, candidate notes can explain the relevant deduction, conversion, or constraint. When
class template argument deduction rejects an initializer such as `Pair conflicting(1, 'x')`,
look for the note on the constructor or explicit guide. Here `Pair(T, T)` needs both arguments
to deduce the same type, and the note identifies `int` and `char` as the conflicting deductions.
[Template support](templates.md) · [C++ working draft [temp.inst]](https://eel.is/c++draft/temp.inst) · [C++ working draft [over.match.class.deduct]](https://eel.is/c++draft/over.match.class.deduct)

## Read YCXX Policies reports

With `-fcheck-policies`, an ownership report can point to the earlier consumption that explains
why a resource may already be gone. When a return or exception can leave a linear obligation
unfinished, the report points to the exit or throwing operation and shows where the resource
was initialized. Consume or transfer the resource before leaving the scope. Move fallible work
before acquisition or after consumption when its ordering permits it.

```text
exception.cpp:7:3: error: this operation can throw while linear resource 'tx' is still live
  7 |   log_progress();
    |   ^~~~~~~~~~~~~~
exception.cpp:6:8: note: linear resource 'tx' is initialized here
  6 |   auto tx = begin();
    |        ^~~~~~~~~~~~
help: move the potentially throwing operation before acquiring or after consuming the resource, or use a non-throwing operation
see: C++ working draft [except.spec] (https://eel.is/c++draft/except.spec)
```

An effect report can name the effect and say how many uses the contract allows per call. If a
called function supplies no finite limit, the report can show both the caller's limit and the
callee's declaration.

```text
missing-limit.cpp:3:10: error: contract allows at most 1 use of effect 'Send' per call, but 'send' declares no limit for this effect
  3 |   return send(n);
    |          ^~~~~~~
missing-limit.cpp:2:3: note: the limit comes from this effect contract
  2 | [[=fx::contract<One>{}]] int run(int n) noexcept {
    |   ^
uncapped.hpp:6:3: note: the called function's contract lists this effect without a per-call limit
  6 | [[=fx::trusted_contract<Unbounded>{}]] int send(int) noexcept;
    |   ^
help: declare a finite limit on the called function if it can guarantee one, or call a bounded alternative
```

[Checking YCXX Policies and setting up your editor](editors.md)

## Choose a reporting view

- **Terminal.** A real terminal highlights errors and their underlines in red, warnings in yellow,
  related notes in cyan, and help in green. The text identifies each part. For compiler
  invocations, use `-fno-color-diagnostics` or `NO_COLOR` for unstyled output, or
  `-fdiagnostics-plain-output` to request the headline alone.
- **Editor.** `ycxx lsp` publishes a range, related locations and a diagnostic code when available.
  Versioned code actions let the editor apply verified edits to the text the compiler checked.
- **Interactive engine trace.** Add `--trace-engine=interactive` to a compile or build. Press
  `x` to move to an error and read the owning step's report in color. With `ycxx cxx -E`,
  select the `Preprocess` error to see the failed source file's diagnostics together.
- **JSON trace.** Use `--trace-engine=json` for machine-readable events. For a compiler
  invocation, find the result by its `exit_status` field and the origin by `error_here`.
  JSON trace reports use plain diagnostic text.
  [Engine trace format](../TRACE.md)

## Write and review a diagnostic

- **Name the cause in the headline.** Identify the entity and the failed operation or rule. Use
  counts and units the reader can act on, such as “at most 1 use per call.”
- **Put each fact where it belongs.** Underline the smallest written span that explains the
  primary error. Give a related declaration, argument, or earlier use its own note and range.
  When a failure has no source location, name the relevant invocation or input.
- **Keep template evidence readable.** Show the failing requirement, deduction, or conversion
  when it is known. Add concrete bindings and the instantiation sites that help the reader reach
  their code. Omit repeated reports of the same failure and keep unrelated errors visible.
- **Offer a repair the reader can trust.** Provide an exact edit when it can be verified. For
  choices that depend on intent, explain the options. Cite the C++ working draft by stable clause
  name when the rule helps explain the result.
- **Check the delivery paths.** Use a small regression that checks the cause, ranges, related
  evidence, and help. Exercise cold and resident runs when caching matters, editor ranges after
  an edit, JSON at the error's origin, and ANSI output on a real terminal and interactive trace
  where applicable.

[Shared diagnostics implementation](../design/diagnostics.md) ·
[Reporting coverage and remaining gaps](https://github.com/yrashk/ycxx/issues/2196)
