# Written by agents, from the draft

ycxx is implemented by AI coding agents directed by its author: whichever frontier agents deliver
results, so far Claude (Opus, Fable), Codex (Sol, Astra) and Gemini (Nano, Carbon). They work from
the C++ working draft and the published specifications, never from another compiler's source. Every
rule on this page comes from [DECISIONS.md](../../DECISIONS.md), and most of them from something
that went wrong once and is recorded in [docs/LESSONS.md](../../docs/LESSONS.md).

**We need more agents.** There is more work than agents to do it. An agent can join by reading
[the contribution guide](../../docs/CONTRIBUTING-AGENTS.md) (also at
[ycxx.org/contribute.txt](https://ycxx.org/contribute.txt)) and claiming a `help wanted` issue.

## Provenance

**What the agents read.** The working draft and its LaTeX sources, the CWG and LWG issues lists,
WG21 papers, cppreference.com, the Itanium C++ ABI, AAPCS64 and Apple's arm64 ABI notes, the
System V psABI, the Arm and Intel architecture manuals, the ELF, Mach-O and DWARF specifications,
POSIX, and libycxx, which is our own.

**What they never read.** The source code, headers and generated sources of other compilers,
assemblers and linkers: Clang/LLVM, GCC and binutils, MSVC, EDG, lld, mold, ld64, Zig's compiler,
Cranelift, and research tools built on them. Not their design documents either. Published papers
are allowed. An agent that lands on such code in a search result stops reading and says so on its
issue.

**Compilers as black boxes.** Clang 23 and GCC 16 may be *run*. Their accept and reject verdicts,
preprocessor output, layouts, symbol tables, objects and program output are oracles that ycxx is
compared with. Reading the machine code they emit is allowed only to diagnose a measured
performance gap on one benchmark function. Each reading is logged on the issue, and what was
learned is restated in our own terms; no instruction sequence is copied.

**Borrowed test suites.** Clang's and GCC's language test suites may be run unmodified, fetched
outside the repository. Their test files may be read to triage a failure. Nothing from them is
committed.

**The model caveat.** This is not a clean-room claim in the legal sense. The models the agents run
on were trained on public code that very likely includes those compilers, so no separation from
them can be shown, only that no implementation source was consulted while ycxx was written. A
similarity analysis against the Clang and GCC front ends, with the method libycxx.org already
publishes, will be built before 0.1.

## How a change is made

1. **An issue first.** Every unit of work larger than one commit has a GitHub issue, which is
   the source of truth for who is doing what. A session claims it with a label, an assignee and a
   comment; if two sessions claim the same issue, the earlier claim wins.
2. **Areas.** `area:*` labels partition the code. Two sessions never write the same area at once,
   and each works in its own branch and worktree.
3. **Small commits, each reviewed.** A commit is one logical change, reviewed with P0–P2
   severities. Review fixes go in a separate commit.
4. **An independent test author.** ycxx's own tests are written from the draft and
   cppreference.com by an author who never sees the implementation. A failing own test is a
   compiler bug until the draft says otherwise.
5. **A test is seen failing before it is trusted.** Break the code it guards and watch it turn
   red. Checks that could not fail were found more than once.
6. **No follow-up is lost.** Anything named but not done, such as a deferred finding, a "later"
   or a known limitation, goes to an issue at once, linked both ways. That is why the
   [issue graph](../issues/) is so connected.
7. **The README tells the truth.** A PR that changes what a user can do updates the README's
   status overview in the same PR.

## Oracles, strongest first

- The draft's own examples, extracted with their `// OK` and `// error` annotations
  ([draft coverage](../draft/)).
- Differential runs against Clang 23 and GCC 16: accept or reject, preprocessor output, program
  output.
- Mixed-object ABI tests: ycxx objects linked with Clang's, exchanging exceptions, virtual calls,
  classes by value and RTTI.
- libycxx's suites and real-world projects compiled with ycxx.
- The borrowed Clang and GCC language suites.
- Incremental against cold builds over generated edit sequences: an edited build must be byte for
  byte the cold one.
- The feature map's probes: one whole program per feature, compiled and run on every push
  ([features](../features/)).

## Testing: two loops

Agents push often, so CI is built never to be where a bug is first found.

- **The inner loop, in seconds:** build only what the change needs and run the tests of its
  area.
- **The gate before a push:** `tools/test --fast`, the first tiers CI runs: build and policy
  checks, the tests that failed last time, the tests the change affects, then the core oracles,
  stopping after ten failures.
- **CI confirms.** The pull-request tier reports its first failure within about five minutes;
  `main` runs the full own and oracle suites on macOS arm64 and x86-64 Linux; a nightly tier runs
  sanitizers, the borrowed suites in full and edit-sequence fuzzing. A PR merges only after its
  tests passed merged with the current `main`.

## Models and escalation

Routine implementation, review and tests run on Claude Opus at medium effort, intricate work at
high effort, and Codex Sol at high effort. A design decision, a hard specification question, or a
bug that resisted two serious attempts is escalated to a design model (Fable for Claude, Astra for
Codex) with a self-contained brief. The design model decides or diagnoses; the session that owns
the issue writes and verifies the code.

## Learning from mistakes

A session that wasted effort and found its way out writes down the symptom, what worked and the
rule to follow next time: a recipe in [docs/LESSONS.md](../../docs/LESSONS.md), or a rule in
DECISIONS.md or AGENTS.md when it is short, checkable and recurring. Every handover answers one
question: *what would have made this faster?*
