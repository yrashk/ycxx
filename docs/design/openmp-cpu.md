# OpenMP 6.1 on the CPU

Design issue [#2721](https://github.com/yrashk/ycxx/issues/2721). The baseline is the November
2026 [OpenMP 6.1 specification](https://www.openmp.org/spec-html/6.1/openmp.html). The
[first CPU implementation](https://github.com/yrashk/ycxx/issues/2722) targets hosted x86-64
Linux and supports ordinary non-template free functions. [CPU coverage](openmp-host-coverage.md)
and host parity are tracked by [#2723](https://github.com/yrashk/ycxx/issues/2723) and
[#659](https://github.com/yrashk/ycxx/issues/659). Device compilation and mapping are the
[offload design](https://github.com/yrashk/ycxx/issues/2724).

On a native x86-64 Linux build, enable the CPU slice when compiling OpenMP source and
when linking the executable. For example, `ycxx cxx -fopenmp=experimental sum.cpp -o sum`
builds a hosted program, and `OMP_NUM_THREADS=4 ./sum` requests a four-thread team. The
driver selects `libycxx-openmp.a` from the target runtime files. The archive uses POSIX
threads and also links with `-nostdlib++`.

## Mode and front end

1. Use `-fopenmp=experimental` to select the partial CPU implementation. The default mode uses
   ordinary C++ pragma and attribute handling. `-fno-openmp` restores the default. The option
   flows through `pp::Config`, its fingerprint, source serialization, the daemon and the options
   forwarded by the client's syntax checks. Reserve `-fopenmp` and the `_OPENMP` macro for the
   advertised support level. Section 5.3 assigns `_OPENMP=202611` to an implementation that
   supports the November 2026 specification. The experimental mode leaves it undefined.
   [Conditional compilation](https://www.openmp.org/spec-html/6.1/openmpse23.html)
2. Normalize `#pragma omp` and `_Pragma("omp …")` at their encounter in preprocessing. Expand
   the directive specification against the current macro table and record those lookups through
   the regular preprocessing dependencies. Retain the directive's location and the source or
   expansion locations of its operands. `-E` renders the expanded directive as a pragma.
   [Directive format](https://www.openmp.org/spec-html/6.1/openmpse21.html)
3. Carry a dedicated directive token with its payload to the parser when the mode is enabled.
   Its hash covers the kinds and spellings of the expanded tokens. Its placement in the body
   token stream determines the associated statement. The item splitter counts it as one token
   and treats the contents of the directive as opaque. The enclosing item's body identity
   therefore changes on an effective clause edit even when every ordinary C++ token is equal.
   Source locations follow the existing diagnostic and debug maps independently of code identity.
   [Item identity](ast.md) · [Per-function queries](../../src/pipeline/back.cppm)
4. Parse the directive at statement entry, reusing the existing C++ `for` parser for the
   associated statement. Sema checks the canonical loop shape before producing a typed OpenMP
   node. Initially accept `parallel for` with explicit `schedule(static)`
   and one `reduction(+:name)`. The loop declares an `int` initialized to zero, uses `i < bound`
   with an invariant local `int` or an `int` literal, and increments by one. Sema binds the
   reduction list item in the enclosing scope and checks for a mutable non-volatile local `int`. Use
   resolved local identities to distinguish the private induction variable, the private
   reduction copy and shared enclosing objects. Diagnose unsupported constructs or placement
   in the enabled mode, including recognized OpenMP attribute spellings, at the directive or
   clause. Check the structured-block restrictions, including early exits and jumps that escape
   the region. Diagnose direct writes to the induction variable or loop bound. Direct calls to
   ordinary free functions use the native function ABI. Structured bodies that require exception
   handling or nontrivial lifetime handling remain part of the host conformance work in #2723.
   [Canonical loop form](https://www.openmp.org/spec-html/6.1/openmpsu48.html) ·
   [Compound names and clauses](https://www.openmp.org/spec-html/6.1/openmpse158.html) ·
   [Clause association](https://www.openmp.org/spec-html/6.1/openmpse159.html)

## Worker and runtime

1. Outline from the analyzed body. Sema records the shared references, reduction copy and loop
   inputs. The frontend builds a typed environment and an internal worker definition with its
   own locals. Shared enclosing variables use their original storage through that environment.
   Keep the generated worker in the ordinary `FunctionDef` path used by generated lambda
   members. Its identity is the enclosing entity plus the OpenMP construct ordinal and worker
   kind. The definition includes its typed body, captures and layout dependencies. Each worker
   goes through the normal per-function backend queries. Keep the enclosing item's locations
   for errors and debug information in the worker.
   [Closure emission](closures.md) · [Per-function queries](../../src/pipeline/back.cppm)
2. The host computes the nonnegative trip count from the invariant bound. For a team with
   `p` threads and `n` iterations, thread `r` starts at `r * (n / p) + min(r, n % p)` and
   executes `n / p + (r < n % p)` iterations. Use widened integer arithmetic for the bounds.
   The chunks cover every logical iteration once, with at most one chunk per thread. A worker
   starts its reduction copy at zero, runs its chunk and returns the partial. An empty chunk
   contributes zero. The original accumulator contributes once after the join.
   [Static scheduling](https://www.openmp.org/spec-html/6.1/openmpsu126.html) ·
   [Reduction](https://www.openmp.org/spec-html/6.1/openmpse48.html)
3. Use a ycxx-owned runtime archive with a private C ABI. The first entry point takes the
   environment pointer, a callback `int(void*, unsigned rank, unsigned team_size)` and a pointer
   to the original `int` accumulator. The generated callback has a C-language function type
   matching the runtime declaration ([dcl.link]). Its symbol has internal linkage. Build the
   team with POSIX threads. The archive links alongside libycxx when the program uses that
   standard library.
   The encountering thread is rank zero. Publish the fixed team size before releasing any
   worker. The launch is synchronous and the runtime owns the thread records and partial
   values. Join before reading the original accumulator, folding partials into it in rank
   order and storing the result once. The host environment stays live until the call returns.
   If team creation fails, release any waiting workers without entering user code,
   join them and report a runtime failure. This guarantees each loop executes at most once.
   Use a fixed team for each region, with the request from the encountering task's controls.
   Expose `omp_get_thread_num()` and `omp_get_num_threads()` from the same runtime for
   inspection inside and outside the team.
   [Parallel construct](https://www.openmp.org/spec-html/6.1/openmpse107.html)
4. Compile-only builds emit normal relocatable objects with a reference to the private entry
   point. At the final hosted link, the experimental option selects the runtime archive as an
   ordinary snapshotted linker input. Use the same path for a direct source link and a final link
   of objects from separate compile requests. The runtime follows hostedness, so
   `-nostdlib++` still selects it and `-nostdlib` with this mode is diagnosed at link time.
   Diagnose unsupported native targets explicitly. The implementation uses the existing
   native Linux backend and hosted linker.
   [Hosted linking](linux-hosted-link.md)

## Standalone parallel regions

[#2739](https://github.com/yrashk/ycxx/issues/2739) extends the experimental mode with
`parallel` with a C++ structured body. A standalone region may request the default
team or specify `num_threads` with one positive decimal integer literal. The expanded clause
supplies the request and participates in the body identity. The existing structured-block checks
also reject a `continue` aimed at an enclosing loop. Use the same outlining and shared storage
as the combined loop, including its restrictions on calls and object lifetimes.
[Parallel construct](https://www.openmp.org/spec-html/6.1/openmpse107.html) ·
[Thread count clause](https://www.openmp.org/spec-html/6.1/openmpsu114.html)

The standalone entry point supplies the team request in place of a reduction address. Both
entry points form and join teams through the same runtime code. Each participant's thread-local
state makes rank and team size visible to calls inside the region. The team records its
parallel depth and active depth. Size-one teams increase the parallel depth only. When the
active depth reaches the encountering task's limit, nested entry through a function call
forms a size-one team. The encountering thread restores its enclosing state before returning
from the runtime call.

The compiler's hosted Linux resource directory provides `<omp.h>` with the five supported
team queries. Its C declarations use C linkage and a non-throwing specification in C++.
Verify the header and library from a relocated prefix as well as in the build tree. The
experimental host coverage inventory remains under [#2723](https://github.com/yrashk/ycxx/issues/2723).
[Parallel region support routines](https://www.openmp.org/spec-html/6.1/openmpch27.html)

## Team controls

[#2741](https://github.com/yrashk/ycxx/issues/2741) initializes the runtime controls once.
The initial task on each encountering thread starts with an independent copy. Accept a
comma-separated list of positive decimal values in `OMP_NUM_THREADS`. A syntactically invalid
list selects the online processor default. Initialize the maximum active level to one for a
single thread count, or to `INT_MAX` for a list with more than one value. A valid nonnegative
`OMP_MAX_ACTIVE_LEVELS` value overrides that default. POSIX resource limits still govern whether
the requested team can form.

The first count belongs to the encountering task. Each generated implicit task inherits the
remaining list when it has multiple entries and retains the last entry thereafter. A standalone
region's single `num_threads` literal overrides only the current request. Each participant
receives its own mutable copy of the inherited first count and active-level limit. The remaining
counts are immutable and shared for the lifetime of the runtime. A participant's setters
affect the teams it encounters. Returning from the region restores the enclosing task's controls.

Expose the current requested count, current active-level limit and supported active-level limit
through `<omp.h>`. Setters ignore arguments outside their documented ranges. When a task requests
an active-level limit below its active depth, use its current active depth as the new limit.
[Inheritance](https://www.openmp.org/spec-html/6.1/openmpse12.html) ·
[Thread-count list](https://www.openmp.org/spec-html/6.1/openmpsu11.html) ·
[Active-level limit](https://www.openmp.org/spec-html/6.1/openmpsu13.html) ·
[Team routines](https://www.openmp.org/spec-html/6.1/openmpch27.html)

## Cyclic static chunks

[#2746](https://github.com/yrashk/ycxx/issues/2746) adds `schedule(static, chunk)` to the
canonical integer reduction loop. Accept one positive decimal `int` literal after expansion.
Store the optional size with the induction variable, reduction variable and invariant upper
bound in the typed loop data. Its value reaches the function body identity and the outlined
worker through that data.

Thread `r` in a team of size `p` starts at `r * chunk`. After processing a chunk, it advances
by `p * chunk`. Use widened integers for both calculations and cap each end at the trip count.
Narrow the start and end only when the start is within the iteration space. Reuse the
per-iteration body lowering so `continue` reaches the next iteration in its chunk. Accumulate
all chunks for a worker into the same private reduction value. The unchunked schedule retains
its contiguous partition. [Static scheduling](https://www.openmp.org/spec-html/6.1/openmpsu126.html)

## Contention groups and dynamic adjustment

[#2747](https://github.com/yrashk/ycxx/issues/2747) gives each host initial thread a
contention group. Nested teams share their enclosing group's budget. The positive numeric
`OMP_THREAD_LIMIT` sets that budget and is exposed by `omp_get_thread_limit`. The default
and fallback are `INT_MAX`. Each team reserves its new workers together under a mutex and
returns that capacity after joining. The encountering thread already occupies one place
in the group. When the budget restricts a request, use the available capacity.

Initialize `omp_get_dynamic` from a case-insensitive `OMP_DYNAMIC` value. The default and
fallback are false. The task-local setter's value carries into child tasks. When dynamic
adjustment is enabled, also cap the request at the number of online processors. An
active-level limit can still force a team of one. Count reservations until their workers
have joined so simultaneous nested launches respect the same budget.
[Thread limits](https://www.openmp.org/spec-html/6.1/openmpsu12.html) ·
[Team size algorithm](https://www.openmp.org/spec-html/6.1/openmpsu113.html) ·
[Dynamic adjustment](https://www.openmp.org/spec-html/6.1/openmpsu10.html)

## Explicit team barriers

[#2748](https://github.com/yrashk/ycxx/issues/2748) recognizes an unassociated `#pragma omp barrier`
with no operands in the supported free functions. A barrier becomes a typed statement and lowers
to an effectful call to the private CPU runtime. The current participant determines the binding
team, including when a barrier is encountered in a function called from a parallel region.
The parser diagnoses a barrier lexically inside the supported worksharing loop.

Each team with more than one thread initializes a reusable POSIX barrier before publishing the
team and destroys it after joining. `pthread_barrier_wait` provides release/acquire synchronization
for each encounter without sharing state across nested teams. The initial thread and a serialized
team are single-thread bindings. Programs must have each participant encounter the same sequence
of barriers. Explicit tasks, cancellation, and OMPT remain host coverage work under #2723.
[Explicit barrier](https://www.openmp.org/spec-html/6.1/openmpsu141.html)

## Explicit parallel data sharing

[#2753](https://github.com/yrashk/ycxx/issues/2753) adds `shared` and `private` identifier
lists to standalone `parallel`. Lists resolve in the encountering scope and can appear in
any order with `num_threads`. The experimental subset uses named automatic objects and
parameters. A `private` item is initially an unqualified `int` object. Giving one object
both attributes is invalid. Repeated names with the same attribute have the same effect
as one name.

[#2794](https://github.com/yrashk/ycxx/issues/2794) applies the same private storage
to automatic `int` list items on a combined `parallel for`. The canonical induction
variable already has private storage, so an explicit entry uses that same object.
Other private names receive separate worker storage and their enclosing objects keep
their values. A reduction item cannot also appear in the private list. Spec mode
accepts an ordinary temporary in both lists because `shared` applies to the enclosing
`parallel` and `private` to the worksharing loop. GCC and Clang modes diagnose that
combination. The supported invariant bound is evaluated before the workers launch
and cannot be a private list item.
[List item privatization](https://www.openmp.org/spec-html/6.1/openmpse35.html) ·
[Clauses on compound constructs](https://www.openmp.org/spec-html/6.1/openmpse159.html)

[#2759](https://github.com/yrashk/ycxx/issues/2759) accepts one explicit `default(shared)` on
standalone `parallel`. It selects the same capture behavior as the implicit default. Explicit
`private` list items still use the worker's private storage.

The worker accesses a `shared` object through the existing capture of its original storage.
Each implicit task instead begins an independently allocated lifetime for every private
integer, including the encountering thread in a one-thread team. Its initial value is
indeterminate and the original object remains accessible after the region.
[Shared clause](https://www.openmp.org/spec-html/6.1/openmpsu58.html) ·
[Private clause](https://www.openmp.org/spec-html/6.1/openmpsu59.html)

[#2826](https://github.com/yrashk/ycxx/issues/2826) accepts automatic `int`, `float`, and
`double` objects in `firstprivate` on standalone `parallel`. The encountering task
snapshots each referenced value before team launch. Each implicit task initializes its own
object from that snapshot. Aliases established before the region still refer to the enclosing
objects. An item cannot be both firstprivate and shared or private on the same construct.
Clang compatibility mode accepts repeated firstprivate entries for the same item.
[Firstprivate clause](https://www.openmp.org/spec-html/6.1/openmpsu60.html) ·
[List item uniqueness](https://www.openmp.org/spec-html/6.1/openmpsu36.html)

## Worksharing without a reduction

[#2752](https://github.com/yrashk/ycxx/issues/2752) allows the supported canonical `parallel for`
without a reduction clause. Loops with an omitted schedule use the current contiguous static
partition. Explicit `schedule(static)` and `schedule(static, chunk)` retain their ownership rules.
All variants check the same canonical loop form and outline one worker with a private induction
variable. A loop without a reduction uses the team launch already used by standalone `parallel`.
It returns after joining every worker. A loop with an addition reduction still calls the reduction
entry point and combines one private integer per participant.
[Worksharing-loop constructs](https://www.openmp.org/spec-html/6.1/openmpse118.html)

## Parallel-bound standalone loop

[#2859](https://github.com/yrashk/ycxx/issues/2859) lowers `omp loop` with
`bind(parallel)` through the current team's static worksharing path. A loop
closely nested in a plain `parallel` construct inherits that binding. The
binding team completes all iterations at the implied worksharing barrier. The
supported subset reuses private scalar data, induction `lastprivate`, and integer addition reduction.
Explicit `order(concurrent)` follows the same execution rules as the default order.
Spec and GCC modes diagnose direct calls to the OpenMP runtime inside this loop.
[Loop construct](https://www.openmp.org/spec-html/6.1/openmpse120.html) ·
[Bind clause](https://www.openmp.org/spec-html/6.1/openmpsu128.html)

The supported `for` and `parallel for` also accept `order(concurrent)`, including the
`reproducible` and `unconstrained` modifiers. They retain the selected static partition
and enforce the same body restrictions as the parallel-bound `loop`. The compatibility
setting controls the observed direct runtime calls, nested atomics, and a missing
modifier colon.
[Order clause](https://www.openmp.org/spec-html/6.1/openmpse110.html)

## Integer worksharing reduction operators

[#2871](https://github.com/yrashk/ycxx/issues/2871) extends a standalone
worksharing reduction on `int` with multiplication, minimum, and maximum. The
private accumulator starts at one for multiplication, the largest representable
integer for minimum, and the smallest representable integer for maximum. The
binding team's worksharing barrier combines each partial with the original value.
[Implicit reduction identifiers](https://www.openmp.org/spec-html/6.1/openmpse41.html)

[#2875](https://github.com/yrashk/ycxx/issues/2875) uses the same team completion
for unsigned bitwise reductions and `char` logical reductions. The private
identities are all one bits for `&`, zero for `|` and `^`, one for `&&`, and zero
for `||`. Spec and GCC modes apply the character combiner on an empty range.
Clang mode preserves the original character when the range is empty and still
synchronizes the team.

## Predeclared combined-loop indices

[#2775](https://github.com/yrashk/ycxx/issues/2775) accepts a canonical assignment to a predeclared
automatic `int` in a combined loop. Each worker binds the induction variable to its own
storage and the enclosing object retains its value. The spec and Clang modes reject a
`shared` clause on the index. GCC mode accepts it and still privatizes the index. All
modes diagnose a reduction clause on the index.
[Data-sharing attributes](https://www.openmp.org/spec-html/6.1/openmpsu56.html)

## Standalone CPU worksharing

[#2758](https://github.com/yrashk/ycxx/issues/2758) adds `omp for` to the canonical integer
loop subset. Each encountering thread partitions the range using its current rank and team size.
This works both in the body of `parallel` and in a helper called by the team. The encountering
thread allocates its own induction storage and executes its assigned iterations in the same
function. The worksharing region ends at the existing team barrier. The initial slice supports
the default and static schedules and one positive literal chunk size. The iteration variable
may be declared in the loop initializer or refer to an existing automatic `int` assigned zero
there. Its enclosing storage remains available after the worksharing statement.
[Worksharing-loop constructs](https://www.openmp.org/spec-html/6.1/openmpse118.html)

### Standalone integer addition reduction

For `omp for reduction(+:item)`, each implicit task initializes a private integer accumulator
to zero. The compiler preserves the original storage binding and submits its address and the
partial value to `__ycxx_omp_for_reduce_add_int_v1` at the implicit barrier. The clause introduces
an implicit reference in enclosing constructs, including when the loop body omits the variable.

For teams with multiple threads, the first rendezvous publishes the participants' partial values
and original addresses. The primary combines the partials in rank order. Equal original addresses
identify one shared original, which the primary updates once. For private originals, each object
receives the same combined contribution and retains its own starting value. The second rendezvous
publishes the updated values and permits reuse of the participants' storage by the next reduction.
The one-thread case updates directly.
[#2803](https://github.com/yrashk/ycxx/issues/2803) · [Reduction clause](https://www.openmp.org/spec-html/6.1/openmpse48.html)

## Single regions

[#2767](https://github.com/yrashk/ycxx/issues/2767) supports `single` and `single nowait` in the
ordinary-function subset. The implementation-defined selection policy chooses the primary
thread of the current team, including in a helper called from a region. Every participant
joins the implicit team barrier after `single`. Bare `nowait` omits that barrier. The parser
checks direct nesting of worksharing and barrier regions.
[Single construct](https://www.openmp.org/spec-html/6.1/openmpse113.html)

## Combined loop clauses and inequality bounds

[#2760](https://github.com/yrashk/ycxx/issues/2760) exercises combined loops with
`num_threads`, `shared` (including local arrays), and `default(shared)`. The canonical
zero-start, unit-increment loop may use `i != bound` when the bound can be reached.
The team-size literal follows the same rules as standalone `parallel`. The supported
combined form with a requested team size uses the non-reducing runtime entry point.

## Nonnegative starts, inclusive ends and standalone nowait

[#2771](https://github.com/yrashk/ycxx/issues/2771) supports a nonnegative literal start and a
strict or inclusive upper comparison on increasing unit-stride integer loops. Compute the
nonnegative trip count in the widened representation by subtracting the start from the bound
and adding one for an inclusive comparison. Both static partitioners schedule logical
positions. Materialize the private `int` induction value for each visited position after
adding the start. Standalone `for nowait` omits the implied team barrier.
[Canonical loop form](https://www.openmp.org/spec-html/6.1/openmpsu48.html) ·
[Worksharing-loop constructs](https://www.openmp.org/spec-html/6.1/openmpse118.html)

## Host atomic reads and writes

[#2761](https://github.com/yrashk/ycxx/issues/2761) translates `atomic read` and `atomic write`
assignments to the existing native atomic access operations. Ordinary assignment conversion
still applies, and the addressed object must have a supported integral width and alignment.
The fallback order is relaxed. A read can use acquire or sequentially consistent ordering,
and a write can use release or sequentially consistent ordering. For `acq_rel`, spec and
GCC modes use the acquire half of a read and the release half of a write. Clang mode
diagnoses that spelling on both forms, matching the reference probe.
[OpenMP atomic construct](https://www.openmp.org/spec-html/6.1/openmpsu148.html)

At file or namespace scope, `omp requires atomic_default_mem_order` supplies the order
for supported atomic operations that omit an explicit order. Preprocessing tracks the
requirement across expanded directives and includes. Affected atomic tokens carry the
default in their semantic fingerprint so editing a requirement invalidates their cached
bodies. An `acq_rel` default supplies acquire on reads and release on writes. Spec mode
uses relaxed when the selected form cannot accept the configured `acquire` or `release`
order. Compatibility mode controls accepted orders, repeated requirements, and lexical
placement after explicit atomic orders.
[Atomic default memory order](https://www.openmp.org/spec-html/6.1/openmpsu104.html)

## Host atomic integer updates

[#2773](https://github.com/yrashk/ycxx/issues/2773) supports implicit and explicit `atomic update`
for increment, decrement, and compound addition, subtraction and bitwise operations on
native integral storage. Lower each update to a single atomic read-modify-write. A compound
assignment evaluates its right operand before the addressed object, keeping the base-language
sequence. The default order is relaxed. Spec and GCC modes accept all five orders. Clang
mode diagnoses acquire and acquire-release ordering on these updates.
[Atomic structured blocks](https://www.openmp.org/spec-html/6.1/openmpsu47.html) ·
[OpenMP atomic construct](https://www.openmp.org/spec-html/6.1/openmpsu148.html)

The optional atomic `hint` accepts integer literals and named constants in expressions
using addition and bitwise OR. Resolve the names and evaluate the expression using C++
constant evaluation. Spec mode checks the standard hint bits and conflicting pairs.
The GCC and Clang modes accept other nonnegative values as observed in the host tests.
The native atomic operation has identical semantics for each accepted hint.
[Hint clause](https://www.openmp.org/spec-html/6.1/openmpse144.html) ·
[Synchronization hint type](https://www.openmp.org/spec-html/6.1/openmpsu186.html)

## Host floating atomic updates

[#2790](https://github.com/yrashk/ycxx/issues/2790) extends host addition and subtraction
updates to naturally aligned `float` and `double` objects. The frontend retains the
C++ arithmetic type and the position of the accessed object in a simple assignment.
Evaluate the address and non-atomic operand once. Read the old representation with a
relaxed integer atomic load. Compute and convert the new value in the ordinary
floating-point types, then attempt an integer compare-and-exchange with the requested
success order. Use the returned representation for retries with relaxed failure order.
The existing native atomic operations supply ordering and compare the representation
even for NaNs and signed zero.
This path uses the ordinary floating environment. An observable strict floating
environment needs a model for flags raised by unsuccessful CAS attempts. The
frontend currently matches repeated locators by their typed syntax after peeling
parentheses and implicit conversions.
[OpenMP atomic construct](https://www.openmp.org/spec-html/6.1/openmpsu148.html)

## Host critical regions

Each initial pthread owns one contention group through a POSIX thread-specific key.
Nested teams borrow the group and join before the initial thread releases it. The group
owns one unnamed mutex and a list of named mutexes. Compare names by spelling across
translation units. Hold the group mutex for lookup and insertion, then release it before
waiting on the selected mutex. The enter call returns the acquired mutex as an opaque
handle for the leave call. POSIX mutex operations provide the acquire and release
effects. The key destructor frees the group's locks when its initial thread exits.
This uses the existing hosted runtime and retains separate linking under `-nostdlib++`.
The parser rejects direct same-name nesting and invalid hint values. An unnamed
critical region can carry the none hint in spec and GCC modes. Clang mode requires a
name whenever a hint is present. Program-wide hint consistency and indirect nesting
checks remain part of [#2723](https://github.com/yrashk/ycxx/issues/2723).
Design reviewed for [#2784](https://github.com/yrashk/ycxx/issues/2784).
[Critical construct](https://www.openmp.org/spec-html/6.1/openmpse145.html)

## Host simple locks

[#2792](https://github.com/yrashk/ycxx/issues/2792) gives each initialized `omp_lock_t`
an opaque handle to one allocated POSIX mutex. Blocking acquisition uses the mutex
lock, and the test routine tries once and returns one on success or zero on contention.
Unlocking releases the mutex. Destruction tears it down and clears the handle so
the same storage can be initialized again. Initialization hints are advisory and
use the same mutex implementation. The header includes the older hint type alias
used by the pinned OpenMP 5.0 example.

The hosted subset executes each implicit task on its assigned pthread. Extending
locks to migration or explicit task scheduling can replace the private lock state
without changing the public handle. The implementation uses libc and POSIX
threads and links with `-nostdlib++`.
[OpenMP lock routines](https://www.openmp.org/spec-html/6.1/openmpch35.html)

## Host nestable locks

[#2967](https://github.com/yrashk/ycxx/issues/2967) extends the hosted lock routines with
`omp_nest_lock_t`. Each initialized lock stores its owner and an acquisition count.
The owner may acquire it repeatedly. Each release decreases the count, and the last
release makes the lock available. The test routine returns the updated nesting count
on success or zero when another owner holds the lock.

Spec and GCC modes bind ownership to the task. Initialization through `<omp.h>` in Clang
compatibility mode binds it to the executing thread. The lock stores that choice for
all later calls, including calls from other translation units. Hints are advisory.
[OpenMP lock routines](https://www.openmp.org/spec-html/6.1/openmpch35.html)

## Default host allocation

[#2971](https://github.com/yrashk/ycxx/issues/2971) provides `omp_alloc`, `omp_calloc`,
`omp_aligned_alloc`, `omp_aligned_calloc`, and `omp_free` for the default host allocator.
The allocating routines use libc and POSIX aligned allocation. The aligned forms preserve
both the requested alignment and the default C object alignment. The calloc forms reject
an unrepresentable size before allocating and zero the full allocation before returning.
The packaged header exposes the allocator enumeration and the C++ default arguments.
[OpenMP memory-allocation routines](https://www.openmp.org/spec-html/6.1/openmpse248.html)

## Unbraced structured statements

[#2755](https://github.com/yrashk/ycxx/issues/2755) accepts expression, iteration, and selection
statements as the associated body of standalone `parallel`. The C++ substatement parser supplies
the implicit scope. The resulting statement uses the existing OpenMP capture walk and outlining
path. Validation still checks that control flow cannot branch into or out of the structured block.
[Structured blocks](https://www.openmp.org/spec-html/6.1/openmpse32.html)

Block-associated `assume` validates the supported `no_openmp_constructs`,
`no_openmp_routines`, `no_openmp`, and `no_parallelism` clauses and then
lowers the associated block normally. The assumptions are advisory in this
implementation. Compatibility mode controls optional operands and whether
the tested return from the block is accepted.

## Hosted teams and loop binding

Hosted `teams` uses a one-dimensional league and establishes the initial
team number, league size, and nested worker limit for each league member.
The compatibility setting controls how the league and child teams use the
outer thread limit. `distribute` assigns canonical integer iterations to
league members and uses cyclic ownership for literal static chunks.
Generic `loop` can use a teams or thread binding for the supported shapes.

An integral `if` on `parallel` is evaluated at encounter. A false condition
executes a serialized region with the supported inquiry behavior and restores
the enclosing context before continuing.

## Direct function calls

[#2757](https://github.com/yrashk/ycxx/issues/2757) accepts direct calls to supported free
functions whose declarations omit `noexcept`. The worker makes an ordinary native call,
including to symbols defined in another translation unit. A call must honor the OpenMP
structured block restrictions on entry and exit. The compiler still validates the worker's
local objects and control flow using the existing structured block walk.
With exceptions enabled, a potentially throwing call can require the hosted C++ unwind
support. Compiling the caller with `-fno-exceptions` also supports linking the test with
`-nostdlib++`.
[Structured blocks](https://www.openmp.org/spec-html/6.1/openmpse32.html)

## Acceptance

- Run a loop with an odd trip count and a nonzero original accumulator. Record who visits each
  iteration with disjoint writes. A POSIX fixture uses a bounded rendezvous to compare two
  participants' `pthread_t` values while both threads are live. This fails a serial execution
  that supplies different logical ranks. Check one worker, multiple workers, a zero trip count
  and fewer iterations than workers. Exercise both direct link and compile-then-link.
- Check directive and clause diagnostics in cold and resident syntax checks. Exercise a bad
  placement, a noncanonical loop, an escaping statement, an unsupported clause or attribute
  and a directive produced by `_Pragma`. Check that a moved directive reports its current range.
- Change a macro used only in the reduction clause to select another local accumulator. Verify
  the new runtime result and compare the warm artifact to a cold build with the same input.
  Confirm that a neighboring unchanged function reuses its code. Switch the flag for the same
  resident translation unit to exercise the configuration boundary.

The design witness used a hand-written callback and an independently built prototype archive.
GCC 16.2 and Clang 23.1 both ran the logical and physical worker check. A ycxx-compiled caller
linked the prototype through the native Linux linker and ran its two-worker reduction. This
checks the linker and callback ABI before integrating pragma lowering.

## List-free host flush

[#2828](https://github.com/yrashk/ycxx/issues/2828) accepts standalone `flush`
with no order or with `seq_cst`, `acquire`, `release`, or `acq_rel`. It uses the
existing native thread fence with the same order. The default is sequentially
consistent. On x86-64, a sequentially consistent fence emits `mfence`. Acquire
and release orders retain compiler memory ordering and use the ordering the
CPU already provides.
[#2866](https://github.com/yrashk/ycxx/issues/2866) also recognizes a nonempty list
of named objects. The parser resolves the names. The implementation uses the
sequentially consistent fence for this strong flush, as OpenMP permits. GCC and
Clang modes accept a named function in the list. Clang mode warns about and
ignores a parenthesized suffix that follows a memory-order clause.
[Flush construct](https://www.openmp.org/spec-html/6.1/openmpsu149.html)

## Tied tasks and taskwait

[#2829](https://github.com/yrashk/ycxx/issues/2829) outlines tied `task` bodies using
the hosted worker calling convention. It copies automatic `int`, `float`, `double`,
and pointer values in firstprivate storage and retains the addresses of shared
objects. The runtime owns queued capture storage and snapshots the generating task's
control variables. Tasks inside standalone worksharing copy the loop's private index
and private list items unless the task specifies shared storage. An orphaned task outside
a parallel team executes synchronously.

At a bare `taskwait`, the team worker may execute tasks descended from its current
task. The wait finishes when the current task's direct children complete. Team workers at
a barrier may execute any queued tied task in the binding team. The barrier advances only
after every worker arrives and all tasks for that team complete. The implicit barrier at
parallel exit uses the same rule.
[Task construct](https://www.openmp.org/spec-html/6.1/openmpse121.html) ·
[Task scheduling](https://www.openmp.org/spec-html/6.1/openmpse133.html) ·
[Taskwait](https://www.openmp.org/spec-html/6.1/openmpse148.html)

## Taskgroup completion

[#2840](https://github.com/yrashk/ycxx/issues/2840) waits at a bare `taskgroup` exit
for tasks generated in the region and their descendants bound to the same team.
The runtime records each task's group at submission and counts it in each enclosing
group. A group can finish once its own count reaches zero. The enclosing team's barrier
still joins outstanding tasks that belong to the team.
[Taskgroup construct](https://www.openmp.org/spec-html/6.1/openmpse147.html)

## Scalar task dependences

[#2842](https://github.com/yrashk/ycxx/issues/2842) accepts `depend(in: ...)`, `depend(out: ...)`,
and `depend(inout: ...)` on automatic scalar storage in tied tasks. The generating task records the
locations. The team checks earlier unfinished siblings for matching locations and schedules a task
once its predecessors complete. A taskgroup waiter can run an earlier sibling outside the group
when it is needed for the group's progress.
[Depend clause](https://www.openmp.org/spec-html/6.1/openmpsu156.html)

## Blocking taskwait dependences

[#2848](https://github.com/yrashk/ycxx/issues/2848) applies the same scalar locator
matching to a blocking `taskwait depend`. The encountering task obtains the addresses
before waiting. The team waits for matching earlier children and publishes their effects
through the task-queue mutex. The encountering task can resume with unrelated children
still outstanding. The deferrable `nowait` form remains open under #2723.
[Taskwait construct](https://www.openmp.org/spec-html/6.1/openmpse148.html)

Hosted `affinity` on a task validates named objects, elements, and supported
contiguous sections as placement hints. Task readiness continues to follow
its dependencies. For a scalar `mutexinoutset` locator, tied sibling tasks
with matching addresses reserve that locator while running. Ready tasks with
unrelated locators can still run, and matching ordinary input and output
dependencies preserve their required ordering.

## Literal task conditions

[#2851](https://github.com/yrashk/ycxx/issues/2851) accepts `if` with an optional `task:`
modifier and a decimal or boolean literal. A false condition suspends the encountering
task through the generated task's body. The worker first satisfies the earlier sibling
dependences, then executes the tied task on the encountering thread. Tasks generated
inside the body retain their own scheduling policy. A true condition uses ordinary
task scheduling.
[Task construct](https://www.openmp.org/spec-html/6.1/openmpse121.html)

## Final and included tasks

[#2853](https://github.com/yrashk/ycxx/issues/2853) reads a literal or named automatic
integer `final` condition in the encountering task. Bare `final` supplies `true` in
spec mode. The selected final state belongs
to the generated task. An explicit child generated by a final task is final and
included, so the encountering thread executes it before proceeding. `omp_in_final`
queries the current task, which the runtime restores after the callback.

An active nested team starts fresh implicit tasks in all modes. Spec and GCC modes
also start fresh state for serialized teams. Clang mode preserves final state for
an explicit `num_threads(1)` clause or a global thread limit of one. A nested launch
serialized by the active-level limit, the task's default thread request, or a busy
contention group starts fresh implicit state.
[Final clause](https://www.openmp.org/spec-html/6.1/openmpsu127.html)

## Task yield

[#2856](https://github.com/yrashk/ycxx/issues/2856) adds `taskyield` as a scheduling
point. The current worker can run one ready descendant of its current tied task.
The scheduler checks scalar dependences before selecting it and then resumes the
encountering task. Clang mode warns about and ignores parenthesis-led trailing
tokens. [Taskyield construct](https://www.openmp.org/spec-html/6.1/openmpsu135.html)

## Adjacent parallel directives

[#2839](https://github.com/yrashk/ycxx/issues/2839) allows a standalone `parallel` pragma
to associate directly with a following `single`, `masked`, or `for` pragma. The inner
construct uses the team created by the outer region. Its rank selection, loop schedule,
and synchronization follow the same rules as when it appears inside a compound block.
[OpenMP directive syntax](https://www.openmp.org/spec-html/6.1/openmpse21.html)

## Canonical loop unrolling

[#2836](https://github.com/yrashk/ycxx/issues/2836) supports bare, full, and partial
`unroll` for the canonical integer loop forms. Bare unroll uses the original sequential
loop. Full unroll emits one body copy for each constant logical iteration. Partial unroll
uses the stated factor or four by default. It produces an outer group loop with guarded
body copies for the final group. Standalone transformed forms use an index declared in
the loop initializer. The experimental expansion supports up to 1,024 copies along a
nest of transforms. A standalone transform inside a parallel region preserves the team's
ability to synchronize between logical iterations.

Worksharing can consume the groups produced by partial unroll. Its static schedule and
chunk size apply to those groups. Each body still observes the index value of the original
loop. Full and bare unroll produce no loop for a surrounding worksharing construct.
[Unroll construct](https://www.openmp.org/spec-html/6.1/openmpse106.html)

## Rectangular loop tiling

Standalone `tile sizes` transforms a supported rectangular integer nest
into an outer grid of tile starts and inner loops bounded by each tile and
the original range. Positive literal strides are applied to logical
iterations. Partial tiles keep the original endpoint and empty axes perform
no visits. Host worksharing can distribute the outer grid, and supported
stacked directives tile the generated grid again.

The supported `stripe` forms group canonical iterations according to the
selected compatibility traversal. `fuse` interleaves matching iterations
across explicitly selected loops and preserves remaining iterations of
longer loops. Standalone rectangular `flatten` enumerates the product of its
axes in nested-loop order and can apply partial unroll to that sequence.

## Arithmetic loop starts and bounds

[#2837](https://github.com/yrashk/ycxx/issues/2837) accepts invariant signed `int`
start and bound expressions with unary signs, addition, subtraction, multiplication,
division, and remainder. A combined region evaluates both in the encountering task before
launching workers. Standalone worksharing evaluates them in the encountering implicit task.
The loop count and partition arithmetic use the widened values. The original induction value
is stored in the task's private `int` slot for each iteration. Full unroll in spec and GCC
modes also recognizes a constant difference between runtime endpoints with a common
invariant base. Clang compatibility mode requires independently constant endpoints
for this subset.
[Canonical loop form](https://www.openmp.org/spec-html/6.1/openmpsu48.html)

### Sections

A standalone `sections` region assigns its structured block sequences to the current
team in lexical round-robin order. The optional unmarked first sequence participates in
that assignment. Each worker reads the actual rank and team size once. A rotating owner
counter dispatches every sequence once without a runtime work queue. A host call outside
an active parallel region uses the initial thread. An orphaned call in a team uses its
current team.

The ordinary sections barrier runs inside the worker. Standalone `nowait` omits that
barrier. A combined `parallel sections` outlines the existing parallel constituent and
uses its body to execute sections. Its sections barrier precedes worker return and the
parallel join. The parallel constituent accepts literal `num_threads`, `shared`, and
`default(shared)`.

Standalone sections accept `private` and `firstprivate` for named automatic `int`,
`float`, and `double` variables. Each implicit task uses one copy across its assigned
sequences. The firstprivate copy starts with the value in the encountering implicit
task, and a nested task's default capture sees that copy. Restore the surrounding
bindings after the sections region. GCC and Clang compatibility require firstprivate
items in the supported subset to be shared in an enclosing lexical parallel region.
[OpenMP 6.1 sections](https://www.openmp.org/spec-html/6.1/openmpse115.html) · [Firstprivate](https://www.openmp.org/spec-html/6.1/openmpsu60.html)

### Taskloop

A host `taskloop` partitions a canonical automatic `int` loop with a unit step into
consecutive tied tasks. It accepts an index declared in the loop or an assignment to a
predeclared index. Literal `num_tasks` requests up to one task per iteration. The
default requests up to the actual team size. Divide the widened iteration count among
the selected tasks, giving one extra iteration to each of the first tasks when there is
a remainder. This partition also satisfies `num_tasks(strict: n)`. Literal
`grainsize` chooses consecutive chunks of the requested size with a potentially
shorter final chunk. This satisfies strict, relaxed, and the default granularity
rules. The parser rejects a taskloop with both clauses. A zero-trip loop submits
no tasks and does not initialize firstprivate copies.
[Grainsize](https://www.openmp.org/spec-html/6.1/openmpsu129.html) · [Num tasks](https://www.openmp.org/spec-html/6.1/openmpsu130.html)

Evaluate both bounds at encounter, including bounds used only in the generating frame.
Store two widened absolute endpoints followed by the ordinary shared and firstprivate
captures. Each invocation of the task submission ABI copies the endpoints and captures
before publishing the task. The worker binds private storage once and executes its
whole interval. The existing taskgroup encloses the submissions and waits for the
generated tasks and their descendants. With `nogroup`, the encounterer submits the
same tasks directly. They inherit any enclosing taskgroup. The program may use
`taskwait` for direct children or an enclosing taskgroup for descendants. Shared
storage and lastprivate destinations must stay alive until the tasks finish.
`nogroup` and a taskloop `reduction` are mutually exclusive.
[Nogroup](https://www.openmp.org/spec-html/6.1/openmpse150.html)

Taskloop `if` and `final` accept Boolean values, signed decimal integer literals in
the `int` range, automatic integral variables, and built-in equality and inequality
between these operands. Evaluate the conditions once in the encountering task. A
false `if` makes the generated tasks undeferred. A true `final` makes the generated
tasks final, and the existing task runtime includes their descendants as required.

For scalar `lastprivate`, also capture the whole loop's exclusive end and the
addresses of the original variables. Only the task whose chunk reaches that end
publishes its final values. Its copyout precedes task completion so the encounterer
can read the results after the implicit taskgroup. An empty iteration space leaves
the originals intact. A variable listed in both `firstprivate` and `lastprivate`
starts with the encounterer's value in every task. Clang mode follows the observed
preservation of the original value for this mixed form.

Taskloop indices have private storage in each generated task. A nested explicit task
captures the private index by value when its data-sharing attribute is implicit.
When a predeclared index appears in `lastprivate`, the terminal task copies the
sequential post-loop index. Spec mode copies the initializer on an empty range. GCC
and Clang modes preserve the original on that path.

A signed integer addition reduction on taskloop uses the same runtime group as
an explicit `taskgroup task_reduction(+: item)`. Explicit tied tasks and taskloops
can participate through `in_reduction(+: item)`. The encounterer finds the nearest
matching taskgroup by the original address or the address of a participant's
reduction copy. The copied task environment retains the group accumulator address.
The worker initializes its private value to zero, registers its address for nested
participants, and adds its partial result to the group with a relaxed atomic
update before completing. After the group joins all descendants, the runtime
adds the sum to the original. Bounds and task conditions still see the
encounterer's binding. The standard leaves the number of copies unspecified.
[Task reduction](https://www.openmp.org/spec-html/6.1/openmpse49.html) · [In reduction](https://www.openmp.org/spec-html/6.1/openmpse50.html)

A participating worker redirects direct reads, writes, and address-taking for a
listed mutable namespace-scope `int` to its private value. A helper that directly
names the namespace-scope object still supplies its original address, which
resolves through the active taskgroup chain.

`parallel masked`, `masked taskloop`, and `parallel masked taskloop` compose the
same parallel, masked, and taskloop nodes used for separate directives. The
parallel clauses establish the team, `filter` selects the encounterer, and the
taskloop clauses control its generated work. Taskloop firstprivate and
lastprivate use the task's copies and the corresponding original in the parallel
region. The supported compound `if` form names the `taskloop` constituent.
GCC and Clang modes also accept the legacy `master` spelling. Clang mode uses
rank zero for the tested compound masked taskloops with a literal filter.
[Compound clauses](https://www.openmp.org/spec-html/6.1/openmpse159.html) · [Masked](https://www.openmp.org/spec-html/6.1/openmpse112.html)

The SIMD constituent on hosted taskloops uses one lane per SIMD chunk. Each task
executes its consecutive interval with the existing loop lowerer. The taskloop
retains its captures, signed addition reductions, atomic updates, and group
completion. The parser applies the SIMD nesting restrictions to its associated
body. The same lowering applies to the supported masked compositions.
[SIMD construct](https://www.openmp.org/spec-html/6.1/openmpse111.html)

Standalone `simd` executes a supported canonical integer loop with one lane.
It evaluates the `if` expression once, validates literal lengths and named
`nontemporal` objects, and applies the nesting rules for `order(concurrent)`.
The loop keeps a predeclared induction variable private until copy-out. Spec
and GCC modes copy its post-loop value even when the body is never entered.
Clang mode preserves the original value on an empty range.

Standalone SIMD also accepts `private` and `lastprivate` for supported
automatic scalars and one addition reduction on `int`, `float`, or `double`.
Private objects use separate storage. The final completed iteration supplies
`lastprivate` values, and the reduction combines its private accumulator with
the incoming original. An explicitly private induction variable stays in
private storage in spec and GCC modes. Clang mode publishes its final value
when the body runs.

Hosted `for simd` and `parallel for simd` run one lane per thread. They keep
the underlying worksharing schedule, captures, addition reduction, and atomic
operations. A standalone `for simd` can also distribute a rectangular
two-dimensional loop. The logical last iteration determines the copy-out for
predeclared indices.

### Rectangular collapse

A parallel-bound generic loop with `collapse(1)` uses the one-dimensional loop path.
For `collapse(2)`, associate two perfectly nested rectangular `int` loops with a unit
step. Evaluate each axis's invariant bounds, check the widened product, and divide the
flattened space with the existing contiguous team partition. Quotient and remainder
recover the original outer and inner indices. Any loop within the innermost associated
body retains ordinary serial lowering.

The owner of the last logical iteration publishes the selected induction values before
the worksharing barrier. When the logical iteration space is empty, spec mode uses the
sequential post-loop values and preserves an inner index that would never be assigned.
Compatibility modes follow the stable reference behaviors recorded in the ledger.

## Host scope reductions

A compound `scope` region binds to the current team, including when the directive
appears in a function called by each participant. The host slice supports addition
reductions on `int` and `float` list items, including local references and static
storage. Lowering binds each item to zero-initialized private storage and restores
the original binding after the associated block. The CPU runtime combines each
partial into the original using a relaxed atomic update. The existing team barrier
makes the combined result visible unless the region specifies `nowait`.
[OpenMP 6.1 §19.2](https://www.openmp.org/spec-html/6.1/openmpse114.html)

## Single-region private broadcasts

`single copyprivate` can broadcast scalar and pointer values between the binding
team's implicit tasks. The selected task publishes the addresses of its private
items after executing the structured block. The other tasks copy those values into
their own private storage, including inside orphaned functions. The team completes
the copies before the selected task can reuse or release its storage. The pinned
GCC and Clang configurations reject `copyprivate` together with `nowait`. The
experimental spec mode currently supports the barrier form.
[OpenMP 6.1 §10.2](https://www.openmp.org/spec-html/6.1/openmpse60.html)

## Lexically nested host parallel regions

An outlined parallel worker can launch another standalone parallel region directly.
The outer worker forwards the inner region's shared addresses, firstprivate inputs,
and condition operands. Nested teams use the existing task-local controls and
contention-group limits, including serialization at the maximum active level.
GCC and Clang compatibility modes expose the legacy `omp_set_nested` routine. An
on request in GCC mode selects its maximum of 255 active levels, while Clang
mode preserves an existing level limit greater than one. The Clang-compatible
routine emits a deprecation diagnostic.
[OpenMP 6.1 §18.1](https://www.openmp.org/spec-html/6.1/openmpse107.html)

## Dynamic scheduling on combined host loops

For `parallel for schedule(dynamic)`, the encountering thread creates a shared
logical iteration cursor initialized to zero. The default chunk is one. A
worker claims its next chunk with a relaxed atomic fetch-add and clips the tail
to the loop's logical iteration count. The loop uses the existing integer
induction and reduction lowering. Each invocation owns its cursor, so concurrent
or repeated invocations have independent scheduling state.
[OpenMP 6.1 §19.6.3](https://www.openmp.org/spec-html/6.1/openmpsu126.html)

## Runtime strides on combined host loops

An increasing combined host loop may use an invariant local signed `int` as
its increment. The encountering task evaluates the stride along with the initial
value and bound, then passes those values to the workers. The logical trip count
and index reconstruction use widened arithmetic for both static and dynamic
chunks. Direct writes to the stride are diagnosed alongside writes to the other
loop controls.
[OpenMP 6.1 §6.4.1](https://www.openmp.org/spec-html/6.1/openmpsu48.html)

## Block-associated ordered regions

A combined host loop with `ordered` gives each invocation its own logical
iteration state. Workers publish the current logical iteration in their running
team participant, so an `ordered` region in a called function resolves to the same
loop. The region waits until earlier iterations have completed their ordered
regions or passed the end of iterations that contain none. The runtime records
out-of-order completions in a bitset and advances the next ordered iteration under
the team mutex. Other parts of the loop body can execute concurrently.
[OpenMP 6.1 §23.10.2](https://www.openmp.org/spec-html/6.1/openmpsu160.html)
