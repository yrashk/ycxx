# Coroutines

C++20 coroutines in ycxx (#318): [dcl.fct.def.coroutine], [expr.await], [expr.yield],
[stmt.return.coroutine], [support.coroutine]. The decisions come from a design review of
black-box probes of GCC 16.2 and Clang 23, and are recorded on #318 with the slice plan.

## Frame ABI

GCC and Clang lay out the same header on every target, and ycxx follows it so that
`std::coroutine_handle` works across compilers:
- word 0 holds the resume function and word 1 the destroy function, both `void(void*)` called
  with the frame;
- `done()` is true when word 0 is null; the final suspend point stores null there;
- the promise sits at `round_up(2 * sizeof(void*), alignof(promise))`
  (`ast::coroutine_frame_header`, `ast::coroutine_promise_offset`).

Everything after the promise is private to the compiler that laid the frame out. Neither
compiler realigns a frame for an over-aligned promise or local (#2606).

## Built-ins

`__builtin_coro_done`, `_resume`, `_destroy` and `_promise` (docs/EXTENSIONS.md) read the
header. Sema records the header offset as a literal operand. irgen expands them with ordinary
pointer arithmetic, a load, a compare and an indirect call or invoke. None of them is a constant
expression.

## Front end

A function becomes a coroutine at its first `co_await`, `co_yield` or `co_return`
(`Sema::begin_coroutine`). That point:
- rejects what cannot be a coroutine: a C ellipsis, `constexpr` or `consteval`, a deduced
  return type, a constructor or destructor, `main`;
- diagnoses an earlier `return`;
- finds the promise type through `std::coroutine_traits<R, P...>`, with the object parameter
  first for an implicit object member function: `*this`'s type with its ref-qualifier, or the
  closure's lvalue type for a non-static lambda;
- declares the promise's hidden local.

In a template definition, a coroutine whose return type, object type or parameter types are
dependent is marked dependent at that point: `co_await`, `co_yield` and `co_return` become
dependent nodes, and `finish_coroutine` keeps the body as written. Each instantiation is
analysed afresh. A coroutine with a non-dependent signature inside a template is checked in the
definition, and its instantiations are built. A lambda saves and restores the enclosing
function's coroutine state, so a coroutine lambda in a coroutine, or the reverse, is its own.
A function parameter pack among the parameters is refused for now (#2685).

At the end of the body, `Sema::finish_coroutine` builds the body root, a `CoroutineBody` whose
parts are ordinary analysed trees, so irgen does no lookup:

| Part | Content |
| --- | --- |
| copies | one `LocalVar` per non-reference parameter, initialized from an xvalue of the original (`CoroParam`) |
| promise | the promise's `LocalVar`: from the copies when a constructor is viable, else default-initialized |
| allocation | the promise's `operator new` with the original parameters, then with the size alone, else the global one (`CoroFrameSize`) |
| deallocation | the promise's or the global `operator delete`, the sized form when both usual forms exist (`CoroFramePtr`) |
| get_return_object | the call, or a hidden `LocalVar` that keeps its result when its type differs from the return type |
| conversion | that kept result converted, as an rvalue, to the return type, or none |
| initial, final | the initial and final await expressions |
| body | the function-body as written |
| unhandled | `promise.unhandled_exception()` |
| return_void | `promise.return_void()` for flowing off the end, when `return_void` is declared |

A `LocalRef` to a non-reference parameter inside a `CoroutineBody` means the parameter's copy.

`CoAwait` holds `o` (materialized when it is a prvalue), `await_ready()` as `bool`,
`await_suspend(h)` and `await_resume()`, all on a hidden reference local bound to the awaiter.
`h` is `std::coroutine_handle<P>::from_address` of the frame (`CoroFramePtr`), as GCC and Clang
make it: `from_promise` is not `noexcept`, so calling it would make every final await
potentially-throwing. When `await_suspend` returns a
`coroutine_handle<Z>`, `.address()` is applied to it, so lowering resumes by address.
The operand `o` comes from `a` in [expr.await]/3's order: `promise.await_transform(a)` when the
promise has a member of that name, then the `operator co_await` overload resolution picks, member
or non-member. `co_yield e` is a `CoAwait` of `promise.yield_value(e)`, which skips
`await_transform`. `CoReturn` holds the `return_value` or `return_void` call, after a `void`
operand if there is one.

The promise constructor and the allocation function take the object parameter first. For a
lambda, `-fcompat=clang` leaves the closure out of both, as Clang does
(`coroutine-lambda-promise-arguments` in docs/compatibility.toml); `coroutine_traits` keeps it
in every mode.

Checked here:
- the suspension context of [expr.await]/2: not in a handler, an unevaluated operand, or a
  static or thread-local variable's initializer;
- `return_value` and `return_void` are not both declared;
- `await_suspend`'s type is `void`, `bool` or a `coroutine_handle`;
- no part of `co_await promise.final_suspend()` is potentially-throwing, the awaiter's
  destructor included.

## Lowering

irgen emits one unsplit L1 function per coroutine, and `lower` splits it into:
- the ramp, which allocates the frame, runs the prologue up to `get_return_object()` and then
  calls the resume function;
- the resume and destroy functions: clones of the body's control flow, pruned to what is
  reachable from their entries, which dispatch on the suspend index.

After the `await_suspend` call of a suspend point, nothing reads or writes the frame
([expr.await]/5: the coroutine may already be resumed or destroyed), and the ramp never touches
the frame after it starts the body, except on `coro.start`'s unwind edge (Exceptions below).
`lower` checks these invariants and never repairs them. A save window is the nodes from
`coro.save` to the end of its block's run (an invoke's normal block goes on with the invoke's),
in the order the L1 builder schedules them by dataflow. A pure value that does not depend on the
window's state may
come before `coro.save`; it then reaches the frame before the suspension, which is allowed. A
value the window computes from its state (the `await_suspend` call's result, say) is not used
after the suspend point.

The frame: the resume and destroy functions' addresses, the promise at the offset the ABI fixes,
the suspend index (`i32`), then the objects and the values that live across a suspension, the
largest alignment first. The resume and destroy functions start with a balanced tree of index
comparisons; every block of theirs takes the state first, as the back ends require.

Symmetric transfer is a guaranteed tail call on every target at every optimization level.

## Exceptions

On Linux, where the unit has the handler runtime (`FunctionInput::catches`), irgen gives the
body the replacement body's handler ([dcl.fct.def.coroutine]/5) through its try-block path:

```
try { co_await promise.initial_suspend(); function-body }
catch (...) { if (!initial-await-resume-called) throw; promise.unhandled_exception(); }
```

- `initial-await-resume-called` is a `bool` the ramp allocates and clears before `coro.start`;
  the body uses it, so it is a frame object. The initial await sets it just before its
  `await_resume`.
- An exception before that point can only arise while the ramp runs the body for the first
  time, before the coroutine has suspended. The handler rethrows it through the catch's end, out
  of the resume function, leaving the frame's objects alive. `coro.start`'s third successor is
  its unwind edge: the ramp destroys the returned object (or the kept `get_return_object()`
  result), then, when the frame is still its own, the promise and the copies, and frees the
  frame. That is the reverse order of their construction ([except.ctor]/2), as GCC and Clang do.
- The ramp learns that the frame is its own from a `bool` on its own stack, which it clears
  before `coro.start`; the frame holds a pointer to it, and the handler's rethrow sets it. Any
  other exception that reaches the ramp leaves a suspended coroutine whose frame belongs to its
  handle: one from `unhandled_exception()`, or one from another coroutine that an
  `await_suspend` transferred to, the initial await's included. Initial-await-resume-called
  cannot tell these apart, since a transfer happens before the initial `await_resume`. The ramp
  never reads the frame on the unwind edge: another thread may own it by then (D5.4).
- An exception from the copies' or the promise's construction or from `get_return_object()`
  goes through the ramp's pads, which destroy what was built and free the frame.
- An exception that leaves `unhandled_exception()` goes, through the catch's end, to
  `coro.suspend_unwind`: a final suspend point of its own (/14). `coro.save` stores its index and
  nulls the resume word, so `done()` is true; the exception goes on to the resumer
  (`_Unwind_Resume`); its one successor is where `destroy()` continues, ending the frame's
  objects and freeing it. Resuming it is undefined, so it has no resume target.
- The suspend points' destroy successors are outside the handler: destroying a coroutine
  transfers control out of it (/11).
- A noexcept coroutine's `noexcept` is taken to be the ramp's: an exception that leaves the
  ramp terminates, one that reaches a resumer does not. The resume and destroy functions let an
  exception through. Whether the draft says so waits for #2818.

The draft and GCC keep the frame alive when `unhandled_exception()` throws during the ramp; ycxx
does so in every mode, while Clang frees it (#2607). Clang also runs the handler before it
destroys the initial awaiter's temporary, destroys a final awaiter it never created, frees a
suspended frame when the conversion of `get_return_object()`'s result throws, and skips the
returned object's destructor when an exception from a transfer reaches the ramp. ycxx follows the
draft there too (docs/compatibility.toml, `coroutine-exceptions`). Clang terminates in a noexcept
coroutine's resumption (`coroutine-noexcept-resumption`, #2818).

`lower` treats an invoke's normal block, entered from the invoke alone, as part of its block's
run: values flow between them directly instead of through frame slots, and a save window goes on
into it, so an `await_suspend` that may throw keeps the window's rules. The pads lowered between
a run's blocks reload what they use for themselves, so a later block of the run takes back the
L2 values its run's earlier blocks defined. An invoke's `unwind_br` ends its L2 block, so the
invoke's results reach their frame slots at the start of its normal block. A handler's exception (`!exn`) used in another run
gets a frame slot like any pointer. The resume function puts the selector slot of the body's
class handlers in its entry.

A coroutine whose exceptions would need cleanup the pads cannot express is generated without
them, as before slice 6: an exception in it terminates, silently, instead of reaching
`unhandled_exception()` (#2819). So is every coroutine on arm64 Darwin, until #1930.

## Slices

1. Built-ins.
2. Front end, core: non-template functions and members, `co_await` without `await_transform`,
   `co_return`. Code generation refuses a `CoroutineBody`.
3. L2 `tail_call_ind`.
4. Lowering, on all three targets, without exceptions.
5. Front end, breadth: `co_yield`, `await_transform`, `operator co_await`, lambdas, templates.
6. Exceptions on Linux.
7. The engine's own patterns, `__cpp_impl_coroutine`.
