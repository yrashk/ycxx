// IR generation (optimization design §2, §11; ast.md §3.6–§3.7): `function_ir` turns the analysed
// body of a function into its L1 body, and its positions into `function_debug`.
//
// The shape follows L1's (§2.2): a CFG of blocks with arguments that threads one `!state` chain.
// - Every block but the entry takes the state as its first parameter; the entry takes the state,
//   then the function's parameters.
// - Parameter and block-scope objects use `alloc` with an initialization kind. A scalar's
//   initializing store comes before `obj.begin`, since its lifetime begins when its initialization
//   is complete ([basic.life]). Every scope exit (the end of a block, `return`, `break`,
//   `continue`) emits `obj.end` and `dealloc` in reverse declaration order.
// - Names are read and written through `load` and `store` with their type and access path.
//   Values flow between blocks only as block arguments: `&&`, `||` and `?:` join on one.
// - Signed `+ - *` and negation carry `nsw`, so overflow is UB ([expr.pre]); unsigned arithmetic
//   wraps ([basic.fundamental]). `<<` carries no flag ([expr.shift] defines it modulo 2^N).
// - The operands of an unsequenced operator are bracketed by `useq.begin/next/end` when one of
//   them writes memory and another touches it ([intro.execution]).
//
// Immediates and result types, as lower (#26) reads them:
// - `alloc [T, …]` allocates a T and yields a pointer to T; `load`/`store [T, path]` access a T at
//   `path` below the pointer's pointee; `ptr_member [T, path]` yields a pointer to the subobject,
//   of type T (array-to-pointer is `ptr_member [elem, /e0]`); `ptr_derived [T, path]` undoes
//   a base path within T; `ptr_add`/`ptr_diff [T]` step by elements of type T.
// - `global [@v]` is a pointer to the variable; `const_ [#c]` has the constant's type, and a string
//   literal's address is a `const_` of its VLvalue, of type pointer to the array.
// - `ptr_add`'s index is an integer of any type, widened by its signedness (lower does this);
//   `p - j` adds `-j` computed in `ptrdiff_t`.
// - The operands of an unsequenced operator form a `useq` group only for their own accesses: a
//   callee's accesses are indeterminately sequenced with them ([intro.execution]).
// - Shift operands keep their own promoted types; `call` yields the state, then the result unless
//   it is void.
//
// The emission order is the tree's evaluation order; `ir::Builder::finish` puts the body in
// canonical order (§2.4), so the fingerprint does not depend on it.
//
// - A class or array object is never a value: it is initialized element by element through
//   `ptr_member` (an `InitList`), or from another object by `copy` (a class glvalue converted to
//   a prvalue, the trivial copy constructor and copy assignment, [class.copy.ctor]). An object
//   whose initializer value-initializes some element is allocated `zero`, and those elements are
//   left as they are ([dcl.init.general]).
//
// α slice (#39) and δ's aggregates (#86): scalars, pointers, string literals and aggregates; no
// cleanups or exceptions, and no class parameters or results yet.
// Ordinary calls let exceptions leave the function. A certified hosted handler uses
// an `invoke` with explicit normal and exceptional continuations, and so does a call with
// pending local destructors under `FunctionInput::unwind_cleanups` (#1929).
export module ycxx.irgen:gen;

import std;
import ycxx.ast;
import ycxx.ir;
import :facts;

export namespace ycxx::irgen {

namespace ir = ycxx::ir;

enum class UnwindCleanupChecks : std::uint8_t { none, all_calls, aggregate_defaults };

// What `function_ir(F, ctx)` reads (ast.md §3.6): the function's entity and `decl_sema`, its
// analysed body, and where the body sits in its item, for `Loc`s (§3.4, §8).
struct FunctionInput {
  ast::EntityId entity = ast::EntityId::none;
  ast::DeclSema decl{};
  ast::BodySema body{};
  ast::ItemId item{};
  std::uint32_t body_offset = 0;  // the declaration part's length in tokens
  // For the thunk of a constant expression (`{ return e; }`, query-engine.md §B7): the values of
  // the enclosing function's locals usable in constant expressions ([expr.const]), by local
  // index. The thunk sets up their values at entry. A supported opaque record is available
  // only as an object designator. Other locals have no usable object.
  bool thunk = false;
  std::span<const std::optional<ast::ConstId>> local_values{};
  // A non-static member function's `this` type ([expr.prim.this]): its implicit object argument,
  // the entry block's first value parameter, before the declared ones (Itanium C++ ABI §3.1).
  std::optional<ast::QualType> this_type{};
  // Its static locals initialized by code ([stmt.dcl]/3): each one's guard variable (Itanium C++
  // ABI §3.3.3), and the runtime functions the guarded initialization calls.
  struct StaticGuard {
    ast::EntityId variable = ast::EntityId::none;
    ast::EntityId guard = ast::EntityId::none;
    ast::EntityId atexit_destructor = ast::EntityId::none;
  };
  std::span<const StaticGuard> guards{};
  ast::EntityId guard_acquire = ast::EntityId::none, guard_release = ast::EntityId::none;
  ast::EntityId guard_abort = ast::EntityId::none;  // for an initializer that throws, with `unwind_cleanups`
  ast::EntityId atexit = ast::EntityId::none, dso = ast::EntityId::none;
  bool hosted_catch = false;  // the native frontend has certified this occurrence
  std::optional<std::uint32_t> catch_int_binding{};  // local index after the handler's return has been checked
  ast::NodeId cleanup_call = ast::NodeId::none;  // the certified hosted cleanup call
  UnwindCleanupChecks unwind_cleanup_checks = UnwindCleanupChecks::none;
  // A potentially throwing call with pending local destructors or exceptional obligations
  // becomes an `invoke` whose unwind edge destroys them and resumes (#1929, #1932;
  // [except.ctor]), and a throw-expression gets the same edge (#2162). A function where an
  // exception could need what landing pads do not express (`Gen::Unmodeled`, `Gen::Cleaning`, a
  // rethrow with objects pending) is generated without this, so its frame gets no unwind
  // information and an exception terminates there.
  bool unwind_cleanups = false;
  // The unit declares the handler runtime (`__cxa_begin_catch`, `__cxa_end_catch`,
  // `__cxa_rethrow`), so a try block with a catch (...) handler is generated with landing pads
  // that reach it ([except.handle], #2184), in a noexcept function too.
  bool catches = false;
  // With `catches`: the types whose `type_info` a handler may name, unqualified and sorted.
  // A noexcept frame calls `std::terminate` when no handler matches ([except.spec]/5).
  std::span<const ast::QualType> handler_types{};
  ast::EntityId terminate = ast::EntityId::none;
  bool exceptions_enabled = true;  // native lowering's language mode
  bool threadsafe_statics = true;  // `-fno-threadsafe-statics` uses inline byte guards
  ast::Compatibility compatibility = ast::Compatibility::spec;
  std::span<const ast::EntityId> nonthrowing_functions{};  // native declarations, sorted by entity
  ast::EntityId openmp_runtime = ast::EntityId::none;
  ast::EntityId openmp_parallel_runtime = ast::EntityId::none;
  ast::EntityId destructor_table = ast::EntityId::none;
  // The table a dynamic class's constructor installs once its base subobject is initialized (#309).
  ast::EntityId constructor_table = ast::EntityId::none;
  // The secondary vptrs installed with the primary one, from the same table group (Itanium C++
  // ABI §2.5.2, #1154): each one's byte offset in the object and its address point's in the group.
  struct SecondaryVptr {
    std::uint64_t object_offset = 0;
    std::uint64_t address_point = 0;
  };
  std::span<const SecondaryVptr> secondary_vptrs{};
  // The primary table's address point: the bytes before it in `constructor_table` or
  // `destructor_table`, its vbase offsets, offset-to-top and RTTI; zero for the last two alone.
  std::uint64_t address_point = 0;
  // The base-object constructor or destructor (C2, D2) of a class with virtual bases (Itanium C++
  // ABI §2.6.1, #1780): a VTT address follows `this`, the primary vptr is the VTT's first entry,
  // and the virtual bases it lists are neither constructed nor destroyed ([class.base.init]/7).
  bool vtt_parameter = false;
  std::span<const ast::EntityId> skipped_bases{};
  // The vptrs a base-object variant installs from its VTT after the primary one (§2.6.2's
  // secondary virtual pointers): each one's VTT entry, and where it is: `offset` bytes into the
  // virtual base whose vbase offset is entry `vbase` of the new primary table, or into `*this`.
  struct VttVptr {
    std::optional<std::uint32_t> vbase{};
    std::uint64_t offset = 0;
    std::uint32_t vtt_index = 0;
  };
  std::span<const VttVptr> vtt_vptrs{};
  // A constructor or destructor of a base with virtual bases (§2.6.1): the base-object entry it
  // calls instead, given the sub-VTT that starts at entry `vtt_index` of this class's VTT: the
  // VTT parameter in a base-object variant, `vtt_table` in a complete-object one.
  struct BaseEntry {
    ast::EntityId complete = ast::EntityId::none;
    ast::EntityId base_object = ast::EntityId::none;
    std::uint32_t vtt_index = 0;
    bool omit_user_parameters = false;  // [class.inhctor.init], Itanium C++ ABI §3.3.2
  };
  std::span<const BaseEntry> base_entries{};
  ast::EntityId vtt_table = ast::EntityId::none;
  // A this-adjusting entry of a secondary table (Itanium C++ ABI §2.5.2 "thunk", #1154): its body
  // calls `adjusted_target` with the same arguments, `this` moved by `this_adjustment` bytes.
  ast::EntityId adjusted_target = ast::EntityId::none;
  std::int64_t this_adjustment = 0;
  // A virtual thunk (§3.2.3, #1780): then `this` also moves by the vcall offset this many bytes
  // before the address point of the vptr at the moved `this`.
  std::uint32_t vcall_offset = 0;
  // The initialized prefix of a flat aggregate while evaluating one selected default.
  struct InitializedFields {
    ast::EntityId owner = ast::EntityId::none;
    std::span<const ast::ConstId> values{};
  } initialized_fields{};
  // Record parameters, their supported reference referents, and direct automatic receivers
  // available to a thunk. Their lifetimes began outside the evaluation and their values are unknown.
  // Sorted by local index.
  std::span<const std::uint32_t> opaque_record_locals{};
  // Named record reference parameters in the thunk's enclosing frame, sorted by local index.
  std::span<const std::uint32_t> discardable_reference_parameters{};
  // WebAssembly C1/C2/D1/D2 constructors, destructors, and thunks to D1 return `this`.
  bool returns_this = false;
};

struct FunctionIr {
  ir::Function body;
  ir::FunctionDebug debug;  // keyed by `body`'s node ids
  // The body has landing pads for every object a potentially throwing call would leave pending
  // (`FunctionInput::unwind_cleanups`, #1929): an exception may leave the frame where no pad
  // takes it. A noexcept function with a try block has pads only for the calls in it; with
  // `terminates`, an exception from any other call terminates in its frame.
  bool unwinds = false;
  // The function is noexcept, its destructor's implicit specification included, and the unit has
  // exceptions: an exception reaching its frame calls std::terminate ([except.spec]/5).
  bool terminates = false;
  // A call or throw-expression in the body may raise an exception in its frame (#1931).
  bool throws = false;
};

// A constant-evaluation thunk binds one receiver while computing the byte range.
// The site is valid only in the thunk returned by constant_byte_capture_ir.
struct ConstantByteCapture {
  ast::Child receiver, size, data;
  std::uint32_t local;
  ir::NodeId site{ir::none};
};

// Namespace-scope reference initialization cannot extend the lifetime of a temporary in the
// startup function's frame (#367).
bool materializes_temporary(const ast::Ast& ast, ast::NodeId n) {
  if (n == ast::NodeId::none || ast.is<ast::ConstantProbe>(n)) return false;
  if (ast.is<ast::Materialize>(n)) return true;
  bool found = false;
  ast::dispatch<ast::Nodes>(ast::kind_of(n), [&]<class T>(std::type_identity<T>) {
    T v = ast.get<T>(n);
    ast::for_each_ref(v, [&]<class H>(const H& h) {
      if constexpr (std::is_same_v<H, ast::NodeId>) found = found || materializes_temporary(ast, h);
      else if constexpr (std::is_same_v<H, ast::ChildList>)
        for (ast::Child c : ast.children(h)) found = found || materializes_temporary(ast, c.id);
    });
  });
  return found;
}

// What IR generation refuses, and where: the function's body unless `at` names the construct's
// own item-relative offset (as `ast::Loc`'s).
struct Refusal {
  std::string message;
  std::optional<std::uint32_t> at{};
};

// Fails, naming the construct, on what the α slice does not generate yet.
template <Facts F>
std::expected<FunctionIr, Refusal> function_ir(const ast::Interners& in, const FunctionInput& fn, F& facts);

template <Facts F>
std::expected<FunctionIr, Refusal> constant_byte_capture_ir(const ast::Interners& in, const FunctionInput& fn,
                                                           F& facts, ConstantByteCapture& capture);

}  // namespace ycxx::irgen

namespace ycxx::irgen {

using std::uint32_t;
using ast::NodeId;
using ir::ValueId;

// Only the destination walked by the local initializer carries this information.
enum class SubobjectInit : std::uint8_t { none, record_array, flat_record, scalar_array_record, scalar_array, scalar };

// An lvalue designates an addressable object or a bit-field projected from its record pointer.
struct Place {
  ValueId ptr{};
  ast::QualType type{};
  std::optional<std::uint32_t> bit_field{};
  SubobjectInit subobject_init = SubobjectInit::none;
};

// A node of the tree and its item-relative token offset (the red view's position, ast.md §3.5).
struct At {
  NodeId id = NodeId::none;
  uint32_t offset = 0;
};

struct Unsupported {
  std::string what;
  std::optional<uint32_t> at{};  // `Refusal::at`
};

template <Facts F>
class Gen {
 public:
  Gen(const ast::Interners& in, const FunctionInput& fn, F& facts,
      const std::set<uint32_t>* planned_bypasses = nullptr, ConstantByteCapture* capture = nullptr)
      : in_(in), ast_(in.ast), fn_(fn), facts_(facts), planned_bypasses_(planned_bypasses), capture_(capture) {}

  std::expected<FunctionIr, Refusal> run() {
    // A coroutine's frame has no landing pads yet: an exception in it terminates (#318).
    coroutine_function_ = fn_.body.tree != ast::NodeId::none && ast_.is<ast::CoroutineBody>(fn_.body.tree);
    const bool unwind_capable = !fn_.thunk && !fn_.hosted_catch && fn_.cleanup_call == ast::NodeId::none &&
                                fn_.exceptions_enabled &&
                                !coroutine_function_;
    unwinding_ = fn_.unwind_cleanups && unwind_capable && !noexcept_function();
    catching_ = fn_.catches && unwind_capable && (unwinding_ || noexcept_function());
    try {
      body();
    } catch (const Unsupported& u) {
      return std::unexpected(Refusal{std::format("function_ir: {} is not supported yet", u.what), u.at});
    }
    if (unwind_incomplete_) {
      // A handler needs the frame's unwind information, which the function without pads lacks.
      if (handled_)
        return std::unexpected(Refusal{"function_ir: a try block in a function whose other cleanups landing pads "
                                       "cannot express is not supported yet", fn_.body_offset});
      // An exception could need cleanup that landing pads do not express here: emit the
      // function without them, as frames with no unwind information.
      FunctionInput without = fn_;
      without.unwind_cleanups = false;
      return Gen(in_, without, facts_, planned_bypasses_, capture_).run();
    }
    // Only functions with actual bypasses need a second emission, with their bindings available
    // from the entry block. Discover them from the same scope transitions used by final emission.
    if (!bypassed_locals_.empty()) return Gen(in_, fn_, facts_, &bypassed_locals_, capture_).run();
    auto built = b_.finish();
    if (!built) return std::unexpected(Refusal{"function_ir: " + built.error()});
    if (capture_) capture_->site = built->node_of[ir::raw(capture_->site)];
    FunctionIr out;
    out.debug = debug_.remap(built->node_of, uint32_t(built->function.nodes.size()));
    out.body = std::move(built->function);
    out.body.byval_params = byval_params_;
    out.body.result_param = result_param_;
    out.unwinds = unwinding_ || handled_;
    out.terminates = fn_.exceptions_enabled && noexcept_function();
    out.throws = throws_;
    return out;
  }

 private:
  // ------------------------------------------------------------------ handles and types

  ir::QualType ty(ast::QualType q) { return facts_.canonical(q); }
  ir::Ty vty(ast::QualType q) { return ir::Ty::of(ty(q)); }
  static std::uint64_t word(auto h) { return std::to_underlying(h); }
  TypeClass cls(ast::QualType q) { return facts_.classify(q); }
  // An array whose innermost elements are not records.
  bool scalar_array(ast::QualType q) {
    while (cls(q) == TypeClass::array) q = facts_.element(q);
    return cls(q) != TypeClass::record;
  }
  // The destructor of a class object, or of an array's elements, when it is not trivial.
  ast::EntityId destructor_of(ast::QualType q) {
    if (facts_.is_reference(q)) return ast::EntityId::none;
    while (cls(q) == TypeClass::array) q = facts_.element(q);
    return cls(q) == TypeClass::record ? facts_.destructor_of(facts_.class_entity(q)) : ast::EntityId::none;
  }
  bool same_type(ast::QualType a, ast::QualType b) { return facts_.canonical(a) == facts_.canonical(b); }
  bool is_signed(ast::QualType q) { return facts_.integer(q).is_signed; }
  bool is_nullptr(ast::QualType q) { return ast::builtin_of(in_, q) == ast::Builtin::nullptr_t; }

  // ------------------------------------------------------------------ emission

  ir::NodeId emit(ir::Op op, std::span<const ir::Ty> results, std::span<const ValueId> operands,
                  std::span<const std::uint64_t> imms = {}, ir::Flags flags = 0,
                  std::span<const ir::SuccRef> succs = {}) {
    ir::NodeId n = b_.emit(block_, op, flags, results, operands, imms, succs);
    debug_.loc.resize(ir::raw(n) + 1);
    debug_.loc[ir::raw(n)] = ir::Loc{fn_.item, loc_};
    return n;
  }
  // A pure node with one result.
  ValueId pure(ir::Op op, ast::QualType result, std::initializer_list<ValueId> operands,
               std::initializer_list<std::uint64_t> imms = {}, ir::Flags flags = 0) {
    ir::Ty r[] = {vty(result)};
    return b_.result(emit(op, r, std::span(operands), std::span(imms), flags));
  }
  // A node that consumes the state and yields the next one, plus `extra` results.
  ir::NodeId stateful(ir::Op op, std::span<const ir::Ty> extra, std::span<const ValueId> operands,
                      std::span<const std::uint64_t> imms = {}, ir::Flags flags = 0) {
    std::vector<ir::Ty> results{ir::Ty::state()};
    results.insert(results.end(), extra.begin(), extra.end());
    std::vector<ValueId> ops{state_};
    ops.insert(ops.end(), operands.begin(), operands.end());
    ir::NodeId n = emit(op, results, ops, imms, flags);
    state_ = b_.result(n, 0);
    return n;
  }
  ValueId constant(ast::QualType type, ast::ConstId c) { return pure(ir::Op::const_, type, {}, {word(c)}); }
  ValueId int_constant(ast::QualType type, std::int64_t v) { return constant(type, facts_.int_constant(type, v)); }
  ValueId float_constant(ast::QualType type, double v) {
    if (auto c = facts_.float_constant(type, v)) return constant(type, *c);
    throw Unsupported{"an extended floating-point format"};
  }

  // An access through a volatile glvalue is a side effect ([intro.execution]) and never constant.
  ir::Flags access_flags(ast::QualType t) {
    bool v = (std::to_underlying(ast::cv_of(in_.canonical(t))) & 2) != 0;
    return v ? ir::bit(ir::Flag::volatile_) : ir::Flags(0);
  }
  ValueId load(const Place& p, ir::Flags flags = 0) {
    ir::Ty r[] = {vty(p.type)};
    ValueId ops[] = {state_, p.ptr};
    if (p.bit_field) {
      std::uint64_t imms[] = {*p.bit_field};
      return b_.result(emit(ir::Op::bit_field_load, r, ops, imms));
    }
    std::uint64_t imms[] = {word(ty(p.type)), 0};  // the type, then an empty path
    return b_.result(emit(ir::Op::load, r, ops, imms, access_flags(p.type) | flags));
  }
  void store(const Place& p, ValueId v, ir::Flags flags = 0) {
    ValueId ops[] = {p.ptr, v};
    if (p.bit_field) {
      std::uint64_t imms[] = {*p.bit_field};
      stateful(ir::Op::bit_field_store, {}, ops, imms, flags & ir::bit(ir::Flag::ordered_subobjects));
      return;
    }
    std::uint64_t imms[] = {word(ty(p.type)), 0};
    stateful(ir::Op::store, {}, ops, imms, access_flags(p.type) | flags);
  }
  void store_initializer(const Place& p, ValueId value) {
    const bool ordered = p.subobject_init == SubobjectInit::scalar;
    store(p, value, ordered ? ir::bit(ir::Flag::ordered_subobjects) : 0);
    if (ordered && !p.bit_field) begin_lifetime(p);
  }
  // A nullptr_t initializer writes storage before the qualified object's lifetime begins.
  Place initializing_place(Place p) {
    if (is_nullptr(p.type)) p.type = ast::without_cv(ty(p.type));
    return p;
  }
  ValueId address(At a) {
    Place p = lvalue(a);
    if (p.bit_field) unsupported(a, "as an addressable object (a bit-field has no address)");
    return p.ptr;
  }

  // ------------------------------------------------------------------ blocks

  ir::BlockId new_block(std::initializer_list<ast::QualType> values = {}) {
    std::vector<ir::Ty> params{ir::Ty::state()};
    for (ast::QualType q : values) params.push_back(vty(q));
    return b_.add_block(params);
  }
  void enter(ir::BlockId b) {
    block_ = b;
    state_ = b_.param(b, 0);
    live_ = true;
  }
  ir::SuccRef edge(ir::BlockId to, std::initializer_list<ValueId> values = {}) {
    ir::SuccRef s{to, {state_}};
    s.args.insert(s.args.end(), values);
    return s;
  }
  void br(ir::BlockId to, std::initializer_list<ValueId> values = {}, ir::Flags flags = 0) {
    ir::SuccRef s[] = {edge(to, values)};
    emit(ir::Op::br, {}, {}, {}, flags, s);
    live_ = false;
  }
  void cond_br(ValueId c, ir::SuccRef t, ir::SuccRef f) {
    ValueId ops[] = {c};
    ir::SuccRef s[] = {std::move(t), std::move(f)};
    emit(ir::Op::cond_br, {}, ops, {}, 0, s);
    live_ = false;
  }
  // Code after a jump is unreachable but still generated, into a block nothing branches to, which
  // `finish` drops.
  void ensure_live() {
    if (!live_) enter(new_block());
  }

  // ------------------------------------------------------------------ objects and scopes

  Place begin_object(ast::QualType type, ir::Init init, ir::Storage storage = ir::Storage::automatic,
                     ir::Flags flags = 0, std::uint32_t align_override = 0) {
    ir::Ty r[] = {vty(facts_.pointer_to(type))};
    std::uint64_t init_word = std::to_underlying(init);
    if (align_override != 0) init_word |= (std::uint64_t(std::countr_zero(align_override)) + 1u) << 8;
    // The allocated object retains its declared cv even when an access changes the glvalue type.
    std::uint64_t imms[] = {word(in_.canonical(type)), std::to_underlying(storage), init_word};
    ir::NodeId n = stateful(ir::Op::alloc, r, {}, imms, flags);
    return {b_.result(n, 1), type};
  }
  // An object a scope ends: its destructor (none if trivial) runs, then its lifetime and storage
  // end ([basic.life], [class.dtor]).
  struct Ending {
    Place place;
    ast::EntityId destructor = ast::EntityId::none;
    ir::Storage storage = ir::Storage::automatic;
    std::optional<uint32_t> bypassable_local = {};  // a declaration a jump can bypass
    bool conditional = false;  // a null pointer denotes a temporary that was not created
    // An exceptional obligation (`Obligation`, #1932): only a landing pad discharges it, by
    // calling `destructor` on the subobject or element at `place`, or else `release` with
    // `release_args` (a deallocation function, `__cxa_guard_abort`). Normal exits skip it.
    std::uint32_t obligation = 0;
    ast::EntityId release = ast::EntityId::none;
    std::vector<ValueId> release_args{};
    std::uint32_t release_byval = 0;
    bool free_exception = false;  // or else `exc.free` of the exception object storage at `place`
    // A handler's exception (`place.ptr`, its `!exn`): every exit from the handler, normal or by
    // an exception, ends the catch (`catch.end`, Itanium C++ ABI §2.5.4, [except.handle]/16).
    bool end_catch = false;
  };
  // A try block protects the scope and full-expression levels opened inside it.
  struct Try {
    ir::BlockId dispatch;
    std::size_t scopes = 0, temps = 0;
  };
  using CleanupStack = std::span<const std::vector<Ending>>;
  // The stacks of a normal exit end at the level being destroyed. Only entries before
  // `index` at that level remain live if the current destructor throws.
  struct CleanupCursor {
    CleanupStack scopes, temps;
    std::span<const Try> tries;
    std::size_t index;
    bool temporary = false;
  };
  struct NormalDestruction {
    const CleanupCursor& cursor;
    std::optional<Ending> storage;
    std::span<const Ending> subobjects{};
  };
  void begin_lifetime(const Place& p, ir::Flags flags = 0) {
    ValueId ops[] = {p.ptr};
    std::uint64_t imms[] = {word(ty(p.type))};
    stateful(ir::Op::obj__begin, {}, ops, imms, flags);
  }
  void start_lifetime(const Place& p, ast::EntityId destructor = ast::EntityId::none,
                      std::optional<uint32_t> bypassable_local = {}) {
    begin_lifetime(p);
    scopes_.back().push_back({p, destructor, ir::Storage::automatic, bypassable_local});
  }
  void end_lifetime(const Ending& e, const CleanupCursor* cursor = nullptr) {
    if (e.end_catch) {
      const ValueId exception[] = {e.place.ptr};
      stateful(ir::Op::catch__end, {}, exception);
      return;
    }
    Place p = e.place;
    if (e.bypassable_local)
      if (auto b = jump_bindings_.find(*e.bypassable_local); b != jump_bindings_.end()) p.ptr = load(b->second.address);
    if (e.destructor != ast::EntityId::none) {
      if (cursor) {
        const NormalDestruction destruction{*cursor, Ending{p, ast::EntityId::none, e.storage}};
        Cleaning cleaning(*this, &destruction);
        destroy(p, e.destructor);
      } else {
        Cleaning cleaning(*this);
        destroy(p, e.destructor);
      }
    }
    ValueId ops[] = {p.ptr};
    stateful(ir::Op::obj__end, {}, ops);
    std::uint64_t imms[] = {std::to_underlying(e.storage)};
    stateful(ir::Op::dealloc, {}, ops, imms);
  }
  // Uninitialized automatic storage follows the declaration (N3096 §6.7.10,
  // [basic.indet]), independently of the enclosing function's language linkage.
  static ir::Init automatic_fill(const ast::LocalRec& rec) {
    return (rec.flags & ast::local_flag::indeterminate) ? ir::Init::indeterminate : ir::Init::erroneous;
  }
  void begin_bypassed(At at, const Ending& e, ir::Flags flags = 0) {
    // C++ permits only vacuous initialization ([stmt.dcl]/2). A C
    // dispatch can bypass an explicit initializer too (N3096 §6.8.4.2).
    // The C++ constant-evaluation compatibility marker applies only to
    // the former. Both paths need a fresh binding on direct entry.
    if (!e.bypassable_local) unsupported(at, "past a declaration");
    if (!planned_bypasses_) {
      bypassed_locals_.insert(*e.bypassable_local);
      return;
    }
    const auto rec = in_.seqs.at(fn_.body.locals, *e.bypassable_local);
    const bool indeterminate = rec.flags & ast::local_flag::bypass_indeterminate;
    auto& binding = jump_bindings_.at(*e.bypassable_local);
    Place p = begin_object(e.place.type, indeterminate ? ir::Init::indeterminate : automatic_fill(rec),
                           ir::Storage::automatic, 0, ast::local_flag::decode_align(rec.flags));
    debug_.vars.at(binding.debug_index).nodes.push_back(last_node());
    begin_lifetime(p, indeterminate ? ir::Flags{} : flags);
    store(binding.address, p.ptr);
  }
  // Calls `destructor` on the object at `p`; an array's elements, the last first ([class.dtor]).
  void destroy(const Place& p, ast::EntityId destructor) {
    if (cls(p.type) == TypeClass::array) {
      ast::QualType e = facts_.element(p.type);
      if (normal_destruction_ && (unwinding_ || !normal_destruction_->cursor.tries.empty()) &&
          !std::ranges::binary_search(fn_.nonthrowing_functions, destructor)) {
        const NormalDestruction& destruction = *normal_destruction_;
        std::vector<Ending> pending(destruction.subobjects.begin(), destruction.subobjects.end());
        const auto outer = pending.size();
        for (std::uint64_t i = 0; i < facts_.bound(p.type); ++i)
          pending.push_back(subobject_ending(subobject(p, ir::Step::elem, uint32_t(i), e), destructor));
        destroy_subobjects(pending, outer, destruction);
        return;
      }
      for (std::uint64_t i = facts_.bound(p.type); i-- > 0;) destroy(subobject(p, ir::Step::elem, uint32_t(i), e), destructor);
      return;
    }
    if (const auto* e = base_entry(destructor, false)) {
      const ValueId self[] = {p.ptr, vtt_entry(e->vtt_index)};
      call_fn(destructor, facts_.int_type(), self, ImplicitObject::constructor_or_destructor, true);
      return;
    }
    ValueId self[] = {p.ptr};
    call_fn(destructor, facts_.int_type(), self, ImplicitObject::constructor_or_destructor, true);
  }
  Ending subobject_ending(Place place, ast::EntityId destructor) {
    Ending ending{place, destructor};
    ending.obligation = ++obligations_;
    return ending;
  }
  // End only the subobjects at and after `first`. The older prefix belongs to enclosing
  // arrays. It remains pending if a destructor in this level throws.
  void destroy_subobjects(std::span<const Ending> pending, std::size_t first, const NormalDestruction& parent) {
    for (std::size_t i = pending.size(); i-- > first;) {
      const Ending& member = pending[i];
      const NormalDestruction destruction{parent.cursor, parent.storage, pending.first(i)};
      Cleaning cleaning(*this, &destruction);
      destroy(member.place, member.destructor);
    }
  }
  // Ends the objects of the scopes above `depth`, innermost first; the scopes stay open.
  void exit_scopes(std::size_t depth) {
    for (std::size_t i = scopes_.size(); i-- > depth;)
      for (std::size_t j = scopes_[i].size(); j-- > 0;)
        if (!scopes_[i][j].obligation) end_scope_object(scopes_, temps_, tries_, i, j);
  }
  void end_scope_object(CleanupStack scopes, CleanupStack temps, std::span<const Try> tries,
                        std::size_t level, std::size_t entry) {
    const CleanupCursor cursor{scopes.first(level + 1), temps, tries, entry};
    end_lifetime(scopes[level][entry], &cursor);
  }

  // Full-expressions ([intro.execution]): the temporaries one materializes are destroyed at its
  // end, the last first ([class.temporary]/4).
  template <class Body>
  auto full_expression(Body&& f) {
    temps_.emplace_back();
    auto r = f();
    for (std::size_t j = temps_.back().size(); j-- > 0;) {
      const Ending& temporary = temps_.back()[j];
      if (temporary.obligation) continue;  // its `Obligation` has ended
      const CleanupCursor cursor{scopes_, temps_, tries_, j, true};
      if (temporary.conditional) if_nonnull(temporary.place.ptr, [&] { end_lifetime(temporary, &cursor); });
      else end_lifetime(temporary, &cursor);
    }
    temps_.pop_back();
    return r;
  }
  void push_scope() {
    scopes_.emplace_back();
    scope_ids_.push_back(next_scope_++);
  }
  void pop_scope() {
    if (live_) exit_scopes(scopes_.size() - 1);
    drop_scope();
  }
  // Closes the innermost scope whose objects every path has already ended.
  void drop_scope() {
    scopes_.pop_back();
    scope_ids_.pop_back();
  }

  // ------------------------------------------------------------------ the function

  void body() {
    ast::QualType fty = fn_.decl.type;
    auto params = in_.seqs.elements(fn_.decl.params);
    // The entry's value parameters: `this`, then the address of the object a class result
    // initializes ([stmt.return]), then the declared ones, a parameter of class type being the
    // address of its object, which the caller initializes ([expr.call]/7).
    std::vector<ir::Ty> entry{ir::Ty::state()};
    if (fn_.this_type) entry.push_back(vty(*fn_.this_type));
    if (fn_.vtt_parameter) {
      if (!fn_.this_type) throw Unsupported{"a VTT parameter without an object parameter"};
      entry.push_back(vty(vtt_type()));
    }
    ast::QualType rt = facts_.return_type(fty);
    if (cls(rt) == TypeClass::record || is_wasm_mp(rt)) {
      entry.push_back(vty(facts_.pointer_to(rt)));
      result_param_ = uint32_t(entry.size() - 1);  // 1 + its index among the value parameters
    }
    // The state has no mask bit. Count implicit value parameters before
    // assigning any by-value argument its bit in the 32-bit entry mask.
    if (params.size() > 33 - entry.size()) throw Unsupported{"more than 32 parameters"};
    for (const ast::ParamSema& p : params) {
      if (cls(p.type) == TypeClass::record || is_wasm_mp(p.type)) {
        entry.push_back(vty(facts_.pointer_to(p.type)));
        byval_params_ |= 1u << (entry.size() - 2);
      } else {
        entry.push_back(vty(p.type));
      }
    }
    enter(b_.add_block(entry));
    // the first declared parameter's block parameter
    uint32_t first = (fn_.this_type ? 2 : 1) + (fn_.vtt_parameter ? 1 : 0) + (result_param_ ? 1 : 0);
    if (fn_.this_type) this_ = b_.param(block_, 1);
    if (fn_.vtt_parameter) vtt_ = b_.param(block_, 2);
    if (result_param_) result_ = Place{b_.param(block_, result_param_), rt};
    loc_ = fn_.body_offset;
    if (fn_.adjusted_target != ast::EntityId::none) return adjusting_entry(first);
    pending_constructor_table_ = this_ ? fn_.constructor_table : ast::EntityId::none;
    push_scope();
    // The parameters are the first body locals (#41), named by `LocalRef` like the others.
    slots_.assign(in_.seqs.size(fn_.body.locals), std::nullopt);
    if (ast_.is<ast::OpenMpWorker>(fn_.body.tree)) {
      if constexpr (!F::evaluating_constants && requires { facts_.void_pointer_type(); }) {
        openmp_worker({fn_.body.tree, fn_.body_offset}, first);
        return;
      } else throw Unsupported{"an OpenMP worker outside native compilation"};
    }
    if (slots_.size() < params.size()) throw Unsupported{"a body whose locals do not start with the parameters"};
    for (uint32_t i = 0; i < params.size(); ++i) {
      if (facts_.is_reference(params[i].type)) {
        // A reference parameter is the address of its object, not an object ([dcl.ref]).
        slots_[i] = Place{b_.param(block_, i + first), facts_.referee(params[i].type)};
        continue;
      }
      if (cls(params[i].type) == TypeClass::record || is_wasm_mp(params[i].type)) {
        // The caller's object: it begins and ends its lifetime there (Itanium C++ ABI §3.1.2).
        slots_[i] = Place{b_.param(block_, i + first), params[i].type};
        continue;
      }
      Place p = begin_object(params[i].type, ir::Init::indeterminate);
      debug_.vars.push_back({ir::LocalId(i), {last_node()}});
      store(p, b_.param(block_, i + first));
      start_lifetime(p);
      slots_[i] = p;
    }
    // The thunk imports known values and supported opaque record identities. Other
    // scalar objects have ended lifetimes and other record slots stay absent.
    for (uint32_t i = 0; fn_.thunk && i < slots_.size(); ++i) {
      if (slots_[i]) continue;
      const ast::LocalRec rec = in_.seqs.at(fn_.body.locals, i);
      // A block-scope static keeps its identity when the thunk evaluates an initializer.
      if (rec.entity != ast::EntityId::none || (rec.flags & ast::local_flag::requires_parameter)) continue;
      ast::QualType t = rec.type;
      if (std::ranges::binary_search(fn_.opaque_record_locals, i)) {
        const bool reference = facts_.is_reference(t);
        const Place p = begin_object(reference ? facts_.referee(t) : t, ir::Init::indeterminate);
        ir::Flags flags = ir::bit(ir::Flag::outside_unknown);
        if (reference) flags |= ir::bit(ir::Flag::unknown_reference);
        begin_lifetime(p, flags);
        slots_[i] = p;
        continue;
      }
      // A record, or an array of scalars, with a known value: a constexpr local of the enclosing
      // frame ([expr.const]), its elements from that value. (An array of records is not
      // imported yet: #1872.)
      if (cls(t) == TypeClass::record || (cls(t) == TypeClass::array && scalar_array(t))) {
        if (i >= fn_.local_values.size() || !fn_.local_values[i]) continue;
        const auto value = *fn_.local_values[i];
        if (!in_.values.is<ast::VAggregate>(value)) continue;
        const auto type = in_.values.get<ast::VAggregate>(value).type;
        if (!same_type(ast::without_cv(t), ast::without_cv(type))) continue;
        const Place p = begin_object(t, ir::Init::indeterminate);
        initialize_constant({p.ptr, type}, value);
        begin_lifetime(p, ir::bit(ir::Flag::outside_lifetime));
        slots_[i] = p;
        continue;
      }
      if (cls(t) == TypeClass::array || facts_.is_reference(t) ||
          in_.types.is<ast::TMemberPtr>(in_.types.canon(t)) ||
          in_.types.is<ast::TBitInt>(in_.types.canon(t)) ||
          in_.types.is<ast::TComplex>(in_.types.canon(t)))
        continue;
      // An enclosing automatic nullptr_t can be converted without reading its object (CWG 2907).
      // Give that synthetic object ordinary automatic storage's initial fill ([basic.indet]).
      bool automatic_nullptr = is_nullptr(t);
      Place p = begin_object(t, automatic_nullptr ? automatic_fill(rec) : ir::Init::indeterminate);
      if (i < fn_.local_values.size() && fn_.local_values[i]) {
        store(initializing_place(p), constant(t, *fn_.local_values[i]));
        start_lifetime(p);
      } else {
        ValueId ops[] = {p.ptr};
        std::uint64_t imms[] = {word(ty(p.type))};
        stateful(ir::Op::obj__begin, {}, ops, imms);
        stateful(ir::Op::obj__end, {}, ops);
      }
      slots_[i] = p;
    }
    // The binding dominates every jump target. The object itself gets fresh storage each time
    // its lifetime begins ([stmt.dcl]/2).
    if (planned_bypasses_)
      for (uint32_t local : *planned_bypasses_) {
        ast::QualType type = in_.seqs.at(fn_.body.locals, local).type;
        Place binding = begin_object(facts_.pointer_to(type), ir::Init::indeterminate);
        start_lifetime(binding);
        jump_bindings_.emplace(local, JumpBinding{binding});
      }
    if (fn_.body.tree != ast::NodeId::none && ast_.is<ast::CoroutineBody>(fn_.body.tree)) {
      coroutine_body({fn_.body.tree, fn_.body_offset}, params);
      if (!gotos_.empty()) throw Unsupported{"a goto to a label that is not defined"};
      return;
    }
    if (capture_) {
      full_expression([&] {
        const At thunk{fn_.body.tree, fn_.body_offset};
        slots_[capture_->local] = lvalue(child(thunk, capture_->receiver));
        const ValueId range[] = {rvalue(child(thunk, capture_->size)), rvalue(child(thunk, capture_->data))};
        // This generated call is observed by the interpreter before the receiver is destroyed.
        const std::uint64_t imms[] = {word(ast::EntityId::none), 0, 0, 0};
        capture_->site = stateful(ir::Op::call, {}, range, imms);
        return 0;
      });
    } else stmt({fn_.body.tree, fn_.body_offset});
    if (!gotos_.empty()) throw Unsupported{"a goto to a label that is not defined"};  // sema rejects it
    if (live_) {
      // C++ fallthrough ([stmt.return]): `main` returns 0 ([basic.start.main]); any other
      // function that returns a value has undefined behaviour.
      ast::QualType ret = facts_.return_type(fty);
      if (fn_.returns_this && this_) {
        ret_(*this_);
      } else if (cls(ret) == TypeClass::void_) {
        ret_({});
      } else if (facts_.is_main(fn_.entity)) {
        ValueId zero = int_constant(ret, 0);
        ret_(zero);
      } else if (fn_.body.discardable_fallthrough) {
        // N3096 §6.9.1p12. Return to the caller with a typed ABI placeholder.
        // Only using that missing result would have undefined behavior.
        ret_(zero(ret));
      } else {
        emit(ir::Op::unreachable, {}, {});
        live_ = false;
      }
    }
  }

  // ------------------------------------------------------------------ coroutines

  // A coroutine ([dcl.fct.def.coroutine]/5–13; docs/design/coroutines.md): one unsplit body, which
  // `lower` splits into the ramp, resume and destroy functions. The ramp allocates the frame,
  // copies the parameters into it and constructs the promise there, then keeps
  // get_return_object()'s result; `coro.start` runs the body until it first suspends or ends.
  // The body owns the frame: each way out of it destroys what is alive, then the promise and the
  // copies, and frees the frame. The ramp then makes its result, touching only its own stack.
  void coroutine_body(At a, std::span<const ast::ParamSema> params) {
    const auto cb = get<ast::CoroutineBody>(a);
    std::vector<At> parts, copies;
    for (ast::Child c : ast_.children(cb.parts)) parts.push_back(child(a, c));
    for (ast::Child c : ast_.children(cb.copies)) copies.push_back(child(a, c));
    const auto part = [&](ast::CoroutinePart p) { return parts.at(std::to_underlying(p)); };
    coroutine_.emplace();
    coroutine_->originals = slots_;
    const ValueId memory = full_expression([&] { return rvalue(part(ast::CoroutinePart::allocation)); });
    const ast::QualType rt = facts_.return_type(fn_.decl.type);
    // /10: when the allocation returns null, the coroutine returns at once with
    // get_return_object_on_allocation_failure()'s result, before any frame object exists.
    if (const At failure = part(ast::CoroutinePart::allocation_failure); failure.id != NodeId::none) {
      const ir::BlockId failed = new_block(), allocated = new_block();
      cond_br(pure(ir::Op::tobool, facts_.bool_type(), {memory}), edge(allocated), edge(failed));
      enter(failed);
      if (cls(rt) == TypeClass::void_) {
        full_expression([&] { discard(failure); return 0; });
        ret_(std::nullopt);
      } else if (result_) {
        full_expression([&] { initialize(*result_, failure, false); return 0; });
        ret_(std::nullopt);
      } else {
        ret_(full_expression([&] { return rvalue(failure); }));
      }
      enter(allocated);
    }
    // The frame's own objects: the copies (/13), which the body names instead of the parameters,
    // and the promise (/5).
    push_scope();
    for (At c : copies) {
      Position at(*this, c.offset);
      local_var(c);
    }
    for (uint32_t i = 0, k = 0; i < params.size(); ++i)
      if (!facts_.is_reference(params[i].type)) slots_[i] = slots_[get<ast::LocalVar>(copies.at(k++)).local];
    local_var(part(ast::CoroutinePart::promise));
    const ValueId begin[] = {memory, slots_[cb.promise]->ptr};
    stateful(ir::Op::coro__begin, {}, begin);
    std::vector<Ending> frame = std::move(scopes_.back());
    drop_scope();
    // /7: get_return_object() initializes the result directly, or is kept for the conversion.
    push_scope();
    const At gro = part(ast::CoroutinePart::get_return_object);
    std::optional<ValueId> result;
    if (is<ast::LocalVar>(gro)) local_var(gro);
    else if (cls(rt) == TypeClass::void_) full_expression([&] { discard(gro); return 0; });
    else if (result_) full_expression([&] { initialize(*result_, gro, false); return 0; });
    else result = full_expression([&] { return rvalue(gro); });
    const ir::BlockId body = new_block(), ramp = new_block();
    const ValueId state[] = {state_};
    const ir::SuccRef start[] = {{body, {}}, {ramp, {}}};
    emit(ir::Op::coro__start, {}, state, {}, 0, start);
    live_ = false;

    // The body, with the frame's objects in a scope of their own.
    enter(body);
    push_scope();
    scopes_.back() = std::move(frame);
    coroutine_->frame_depth = scopes_.size() - 1;
    coroutine_->final_block = new_block();
    coroutine_->deallocation = part(ast::CoroutinePart::deallocation);
    full_expression([&] { discard(part(ast::CoroutinePart::initial)); return 0; });
    stmt(part(ast::CoroutinePart::body));
    if (live_) {
      // Flowing off the end is `co_return;` when return_void is declared ([stmt.return.coroutine]/3).
      const At fall = part(ast::CoroutinePart::return_void);
      if (fall.id != NodeId::none) {
        full_expression([&] { discard(fall); return 0; });
        exit_scopes(coroutine_->frame_depth + 1);
        br(coroutine_->final_block);
      } else {
        emit(ir::Op::unreachable, {}, {});
        live_ = false;
      }
    }
    enter(coroutine_->final_block);
    full_expression([&] { discard(part(ast::CoroutinePart::final_)); return 0; });
    coroutine_end();
    drop_scope();

    // The ramp's result, after the body first suspends or ends.
    enter(ramp);
    const At conversion = part(ast::CoroutinePart::conversion);
    if (conversion.id != NodeId::none) {
      if (result_) full_expression([&] { initialize(*result_, conversion, false); return 0; });
      else result = full_expression([&] { return rvalue(conversion); });
    }
    pop_scope();
    ret_(cls(rt) == TypeClass::void_ || result_ ? std::nullopt : result);
  }

  // The end of a coroutine: the frame's objects are destroyed, the frame is freed, and control
  // returns to the resumer.
  void coroutine_end() {
    exit_scopes(coroutine_->frame_depth);
    full_expression([&] { discard(coroutine_->deallocation); return 0; });
    const ValueId state[] = {state_};
    emit(ir::Op::coro__end, {}, state);
    live_ = false;
  }

  // An await expression ([expr.await]/5): `resume` makes its result from await_resume().
  template <class Resume>
  auto co_await_(At a, Resume&& resume) {
    if (!coroutine_) unsupported(a, "outside a coroutine body");
    const auto ca = get<ast::CoAwait>(a);
    std::vector<At> parts;
    for (ast::Child c : ast_.children(ca.parts)) parts.push_back(child(a, c));
    // e: the awaiter, `o` after its materialization.
    slots_.at(ca.awaiter) = lvalue(parts.at(std::to_underlying(ast::AwaitPart::operand)));
    const ValueId ready = rvalue(parts.at(std::to_underlying(ast::AwaitPart::ready)));
    const ir::BlockId suspend = new_block(), resumed = new_block(), destroyed = new_block();
    cond_br(ready, edge(resumed), edge(suspend));
    // The coroutine is suspended from `coro.save` on; `await_suspend` may already resume or
    // destroy it, so nothing after the call touches the frame (D5 of the design).
    enter(suspend);
    const bool final = ca.kind == ast::AwaitKind::final_;
    const std::uint32_t index = coroutine_->next_index++;
    const std::uint64_t save[] = {index, final ? 1u : 0u};
    stateful(ir::Op::coro__save, {}, {}, save);
    // Resuming a coroutine at its final suspend point is undefined ([coroutine.handle.resumption]).
    const ir::BlockId resume_at = final ? new_block() : resumed;
    const At suspend_call = parts.at(std::to_underlying(ast::AwaitPart::suspend));
    switch (ca.suspend) {
      case ast::SuspendKind::void_:
        full_expression([&] { discard(suspend_call); return 0; });
        suspend_point(ir::Op::coro__suspend, std::nullopt, index, resume_at, destroyed);
        break;
      case ast::SuspendKind::bool_: {
        // `false` resumes the coroutine at once.
        const ValueId suspends = full_expression([&] { return rvalue(suspend_call); });
        const ir::BlockId go = new_block();
        cond_br(suspends, edge(go), edge(resumed));
        enter(go);
        suspend_point(ir::Op::coro__suspend, std::nullopt, index, resume_at, destroyed);
        break;
      }
      case ast::SuspendKind::handle: {
        // The returned handle's coroutine is resumed in place of this one (a tail call).
        const ValueId address = full_expression([&] { return rvalue(suspend_call); });
        suspend_point(ir::Op::coro__transfer, address, index, resume_at, destroyed);
        break;
      }
    }
    if (final) {
      enter(resume_at);
      emit(ir::Op::unreachable, {}, {});
      live_ = false;
    }
    // Destroying the coroutine here ends every object alive at this point, innermost first.
    enter(destroyed);
    for (auto level = temps_.rbegin(); level != temps_.rend(); ++level)
      for (auto t = level->rbegin(); t != level->rend(); ++t) {
        if (t->obligation) continue;
        if (t->conditional) if_nonnull(t->place.ptr, [&] { end_lifetime(*t); });
        else end_lifetime(*t);
      }
    coroutine_end();
    enter(resumed);
    return resume(parts.at(std::to_underlying(ast::AwaitPart::resume)));
  }

  void suspend_point(ir::Op op, std::optional<ValueId> address, std::uint32_t index, ir::BlockId resume,
                     ir::BlockId destroy) {
    std::vector<ValueId> ops{state_};
    if (address) ops.push_back(*address);
    const std::uint64_t imms[] = {index};
    const ir::SuccRef succs[] = {{resume, {}}, {destroy, {}}};
    emit(op, {}, ops, imms, 0, succs);
    live_ = false;
  }

  ir::NodeId last_node() const { return ir::NodeId(uint32_t(debug_.loc.size() - 1)); }

  // Whether a base-object variant leaves the base subobject of `type` (field `~0u`) to the most
  // derived class: a virtual base ([class.base.init]/7, [class.dtor]/13). A direct nonvirtual base
  // of the same class is its own (#2511).
  bool skipped_base(std::uint32_t field, ast::QualType type, bool virtual_) {
    return field == ~0u && virtual_ && !fn_.skipped_bases.empty() &&
           std::ranges::contains(fn_.skipped_bases, facts_.class_entity(type));
  }
  // A base subobject of `self`: the virtual base of class `type` at its offset in the complete
  // object, or the direct nonvirtual base.
  Place base_subobject(Place self, ast::QualType type, bool virtual_) {
    return subobject(self, virtual_ ? ir::Step::vbase : ir::Step::base, std::to_underlying(facts_.class_entity(type)), type);
  }

  // The destructor a `DestroyMember` calls: a base's base-object entry if it has one.
  ast::EntityId member_destructor(At m) {
    const auto d = get<ast::DestroyMember>(m);
    return d.field == ~0u ? base_destructor(d.destructor) : d.destructor;
  }

  // The subobject a destructor's `DestroyMember` destroys: a member, or a base (field `~0u`).
  Place destroyed_member(At m) {
    auto d = get<ast::DestroyMember>(m);
    Place self{*this_, facts_.pointee(*fn_.this_type)};
    return d.field == ~0u ? base_subobject(self, d.type, d.virtual_) : subobject(self, ir::Step::field, d.field, d.type);
  }

  void ret_(std::optional<ValueId> v) {
    exit_scopes(0);
    // The destructor body already ended its locals and try blocks. Only the still-live
    // members and bases remain for the epilogue ([class.dtor]/13, [except.ctor]/3).
    if (!epilogue_.empty()) {
      std::vector<Ending> pending;
      for (auto m = epilogue_.rbegin(); m != epilogue_.rend(); ++m)
        pending.push_back(subobject_ending(destroyed_member(*m), member_destructor(*m)));
      const CleanupCursor cursor{{}, {}, {}, 0};
      destroy_subobjects(pending, 0, NormalDestruction{cursor, std::nullopt});
    }
    std::vector<ValueId> ops{state_};
    if (v) ops.push_back(*v);
    emit(ir::Op::ret, {}, ops);
    live_ = false;
  }

  // ------------------------------------------------------------------ statements

  template <class T>
  T get(At a) {
    return ast_.get<T>(a.id);
  }
  template <class T>
  bool is(At a) {
    return ast_.is<T>(a.id);
  }
  static At child(At parent, ast::Child c) { return {c.id, parent.offset + c.at}; }
  std::string kind_name(At a) {
    std::string name;
    ast::dispatch<ast::Nodes>(ast::kind_of(a.id), [&]<class T>(std::type_identity<T>) {
      name = std::meta::identifier_of(^^T);
    });
    return name;
  }
  [[noreturn]] void unsupported(At a, std::string_view what = {}) {
    throw Unsupported{what.empty() ? kind_name(a) : std::format("{} {}", kind_name(a), what)};
  }

  // Positions every node emitted while `a` is generated at `a`, and restores the outer position.
  // Inside another item's tree (`pinned_`), every node keeps the outer position.
  struct Position {
    Gen& g;
    uint32_t saved;
    Position(Gen& gen, uint32_t at) : g(gen), saved(gen.loc_) {
      if (g.pinned_ == 0) g.loc_ = at;
    }
    ~Position() { g.loc_ = saved; }
  };
  template <class Body>
  auto pinned(Body&& f) {
    ++pinned_;
    struct Unpin {
      int& n;
      ~Unpin() { --n; }
    } unpin{pinned_};
    return f();
  }

  template <class Body>
  auto with_default_source(At a, Body&& f) {
    const auto context = get<ast::DefaultSourceContext>(a);
    struct Restore {
      uint32_t& line;
      uint32_t saved_line;
      ast::ConstId& descriptor;
      ast::ConstId saved_descriptor;
      ~Restore() {
        line = saved_line;
        descriptor = saved_descriptor;
      }
    } restore{source_line_, source_line_, source_descriptor_, source_descriptor_};
    if (source_line_ == 0) source_line_ = context.line;
    if (source_descriptor_ == ast::ConstId::none) source_descriptor_ = context.descriptor_address;
    return f(child(a, context.arg));
  }

  // A substatement is in a scope of its own even if it is not a compound statement ([stmt.pre]).
  void substmt(At a) {
    push_scope();
    stmt(a);
    pop_scope();
  }

  // [except.pre], [except.handle]: an exception from the compound statement goes, through the
  // pads of the objects created in it, to the try block's dispatch (`Try`). It tests the handlers
  // in order ([except.handle]/4) with `eh.match`; the first that matches enters its handler
  // (`catch.begin`), which ends the catch at each exit from it (`Ending::end_catch`). catch (...)
  // matches every exception. With no handler matching, the exception goes on, through the pads of
  // the objects between, to the enclosing try block's dispatch ([except.throw]/2), or leaves the
  // frame: it resumes unwinding, or in a noexcept frame calls std::terminate ([except.spec]/5).
  void try_block(At a) {
    const auto block = get<ast::TryBlock>(a);
    const auto handlers = ast_.children(block.handlers);
    for (const auto& h : handlers) {
      const At handler_at = child(a, h);
      const auto handler = get<ast::Handler>(handler_at);
      if (handler.kind == ast::HandlerKind::catch_all) continue;
      if (handler.kind == ast::HandlerKind::typed) {
        const bool class_object = cls(handler_object_type(handler.type)) == TypeClass::record;
        // Nonclass handlers bind a value. Pointer references have different ABI rules.
        if (!facts_.is_reference(handler.type) || class_object) {
          if (std::ranges::binary_search(fn_.handler_types, handler_match_type(handler.type))) continue;
          if (class_object) unsupported(handler_at, "of a class whose type information the unit cannot name");
        }
      }
      unsupported(handler_at, "of a type without native handler support");
    }
    const ir::Ty caught_params[] = {ir::Ty::state(), ir::Ty::exn()};
    const ir::BlockId dispatch = b_.add_block(caught_params);
    const ir::BlockId after = new_block();
    tries_.push_back({dispatch, scopes_.size(), temps_.size()});
    stmt(child(a, block.body));
    tries_.pop_back();
    if (live_) br(after);

    enter(dispatch);
    const ValueId exception = b_.param(dispatch, 1);
    const ValueId operands[] = {exception};
    const auto void_type = ast::builtin(facts_.interners(), ast::Builtin::void_);
    const ir::Ty matched[] = {vty(facts_.bool_type())};
    bool caught_all = false;
    for (const auto& h : handlers) {
      const At handler_at = child(a, h);
      const auto handler = get<ast::Handler>(handler_at);
      caught_all = handler.kind == ast::HandlerKind::catch_all;
      const ast::QualType object_type = caught_all ? void_type : handler_object_type(handler.type);
      const std::uint64_t type[] = {word(caught_all ? void_type : handler_match_type(handler.type))};
      const auto match = stateful(ir::Op::eh__match, matched, operands, type, caught_all ? ir::bit(ir::Flag::catch_all) : 0);
      if (!caught_all) {
        const ir::BlockId entered = new_block(), next = new_block();
        cond_br(b_.result(match, 1), edge(entered), edge(next));
        enter(entered);
        handle(handler_at, handler, exception, object_type);
        if (live_) br(after);
        enter(next);
        continue;
      }
      // catch (...) is the last handler ([except.handle]/6).
      handle(handler_at, handler, exception, object_type);
      if (live_) br(after);
      break;
    }
    if (!caught_all) {
      // No handler of this try block matched.
      ir::BlockId next;
      if (!tries_.empty()) next = landing_pad(pending_cleanups(tries_.back().scopes, tries_.back().temps), tries_.back().dispatch);
      else if (unwinding_) next = landing_pad(pending_cleanups(), resume_pad());
      else next = terminate_pad();
      br(next, {exception});
    }
    enter(after);
  }
  // The adjusted exception object keeps a reference handler's qualifiers. A value handler's
  // top-level qualifiers apply to the parameter it constructs ([except.handle]).
  ast::QualType handler_object_type(ast::QualType type) {
    return facts_.is_reference(type) ? facts_.referee(type) : ty(type);
  }
  // The type `eh.match` names, unqualified ([except.handle]/3).
  ast::QualType handler_match_type(ast::QualType type) { return ast::without_cv(ty(handler_object_type(type))); }
  // A reference binds to the adjusted exception object `__cxa_begin_catch` returns. A class
  // parameter is initialized before that call activates the handler (Itanium EH ABI §2.5.3).
  void handle(At handler_at, const ast::Handler& handler, ValueId exception, ast::QualType object_type) {
    Position position(*this, handler_at.offset);
    // A pointer handler gets the adjusted pointer value itself. Other handlers get the
    // adjusted object's address.
    const bool pointer_value = cls(object_type) == TypeClass::pointer;
    const ir::Ty object[] = {vty(pointer_value ? object_type : facts_.pointer_to(object_type))};
    const ValueId operands[] = {exception};
    push_scope();
    Ending active{};
    active.place.ptr = exception;
    active.end_catch = true;
    scopes_.back().push_back(active);
    if (handler.parameter.id != NodeId::none) {
      const auto adjusted = stateful(ir::Op::catch__object, object, operands);
      slots_[handler.exception_object] = Place{b_.result(adjusted, 1), object_type};
      // Any exception from the initialization terminates before the handler becomes active
      // ([except.terminate]). This try has no unwinding cleanups.
      tries_.push_back({terminate_pad(/*match_all=*/true), scopes_.size(), temps_.size()});
      local_var(child(handler_at, handler.parameter));
      tries_.pop_back();
    }
    const auto begin = stateful(ir::Op::catch__begin, object, operands);
    if (handler.parameter.id == NodeId::none && handler.kind == ast::HandlerKind::typed && handler.local < slots_.size()) {
      const ValueId adjusted = b_.result(begin, 1);
      if (facts_.is_reference(handler.type)) {
        slots_[handler.local] = Place{adjusted, object_type};
      } else {
        const Place parameter = begin_object(object_type, ir::Init::indeterminate);
        const ValueId value = pointer_value ? adjusted : load(Place{adjusted, object_type});
        store(initializing_place(parameter), value);
        start_lifetime(parameter);
        slots_[handler.local] = parameter;
      }
    }
    stmt(child(handler_at, handler.body));
    pop_scope();
  }
  // Activate the exception before calling std::terminate ([except.handle]). An exception from
  // handler initialization has a catch-all action so the personality selects this frame.
  ir::BlockId terminate_pad(bool match_all = false) {
    auto& pad = match_all ? handler_init_terminate_pad_ : terminate_pad_;
    if (pad) return *pad;
    if (fn_.terminate == ast::EntityId::none) throw Unsupported{"a terminating handler without std::terminate"};
    const ir::Ty params[] = {ir::Ty::state(), ir::Ty::exn()};
    pad = b_.add_block(params);
    const auto saved_block = block_;
    const auto saved_state = state_;
    const bool saved_live = live_;
    enter(*pad);
    const auto void_type = ast::builtin(facts_.interners(), ast::Builtin::void_);
    const ir::Ty object[] = {vty(facts_.pointer_to(void_type))};
    const ValueId exception[] = {b_.param(*pad, 1)};
    if (match_all) {
      const ir::Ty matched[] = {vty(facts_.bool_type())};
      const std::uint64_t type[] = {word(void_type)};
      stateful(ir::Op::eh__match, matched, exception, type, ir::bit(ir::Flag::catch_all));
    }
    stateful(ir::Op::catch__begin, object, exception);
    const std::uint64_t imms[] = {word(fn_.terminate), 0, 0, 0};
    stateful(ir::Op::call, {}, {}, imms, ir::bit(ir::Flag::not_constexpr));
    emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::not_constexpr));
    block_ = saved_block;
    state_ = saved_state;
    live_ = saved_live;
    return *pad;
  }

  void hosted_catch(At a) {
    const auto trial = get<ast::TryBlock>(a);
    const At protected_body = child(a, trial.body);
    const At normal_return = child(protected_body, ast_.children(get<ast::Compound>(protected_body).stmts).front());
    const At call_at = child(normal_return, get<ast::Return>(normal_return).value);
    const auto call = get<ast::Call>(call_at);
    const At handler_at = child(a, ast_.children(trial.handlers).front());
    const auto handler = get<ast::Handler>(handler_at);
    const auto normal = b_.add_block({});
    const ir::Ty caught[] = {ir::Ty::state(), ir::Ty::exn()};
    const auto exceptional = b_.add_block(caught);
    const ValueId arg = argument(child(call_at, ast_.children(call.args).front()));
    const ValueId args[] = {state_, arg};
    const ir::Ty results[] = {ir::Ty::state(), vty(call.info.type)};
    const std::uint64_t imms[] = {word(call.function), 0, 0, 0};
    const ir::SuccRef succs[] = {{normal, {}}, {exceptional, {}}};
    ir::NodeId invoke;
    {
      Position position(*this, call_at.offset);
      invoke = emit(ir::Op::invoke, results, args, imms, ir::bit(ir::Flag::not_constexpr), succs);
    }

    // The normal edge has no arguments and carries the invoke's own state and value.
    block_ = normal;
    state_ = b_.result(invoke, 0);
    ret_(b_.result(invoke, 1));

    enter(exceptional);
    const ValueId exception[] = {b_.param(exceptional, 1)};
    const auto binding = fn_.catch_int_binding;
    const auto type = binding ? ast::without_cv(in_.canonical(in_.seqs.at(fn_.body.locals, *binding).type)) : handler.type;
    const ir::Ty object[] = {vty(facts_.pointer_to(type))};
    const auto begin = stateful(ir::Op::catch__begin, object, exception);
    if (binding) {
      // [except.handle]: the by-value binding only supplies this return value.
      // Take its copy while the adjusted exception object is still alive.
      const auto value = load({b_.result(begin, 1), type});
      stateful(ir::Op::catch__end, {}, exception);
      ret_(value);
      return;
    }
    stateful(ir::Op::catch__end, {}, exception);
    stmt(child(handler_at, handler.body));
  }

  // A virtual base subobject of `*object` ([class.mi]), at the offset its vbase offset entry
  // holds: entry `index` is `index + 3` words before the address point that the vptr at offset
  // zero of `*object` holds (Itanium C++ ABI §2.5.2). `to` is a pointer to the base.
  ValueId virtual_base_address(At a, ValueId object, ast::QualType to, std::uint32_t index) {
    if constexpr (F::evaluating_constants) unsupported(a, "through a virtual base in constant evaluation");
    if (fn_.thunk) unsupported(a, "through a virtual base in constant evaluation");
    return pure(ir::Op::ptr_cast, to, {virtual_base_bytes(object, index)}, {word(ty(to))});
  }
  ValueId virtual_base_bytes(ValueId object, std::uint32_t index) {
    const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const auto diff = facts_.ptrdiff_type();
    const auto entry_type = facts_.pointer_to(diff);
    const auto vptr_type = facts_.pointer_to(entry_type);
    const ValueId vptr = pure(ir::Op::ptr_cast, vptr_type, {object}, {word(ty(vptr_type))});
    const ValueId table = load({vptr, entry_type});
    const ValueId at = int_constant(diff, -std::int64_t(index) - 3);
    const ValueId entry = pure(ir::Op::ptr_add, entry_type, {table, at}, {word(ty(diff))});
    const ValueId offset = load({entry, diff});
    const auto bytes_type = facts_.pointer_to(byte);
    const ValueId bytes = pure(ir::Op::ptr_cast, bytes_type, {object}, {word(ty(bytes_type))});
    return pure(ir::Op::ptr_add, bytes_type, {bytes, offset}, {word(ty(byte))});
  }

  // A VTT: the address of an array of vptr values (Itanium C++ ABI §2.6).
  ast::QualType vtt_type() {
    const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    return facts_.pointer_to(facts_.pointer_to(byte));
  }
  // The address of entry `index` of this class's VTT: the VTT parameter's, or `vtt_table`'s.
  ValueId vtt_entry(std::uint32_t index) {
    const auto type = vtt_type();
    ValueId vtt;
    if (vtt_) {
      vtt = *vtt_;
    } else {
      if (fn_.vtt_table == ast::EntityId::none) throw Unsupported{"a sub-VTT without a VTT"};
      vtt = pure(ir::Op::global, type, {}, {word(fn_.vtt_table)});
    }
    if (index == 0) return vtt;
    const auto at = int_constant(facts_.ptrdiff_type(), std::int64_t(index));
    return pure(ir::Op::ptr_add, type, {vtt, at}, {word(ty(facts_.pointee(type)))});
  }
  const FunctionInput::BaseEntry* base_entry(ast::EntityId f, bool complete) const {
    for (const FunctionInput::BaseEntry& e : fn_.base_entries)
      if ((complete ? e.complete : e.base_object) == f) return &e;
    return nullptr;
  }
  // The destructor that destroys a base subobject of type `type`: its base-object entry for a
  // base with virtual bases (`destroy` passes the sub-VTT).
  ast::EntityId base_destructor(ast::EntityId destructor) const {
    const auto* e = base_entry(destructor, true);
    return e ? e->base_object : destructor;
  }

  // Itanium ABI §2.5.2: offset-to-top and RTTI precede the table's address point, which the
  // vptr at offset zero of `*this` holds. A base-object variant's VTT holds it instead (§2.6.1).
  void install_vptr(ast::EntityId table_entity) {
    const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const auto table_type = facts_.pointer_to(byte);
    const auto vptr_type = facts_.pointer_to(table_type);
    const auto vptr = pure(ir::Op::ptr_cast, vptr_type, {*this_}, {word(ty(vptr_type))});
    if (vtt_) {
      store({vptr, table_type}, load({*vtt_, table_type}));
      // The secondary vptrs, some of them in virtual bases found through the table just installed.
      const auto bytes_type = facts_.pointer_to(byte);
      for (const FunctionInput::VttVptr& secondary : fn_.vtt_vptrs) {
        ValueId at = secondary.vbase ? virtual_base_bytes(*this_, *secondary.vbase)
                                     : pure(ir::Op::ptr_cast, bytes_type, {*this_}, {word(ty(bytes_type))});
        const auto offset = int_constant(facts_.ptrdiff_type(), std::int64_t(secondary.offset));
        at = pure(ir::Op::ptr_add, bytes_type, {at, offset}, {word(ty(byte))});
        const auto slot = pure(ir::Op::ptr_cast, vptr_type, {at}, {word(ty(vptr_type))});
        store({slot, table_type}, load({vtt_entry(secondary.vtt_index), table_type}));
      }
      // The others from the class's own table group: they do not depend on the complete class.
      if (fn_.secondary_vptrs.empty()) return;
      const auto table = pure(ir::Op::global, table_type, {}, {word(table_entity)});
      const auto bytes = pure(ir::Op::ptr_cast, bytes_type, {*this_}, {word(ty(bytes_type))});
      for (const FunctionInput::SecondaryVptr& secondary : fn_.secondary_vptrs) {
        const auto at = int_constant(facts_.ptrdiff_type(), std::int64_t(secondary.object_offset));
        const auto field = pure(ir::Op::ptr_add, bytes_type, {bytes, at}, {word(ty(byte))});
        const auto slot = pure(ir::Op::ptr_cast, vptr_type, {field}, {word(ty(vptr_type))});
        const auto point = int_constant(facts_.ptrdiff_type(), std::int64_t(secondary.address_point));
        store({slot, table_type}, pure(ir::Op::ptr_add, table_type, {table, point}, {word(ty(byte))}));
      }
      return;
    }
    const auto table = pure(ir::Op::global, table_type, {}, {word(table_entity)});
    const std::uint64_t point = fn_.address_point ? fn_.address_point : std::uint64_t(2) * facts_.target().pointer_size;
    const auto header_size = int_constant(facts_.ptrdiff_type(), std::int64_t(point));
    const auto address_point = pure(ir::Op::ptr_add, table_type, {table, header_size}, {word(ty(byte))});
    store({vptr, table_type}, address_point);
    const auto bytes_type = facts_.pointer_to(byte);
    const auto bytes = pure(ir::Op::ptr_cast, bytes_type, {*this_}, {word(ty(bytes_type))});
    for (const FunctionInput::SecondaryVptr& secondary : fn_.secondary_vptrs) {
      const auto at = int_constant(facts_.ptrdiff_type(), std::int64_t(secondary.object_offset));
      const auto field = pure(ir::Op::ptr_add, bytes_type, {bytes, at}, {word(ty(byte))});
      const auto slot = pure(ir::Op::ptr_cast, vptr_type, {field}, {word(ty(vptr_type))});
      const auto point = int_constant(facts_.ptrdiff_type(), std::int64_t(secondary.address_point));
      store({slot, table_type}, pure(ir::Op::ptr_add, table_type, {table, point}, {word(ty(byte))}));
    }
  }

  // A this-adjusting entry (`FunctionInput::adjusted_target`): the scalar arguments pass through.
  void adjusting_entry(std::uint32_t first) {
    if (!this_) throw Unsupported{"a this-adjusting entry without an object parameter"};
    if (facts_.ellipsis_after(fn_.adjusted_target)) throw Unsupported{"a this-adjusting entry of a variadic function"};
    const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const auto bytes_type = facts_.pointer_to(byte);
    const auto bytes = pure(ir::Op::ptr_cast, bytes_type, {*this_}, {word(ty(bytes_type))});
    const auto by = int_constant(facts_.ptrdiff_type(), fn_.this_adjustment);
    auto moved = pure(ir::Op::ptr_add, bytes_type, {bytes, by}, {word(ty(byte))});
    if (fn_.vcall_offset) {
      // this += *(ptrdiff_t*)(*(char**)this - vcall_offset)
      const auto table_type = facts_.pointer_to(byte);
      const auto vptr_type = facts_.pointer_to(table_type);
      const auto vptr = pure(ir::Op::ptr_cast, vptr_type, {moved}, {word(ty(vptr_type))});
      const auto table = load({vptr, table_type});
      const auto back = int_constant(facts_.ptrdiff_type(), -std::int64_t(fn_.vcall_offset));
      const auto entry = pure(ir::Op::ptr_add, table_type, {table, back}, {word(ty(byte))});
      const auto offset_type = facts_.pointer_to(facts_.ptrdiff_type());
      const auto offset = load({pure(ir::Op::ptr_cast, offset_type, {entry}, {word(ty(offset_type))}), facts_.ptrdiff_type()});
      moved = pure(ir::Op::ptr_add, bytes_type, {moved, offset}, {word(ty(byte))});
    }
    // The overrider takes the same value parameters after `this`: the caller's result address
    // and its argument objects' addresses pass through, so nothing is copied ([expr.call]/7).
    std::vector<ValueId> args{pure(ir::Op::ptr_cast, *fn_.this_type, {moved}, {word(ty(*fn_.this_type))})};
    if (result_param_) args.push_back(result_->ptr);
    for (std::uint32_t i = 0, n = std::uint32_t(in_.seqs.size(fn_.decl.params)); i < n; ++i)
      args.push_back(b_.param(block_, first + i));
    const ast::QualType result = (fn_.returns_this && fn_.this_type) ? *fn_.this_type : facts_.return_type(fn_.decl.type);
    const auto value = call_fn(fn_.adjusted_target, result, args, ImplicitObject::constructor_or_destructor, false,
                               byval_params_, result_param_);
    ret_(value);
  }

  void stmt(At a) {
    if (a.id == NodeId::none) return;
    ensure_live();
    Position here(*this, a.offset);
    // [class.cdtor], [class.base.init]: a dynamic class's constructor installs its own table
    // after its base subobject and before its members. A delegating constructor's target does.
    if (pending_constructor_table_ != ast::EntityId::none && a.id != fn_.body.tree &&
        !(is<ast::MemberInit>(a) && get<ast::MemberInit>(a).field == ~0u)) {
      if (!is<ast::DelegatingInit>(a)) install_vptr(pending_constructor_table_);
      pending_constructor_table_ = ast::EntityId::none;
    }
    if (is<ast::Compound>(a)) {
      auto s = get<ast::Compound>(a);
      push_scope();
      for (ast::Child c : ast_.children(s.stmts)) stmt(child(a, c));
      pop_scope();
    } else if (is<ast::TryBlock>(a)) {
      // The special member's subobjects must end before entry to its handler. Falling off
      // that handler rethrows the exception after the handler's locals end ([except.handle]).
      if (get<ast::TryBlock>(a).constructor_or_destructor)
        unsupported(a, "for a constructor or destructor");
      if (fn_.hosted_catch) hosted_catch(a);
      else if (catching_) try_block(a);
      else unsupported(a, "with a retained try block");
    } else if (is<ast::ExprStmt>(a)) {
      full_expression([&] {
        discard(child(a, get<ast::ExprStmt>(a).expr));
        return 0;
      });
    } else if (is<ast::MemberInit>(a)) {
      // [class.base.init]: the member subobject of `*this`.
      auto m = get<ast::MemberInit>(a);
      if (!this_) unsupported(a, "outside a constructor");
      if (skipped_base(m.field, m.type, m.virtual_)) return;  // the most derived class constructs it ([class.base.init]/7)
      // A field of `~0u` is the base class subobject of type `type`.
      Place self{*this_, facts_.pointee(*fn_.this_type)};
      Place p = m.field == ~0u ? base_subobject(self, m.type, m.virtual_)
              : m.variant == ~0u ? subobject(self, ir::Step::field, m.field, m.type)
                                 : subobject(subobject(self, ir::Step::field, m.field,
                                                       *facts_.field_type(facts_.class_entity(self.type), m.field)),
                                             ir::Step::field, m.variant, m.type);
      full_expression([&] {
        const At init = child(a, m.init);
        if (m.field == ~0u && is<ast::CtorCall>(init))
          if (const auto* e = base_entry(get<ast::CtorCall>(init).ctor, true)) {
            call_base_constructor(p.ptr, init, *e);
            return 0;
          }
        const bool selection = selects_class_initializer(init);
        SelectionGuard guard(*this, selection, true);
        initialize(p, init, false, selection);
        return 0;
      });
      // The initialized subobject is destroyed if a later one's initializer or the body throws
      // ([except.ctor]/3). That includes a variant member, of a union or of an anonymous union
      // member: only a destructor leaves variant members alone ([class.dtor]/13).
      Obligation subobject(*this);
      const ast::EntityId destructor = destructor_of(m.type);
      subobject.destroy(p, m.field == ~0u ? base_destructor(destructor) : destructor);
      subobject.keep();
    } else if (is<ast::DelegatingInit>(a)) {
      if (!this_) unsupported(a, "outside a constructor");
      auto d = get<ast::DelegatingInit>(a);
      full_expression([&] {
        // [class.base.init]: the target constructs the same object. Constant evaluation of
        // delegating class objects is tracked in #25. A base-object variant calls the target's,
        // given its own VTT (Itanium C++ ABI §2.6.1).
        const At call = child(a, d.call);
        if (vtt_) {
          const auto* e = is<ast::CtorCall>(call) ? base_entry(get<ast::CtorCall>(call).ctor, true) : nullptr;
          if (!e) unsupported(a, "a delegating constructor of a class with virtual bases");
          call_base_constructor(*this_, call, *e);
          return 0;
        }
        if (is<ast::CtorCall>(call)) {
          call_constructor(*this_, call, false, ir::bit(ir::Flag::not_constexpr));
        } else {
          const ast::QualType self = facts_.pointee(*fn_.this_type);
          const bool selection = selects_class_initializer(call);
          SelectionGuard guard(*this, selection, true);
          initialize(Place{*this_, self}, call, false, selection);
        }
        return 0;
      });
      // The object is complete: if the body throws, its destructor runs ([except.ctor]/4).
      const ast::QualType self = facts_.pointee(*fn_.this_type);
      Obligation object(*this);
      object.destroy({*this_, self}, vtt_ ? base_destructor(destructor_of(self)) : destructor_of(self));
      object.keep();
    } else if (is<ast::Destructor>(a)) {
      auto d = get<ast::Destructor>(a);
      // [class.cdtor]: virtual calls during destruction use the destructor's class.
      if (fn_.destructor_table != ast::EntityId::none) install_vptr(fn_.destructor_table);
      for (ast::Child c : ast_.children(d.members)) {
        const auto destroy = get<ast::DestroyMember>(child(a, c));
        if (!skipped_base(destroy.field, destroy.type, destroy.virtual_)) epilogue_.push_back(child(a, c));
      }
      // An exception from the body destroys them too, the first destroyed last pending
      // ([class.dtor]/13, [except.ctor]/3).
      Obligation members(*this);
      for (auto m = epilogue_.rbegin(); m != epilogue_.rend(); ++m) members.destroy(destroyed_member(*m), member_destructor(*m));
      members.keep();
      stmt(child(a, d.body));
    } else if (is<ast::DeclStmt>(a)) {
      for (ast::Child c : ast_.children(get<ast::DeclStmt>(a).decls)) {
        At v = child(a, c);
        Position at(*this, v.offset);
        if (is<ast::StaticVar>(v)) {
          static_var(v);
          continue;
        }
        if (!is<ast::LocalVar>(v)) unsupported(v, "in a declaration statement");
        local_var(v);
      }
    } else if (is<ast::Return>(a)) {
      auto r = get<ast::Return>(a);
      std::optional<ValueId> v;
      // A void operand is evaluated and the function returns nothing ([stmt.return]); a
      // reference result is the address of its object. The operand's temporaries end first.
      At value = child(a, r.value);
      const bool was_selecting = selecting_initializer_;
      const bool was_selecting_return = selecting_return_;
      if (result_ && r.value.id != NodeId::none) {
        const At written = strip_parens(value);
        const bool selection = !F::evaluating_constants && !fn_.thunk && class_selection(written);
        const bool sequence = fn_.thunk && is<ast::OrderedBinary>(written) &&
                              get<ast::OrderedBinary>(written).op == ast::OrderedOp::comma;
        if (selection) {
          selecting_initializer_ = true;
          selecting_return_ = true;
        }
        // A class result initializes the caller's object ([stmt.return], [dcl.init.general]/16.6).
        full_expression([&] {
          // The immediate evaluator can also sequence a static member's receiver.
          initialize(*result_, value, false, selection || sequence);
          // The selected arm's temporaries join the condition's in this full-expression.
          if (selection) begin_lifetime(*result_);
          if (fn_.compatibility != ast::Compatibility::clang && recording()) {
            const auto destructor = destructor_of(result_->type);
            if (destructor != ast::EntityId::none) abandoned_result_ = subobject_ending(*result_, destructor);
          }
          return 0;
        });
      } else if (r.value.id != NodeId::none) {
        v = full_expression([&] { return is_lvalue(value) ? std::optional(address(value)) : rvalue_or_void(value); });
      }
      if (fn_.returns_this && this_) v = *this_;
      ret_(v);
      abandoned_result_.reset();
      selecting_initializer_ = was_selecting;
      selecting_return_ = was_selecting_return;
    } else if (is<ast::CoReturn>(a)) {
      // [stmt.return.coroutine]/2: the call, then on to the final suspend point.
      if (!coroutine_) unsupported(a, "outside a coroutine body");
      const auto r = get<ast::CoReturn>(a);
      full_expression([&] { discard(child(a, r.operand)); return 0; });
      full_expression([&] { discard(child(a, r.call)); return 0; });
      exit_scopes(coroutine_->frame_depth + 1);
      br(coroutine_->final_block);
    } else if (is<ast::If>(a)) {
      if_(a);
    } else if (is<ast::IfConsteval>(a)) {
      if_consteval(a);
    } else if (is<ast::Asm>(a)) {
      const std::uint64_t text[] = {word(get<ast::Asm>(a).text)};
      stateful(ir::Op::asm_, {}, {}, text);
    } else if (is<ast::AsmMemoryBarrier>(a)) {
      stateful(ir::Op::compiler_memory_barrier, {}, {});
    } else if (is<ast::StaticAssert>(a)) {
      // Checked when it was analysed; it has no effect ([dcl.pre]).
    } else if (is<ast::While>(a)) {
      auto w = get<ast::While>(a);
      loop(a, ast::Child{}, w.condition, ast::Child{}, w.body, false);
    } else if (is<ast::Do>(a)) {
      auto d = get<ast::Do>(a);
      loop(a, ast::Child{}, d.condition, ast::Child{}, d.body, true);
    } else if (is<ast::For>(a)) {
      auto f = get<ast::For>(a);
      loop(a, f.init, f.condition, f.increment, f.body, false);
    } else if (is<ast::ExpansionStmt>(a)) {
      expansion_stmt(a);
    } else if (is<ast::OpenMpFor>(a)) {
      if constexpr (!F::evaluating_constants && requires { facts_.array_type(facts_.void_pointer_type(), 1); })
        openmp_parallel_for(a);
      else unsupported(a, "an OpenMP region outside native compilation");
    } else if (is<ast::OpenMpParallel>(a)) {
      if constexpr (!F::evaluating_constants && requires { facts_.array_type(facts_.void_pointer_type(), 1); })
        openmp_parallel(a);
      else unsupported(a, "an OpenMP region outside native compilation");
    } else if (is<ast::OpenMpTeams>(a)) {
      if constexpr (!F::evaluating_constants && requires { facts_.array_type(facts_.void_pointer_type(), 1); })
        openmp_teams(a);
      else unsupported(a, "an OpenMP region outside native compilation");
    } else if (is<ast::OpenMpBarrier>(a)) {
      call_fn(get<ast::OpenMpBarrier>(a).runtime, facts_.int_type(), {}, ImplicitObject::none, true);
    } else if (is<ast::OpenMpTask>(a)) {
      if constexpr (!F::evaluating_constants) openmp_task(a);
      else unsupported(a, "an OpenMP task outside native compilation");
    } else if (is<ast::OpenMpTaskwait>(a)) {
      if constexpr (!F::evaluating_constants) openmp_taskwait(a);
      else unsupported(a, "an OpenMP taskwait outside native compilation");
    } else if (is<ast::OpenMpTaskyield>(a)) {
      call_fn(get<ast::OpenMpTaskyield>(a).runtime, facts_.int_type(), {}, ImplicitObject::none, true);
    } else if (is<ast::OpenMpTaskgroup>(a)) {
      if constexpr (!F::evaluating_constants) openmp_taskgroup(a);
      else unsupported(a, "an OpenMP taskgroup outside native compilation");
    } else if (is<ast::OpenMpScope>(a)) {
      if constexpr (!F::evaluating_constants) openmp_scope(a);
      else unsupported(a, "an OpenMP scope outside native compilation");
    } else if (is<ast::OpenMpWorkshare>(a)) {
      if constexpr (!F::evaluating_constants) openmp_workshare(a);
      else unsupported(a, "an OpenMP worksharing loop outside native compilation");
    } else if (is<ast::OpenMpUnroll>(a)) {
      if constexpr (!F::evaluating_constants) openmp_unroll(a);
      else unsupported(a, "an OpenMP unroll outside native compilation");
    } else if (is<ast::OpenMpTile>(a)) {
      if constexpr (!F::evaluating_constants) openmp_tile(a);
    } else if (is<ast::OpenMpStripe>(a)) {
      if constexpr (!F::evaluating_constants) openmp_stripe(a);
    } else if (is<ast::OpenMpFuse>(a)) {
      if constexpr (!F::evaluating_constants) openmp_fuse(a);
    } else if (is<ast::OpenMpFlatten>(a)) {
      if constexpr (!F::evaluating_constants) openmp_flatten(a);
      else unsupported(a, "an OpenMP tile outside native compilation");
    } else if (is<ast::OpenMpSimd>(a)) {
      if constexpr (!F::evaluating_constants) openmp_simd(a);
      else unsupported(a, "an OpenMP region outside native compilation");
    } else if (is<ast::OpenMpSingle>(a)) {
      if constexpr (!F::evaluating_constants) openmp_single(a);
      else unsupported(a, "an OpenMP single region outside native compilation");
    } else if (is<ast::OpenMpSections>(a)) {
      if constexpr (!F::evaluating_constants) openmp_sections(a);
      else unsupported(a, "an OpenMP sections region outside native compilation");
    } else if (is<ast::OpenMpMasked>(a)) {
      if constexpr (!F::evaluating_constants) {
        const auto masked = get<ast::OpenMpMasked>(a);
        openmp_selected_thread(child(a, masked.body), masked.rank, masked.filter);
      } else unsupported(a, "an OpenMP masked region outside native compilation");
    } else if (is<ast::OpenMpOrdered>(a)) {
      if constexpr (!F::evaluating_constants) openmp_ordered(a);
      else unsupported(a, "an OpenMP ordered region outside native compilation");
    } else if (is<ast::OpenMpCritical>(a)) {
      if constexpr (!F::evaluating_constants) openmp_critical(a);
      else unsupported(a, "an OpenMP critical region outside native compilation");
    } else if (is<ast::StaticInit>(a)) {
      static_init(a);
    } else if (is<ast::Break>(a) || is<ast::Continue>(a)) {
      bool brk = is<ast::Break>(a);
      if (loops_.empty() || (!brk && !loops_.back().in_loop)) unsupported(a, "outside a loop");
      const Loop& l = loops_.back();
      exit_scopes(brk ? l.depth : l.continue_depth);
      br(brk ? l.exit : l.next);
    } else if (is<ast::Switch>(a)) {
      switch_(a);
    } else if (is<ast::Case>(a) || is<ast::Default>(a)) {
      case_label(a);
    } else if (is<ast::Label>(a)) {
      label(a);
    } else if (is<ast::Goto>(a)) {
      goto_(a);
    } else {
      unsupported(a);
    }
  }

  void local_var(At a) {
    auto v = get<ast::LocalVar>(a);
    ast::LocalRec rec = in_.seqs.at(fn_.body.locals, v.local);
    if (rec.entity != ast::EntityId::none) unsupported(a, "with static or thread storage duration");
    bool has_init = v.init.id != NodeId::none;
    if (facts_.is_reference(rec.type)) {
      // A reference is bound to the object its initializer designates ([dcl.init.ref]); a
      // temporary bound to it lives as long as it ([class.temporary]/6).
      if (!has_init) unsupported(a, "of reference type without an initializer");
      slots_[v.local] = full_expression([&] { return Place{address(child(a, v.init)), facts_.referee(rec.type)}; });
      return;
    }
    const At initializer = child(a, v.init);
    const bool peer_root = has_init && is<ast::PeerRootInit>(initializer);
    const bool selection = has_init && !peer_root && selects_class_initializer(initializer);
    bool zeroed = has_init && value_initializes(initializer);
    // Conversion of nullptr_t during initialization does not access its object ([conv.lval]).
    // Its storage retains the automatic initial fill ([basic.indet]).
    bool indeterminate = has_init && !zeroed && !is_nullptr(rec.type) && !default_initializes(initializer);
    Place p;
    bool ordered_elements = false;  // a flat record array's ordered element initialization
    if (peer_root) {
      Position here(*this, initializer.offset);
      if (fn_.thunk) unsupported(initializer, "in constant evaluation");
      const auto init = get<ast::PeerRootInit>(initializer);
      ir::Ty results[] = {vty(facts_.pointer_to(rec.type))};
      std::uint64_t imms[] = {word(ty(rec.type)), std::to_underlying(init.vtable)};
      const auto alloc = stateful(ir::Op::alloc_peer_root, results, {}, imms);
      p = {b_.result(alloc, 1), rec.type};
    } else {
      const ir::Init init = zeroed ? ir::Init::zero : indeterminate ? ir::Init::indeterminate : automatic_fill(rec);
      bool ordered = false;
      if constexpr (F::evaluating_constants) {
        // The flat element profile initializes each element's fields in order. Other records
        // begin their lifetimes with the whole array.
        if (cls(rec.type) == TypeClass::array && cls(facts_.element(rec.type)) == TypeClass::record)
          ordered = ordered_elements =
              v.destructor == ast::EntityId::none && facts_.uses_ordered_record_array(facts_.element(rec.type));
        if (has_init && cls(rec.type) == TypeClass::record && v.destructor == ast::EntityId::none) {
          const At direct = strip_parens(initializer);
          const bool direct_aggregate = is<ast::InitList>(direct) || is<ast::ValueInit>(direct) ||
              is<ast::DefaultInit>(direct) ||
              (is<ast::Literal>(direct) && in_.values.is<ast::VAggregate>(get<ast::Literal>(direct).value));
          ordered = direct_aggregate && facts_.uses_local_scalar_array_layout(rec.type);
        }
      }
      const std::uint32_t align_override = ast::local_flag::decode_align(rec.flags);
      p = begin_object(rec.type, init, ir::Storage::automatic, ordered ? ir::bit(ir::Flag::ordered_subobjects) : 0,
                       align_override);
      if (ordered && cls(rec.type) == TypeClass::record) p.subobject_init = SubobjectInit::scalar_array_record;
    }
    debug_.vars.push_back({ir::LocalId(v.local), {last_node()}});
    // The name is in scope in its own initializer ([basic.scope.pdecl]); reading it there reads an
    // object whose lifetime has not begun.
    slots_[v.local] = Place{p.ptr, p.type};
    if (auto b = jump_bindings_.find(v.local); b != jump_bindings_.end()) {
      b->second.debug_index = debug_.vars.size() - 1;
      store(b->second.address, p.ptr);
    }
    bool lifetime_started = false;
    if (has_init && !peer_root) {
      SelectionGuard guard(*this, selection, true);
      full_expression([&] {
        Place destination = initializing_place(p);
        const bool record_array = v.destructor == ast::EntityId::none && cls(p.type) == TypeClass::array &&
                                  cls(facts_.element(p.type)) == TypeClass::record;
        if (record_array && (ordered_elements || !F::evaluating_constants))
          destination.subobject_init = SubobjectInit::record_array;
        initialize(destination, initializer, zeroed, selection);
        const bool pending_cleanup = recording() && !temps_.back().empty() &&
                                     v.destructor != ast::EntityId::none && fn_.compatibility != ast::Compatibility::clang;
        if (selection || pending_cleanup) {
          begin_lifetime(p);
          lifetime_started = true;
        }
        if (pending_cleanup) completed_local_ = Ending{p, v.destructor};
        return 0;
      });
      completed_local_.reset();
      selecting_initializer_ = false;
    }
    const bool bypassable = v.destructor == ast::EntityId::none &&
        (!has_init || is<ast::DefaultInit>(child(a, v.init)) || (rec.flags & ast::local_flag::bypass_indeterminate));
    if (lifetime_started) scopes_.back().push_back({p, v.destructor});
    else start_lifetime(p, v.destructor, bypassable ? std::optional(v.local) : std::nullopt);
  }

  bool class_selection(At e) {
    e = strip_parens(e);
    return (is<ast::Conditional>(e) ||
            (is<ast::OrderedBinary>(e) && get<ast::OrderedBinary>(e).op == ast::OrderedOp::comma)) &&
           class_prvalue(info(e)) && !is_wasm_mp(info(e).type);
  }

  // Follow the value of a class selection so a discarded bit cast still has
  // a result object. A supported cast proves trivial destruction for the result type.
  bool has_bit_cast_result(At e) {
    e = strip_parens(e);
    if (is<ast::BitCast>(e)) {
      const auto cast = get<ast::BitCast>(e);
      return cast.supported && class_prvalue(cast.info);
    }
    if (!class_selection(e)) return false;
    if (is<ast::OrderedBinary>(e)) return has_bit_cast_result(child(e, get<ast::OrderedBinary>(e).rhs));
    const auto choice = get<ast::Conditional>(e);
    return has_bit_cast_result(child(e, choice.then_)) || has_bit_cast_result(child(e, choice.else_));
  }

  // A later aggregate initializer clause can run before earlier temporaries are destroyed.
  // Check the whole initializer for throwing evaluation and cleanup when it contains a selection.
  bool selects_class_initializer(At e) {
    e = strip_parens(e);
    if (class_selection(e)) return true;
    if (is<ast::DefaultArg>(e)) return selects_class_initializer(child(e, get<ast::DefaultArg>(e).arg));
    if (is<ast::DefaultSourceContext>(e)) return selects_class_initializer(child(e, get<ast::DefaultSourceContext>(e).arg));
    if (is<ast::DefaultMemberInit>(e))
      return selects_class_initializer(child(e, get<ast::DefaultMemberInit>(e).init));
    if (!is<ast::InitList>(e)) return false;
    for (ast::Child c : ast_.children(get<ast::InitList>(e).elems))
      if (selects_class_initializer(child(e, c))) return true;
    return false;
  }

  struct ArmExit {
    ir::BlockId block;
    ValueId state;
    std::optional<ValueId> value;
    std::vector<Ending> temporaries{};
    bool reaches_join = true;
  };

  ArmExit evaluate_arm(ir::BlockId entry, auto&& eval) {
    enter(entry);
    temps_.emplace_back();
    std::optional<ValueId> value = eval();
    ArmExit arm{block_, state_, value, std::move(temps_.back()), live_};
    temps_.pop_back();
    if (!arm.reaches_join) arm.temporaries.clear();
    if (!arm.temporaries.empty() && temps_.empty()) throw Unsupported{"a temporary outside a full-expression"};
    return arm;
  }

  struct ShortCircuit {
    ir::BlockId rhs;
    bool is_and;
  };

  // Each edge supplies its result and the addresses of the temporaries it created. Other
  // addresses are null. The enclosing full-expression ends the live objects in reverse order.
  std::optional<ValueId> join_arms(std::span<ArmExit> arms, std::optional<ast::QualType> result_type,
                                   std::optional<ShortCircuit> shortcut = {}) {
    std::vector<ir::Ty> parameters{ir::Ty::state()};
    if (result_type) parameters.push_back(vty(*result_type));
    for (const auto& arm : arms)
      for (const auto& temporary : arm.temporaries)
        parameters.push_back(vty(facts_.pointer_to(temporary.place.type)));
    const auto join = b_.add_block(parameters);
    for (const auto& arm : arms) {
      if (!arm.reaches_join) continue;
      block_ = arm.block;
      state_ = arm.state;
      ir::SuccRef next{join, {state_}};
      if (arm.value) next.args.push_back(*arm.value);
      for (const auto& source : arms)
        for (const auto& temporary : source.temporaries)
          next.args.push_back(&arm == &source ? temporary.place.ptr : zero(facts_.pointer_to(temporary.place.type)));
      if (shortcut && &arm == &arms.front()) {
        // The left operand can jump straight to the join with its own boolean result.
        if (shortcut->is_and) cond_br(*arm.value, edge(shortcut->rhs), std::move(next));
        else cond_br(*arm.value, std::move(next), edge(shortcut->rhs));
      } else {
        emit(ir::Op::br, {}, {}, {}, 0, std::span(&next, 1));
      }
    }
    enter(join);
    uint32_t index = result_type ? 2 : 1;
    for (auto& arm : arms)
      for (auto& temporary : arm.temporaries) {
        temporary.place.ptr = b_.param(join, index++);
        temporary.conditional = true;
        temps_.back().push_back(temporary);
      }
    return result_type ? std::optional(b_.param(join, 1)) : std::nullopt;
  }

  // A class prvalue initializes its result object directly ([dcl.init], [class.copy.elision]).
  // Landing pads model the arms: each arm's temporaries sit on its own `temps_` level until the
  // join, and the result object is pending only once its initialization completes ([except.ctor]/2).
  void initialize_selection(const Place& p, At e, bool zeroed) {
    if (is<ast::OrderedBinary>(e)) {
      const auto comma = get<ast::OrderedBinary>(e);
      discard(child(e, comma.lhs));
      return initialize(p, child(e, comma.rhs), zeroed, true);
    }
    const auto choice = get<ast::Conditional>(e);
    if (selecting_return_ && (choice.info.flags & ast::Conditional::unchecked_class_copy))
      unsupported(e, "with an unresolved class copy in a return selection");
    const auto then_value = child(e, choice.then_), else_value = child(e, choice.else_);
    if (!class_prvalue(info(then_value)) || !class_prvalue(info(else_value)))
      unsupported(e, "with a non-value arm in a class initializer");
    const auto condition = rvalue(child(e, choice.condition));
    const auto then_b = new_block(), else_b = new_block();
    cond_br(condition, edge(then_b), edge(else_b));
    auto init = [&](ir::BlockId block, At value) {
      return evaluate_arm(block, [&] {
        initialize(p, value, zeroed, true);
        return std::nullopt;
      });
    };
    ArmExit arms[] = {init(then_b, then_value), init(else_b, else_value)};
    join_arms(arms, std::nullopt);
  }

  // Whether initializer `e` value-initializes some element (`ValueInit`), so the object is
  // allocated zero.
  bool value_initializes(At e) {
    if (is<ast::ValueInit>(e)) return true;
    if (is<ast::CtorCall>(e)) return get<ast::CtorCall>(e).zero_first != 0;
    if (is<ast::Paren>(e)) return value_initializes(child(e, get<ast::Paren>(e).operand));
    if (is<ast::DefaultArg>(e)) return value_initializes(child(e, get<ast::DefaultArg>(e).arg));
    if (is<ast::DefaultSourceContext>(e)) return value_initializes(child(e, get<ast::DefaultSourceContext>(e).arg));
    if (is<ast::OrderedBinary>(e)) {
      const auto binary = get<ast::OrderedBinary>(e);
      if (binary.op == ast::OrderedOp::comma) return value_initializes(child(e, binary.rhs));
    }
    if (!is<ast::InitList>(e)) return false;
    for (ast::Child c : ast_.children(get<ast::InitList>(e).elems))
      if (value_initializes(child(e, c))) return true;
    return false;
  }

  // Whether initializer `e` leaves some element default-initialized (`DefaultInit`): its value
  // is erroneous ([basic.indet]).
  bool default_initializes(At e) {
    if (is<ast::DefaultInit>(e)) return true;
    if (!is<ast::InitList>(e)) return false;
    for (ast::Child c : ast_.children(get<ast::InitList>(e).elems))
      if (default_initializes(child(e, c))) return true;
    return false;
  }

  // The subobject `index` of the object `p` points to: an array element or a non-static data
  // member of type `t` ([intro.object]).
  Place subobject(const Place& p, ir::Step step, uint32_t index, ast::QualType t) {
    if (step == ir::Step::field && facts_.bit_field_width(facts_.class_entity(p.type), index) != 0) {
      Place bf{p.ptr, t, index};
      if (p.subobject_init == SubobjectInit::scalar_array_record || p.subobject_init == SubobjectInit::flat_record)
        bf.subobject_init = SubobjectInit::scalar;
      return bf;
    }
    std::uint64_t path[] = {1, ir::encode({step, index})};
    Place result{pure(ir::Op::ptr_member, facts_.pointer_to(t), {p.ptr}, {word(ty(t)), path[0], path[1]}), t};
    if (step == ir::Step::elem) {
      if (p.subobject_init == SubobjectInit::record_array) result.subobject_init = SubobjectInit::flat_record;
      if (p.subobject_init == SubobjectInit::scalar_array) result.subobject_init = SubobjectInit::scalar;
    } else if (step == ir::Step::field) {
      if (p.subobject_init == SubobjectInit::scalar_array_record)
        result.subobject_init = cls(t) == TypeClass::array ? SubobjectInit::scalar_array : SubobjectInit::scalar;
      if (p.subobject_init == SubobjectInit::flat_record &&
          (cls(t) == TypeClass::bool_ || cls(t) == TypeClass::integer))
        result.subobject_init = SubobjectInit::scalar;
    }
    return result;
  }

  // The enclosing object recovered by undoing a checked nonvirtual base path ([expr.static.cast]).
  ValueId derived_address(At a, ast::QualType derived, bool pointer) {
    ast::QualType result = facts_.pointer_to(derived);
    std::vector<std::uint64_t> imms{word(ty(derived)), 0};
    do {
      const auto c = get<ast::ImplicitConversion>(a);
      imms.push_back(ir::encode({ir::Step::base, std::to_underlying(c.function)}));
      a = child(a, c.operand);
    } while (is<ast::ImplicitConversion>(a) &&
             get<ast::ImplicitConversion>(a).conversion == ast::ConversionKind::base_to_derived);
    imms[1] = imms.size() - 2;
    auto adjust = [&](ValueId base) {
      ir::Ty results[] = {vty(result)};
      ValueId operands[] = {base};
      return b_.result(emit(ir::Op::ptr_derived, results, operands, imms));
    };
    if (!pointer) return adjust(address(a));

    // Test the evaluated pointer once. Only the non-null path has a base subobject to adjust.
    ast::QualType from = info(a).type;
    ValueId base = rvalue(a);
    ValueId null = pure(ir::Op::ptr_cmp, facts_.bool_type(), {base, constant(from, facts_.null_constant(from))},
                        {std::to_underlying(ir::Pred::eq)});
    ValueId null_result = constant(result, facts_.null_constant(result));
    ir::BlockId nonnull = new_block({from}), join = new_block({result});
    cond_br(null, edge(join, {null_result}), edge(nonnull, {base}));
    enter(nonnull);
    br(join, {adjust(b_.param(nonnull, 1))});
    enter(join);
    return b_.param(join, 1);
  }

  void for_index_range(std::uint64_t begin, std::uint64_t end, auto&& emit_element) {
    const ast::QualType index_type = facts_.ptrdiff_type();
    const ValueId limit = int_constant(index_type, std::int64_t(end));
    ir::BlockId head = new_block({index_type}), body = new_block(), done = new_block();
    br(head, {int_constant(index_type, std::int64_t(begin))});
    enter(head);
    const ValueId index = b_.param(head, 1);
    cond_br(pure(ir::Op::icmp, facts_.bool_type(), {index, limit}, {std::to_underlying(ir::Pred::slt)}), edge(body), edge(done));
    enter(body);
    emit_element(index);
    br(head, {arith(ast::BinaryOp::add, index_type, index, int_constant(index_type, 1))});
    enter(done);
  }

  void for_array_indices(ast::QualType array, auto&& emit_element) {
    for_index_range(0, facts_.bound(array), emit_element);
  }

  Place indexed_element(Place first, ValueId index) {
    first.ptr = pure(ir::Op::ptr_add, facts_.pointer_to(first.type), {first.ptr, index}, {word(ty(first.type))});
    return first;
  }

  // [dcl.struct.bind]/1: copy in element order and retain each access's own cv-qualifiers.
  void copy_array(const Place& dst, const Place& src) {
    const Place dst_first = subobject(dst, ir::Step::elem, 0, facts_.element(dst.type));
    const Place src_first = subobject(src, ir::Step::elem, 0, facts_.element(src.type));
    for_array_indices(dst.type, [&](ValueId index) {
      const Place dst_element = indexed_element(dst_first, index), src_element = indexed_element(src_first, index);
      if (cls(dst_element.type) == TypeClass::array) copy_array(dst_element, src_element);
      else store(dst_element, load(src_element));
    });
  }

  // [class.ctor]: the constructor initializes the supplied object in place.
  void call_constructor(ValueId object, At e, bool zeroed, ir::Flags call_flags = 0) {
    Position here(*this, e.offset);
    if (!is<ast::CtorCall>(e)) unsupported(e, "as a constructor target");
    auto c = get<ast::CtorCall>(e);
    if (c.zero_first) {
      const Place target{object, info(e).type};
      if (!zeroed) zero_fill(target);
      else if (contains_wasm_pmd(target.type)) zero_init_wasm_pmds(target);
    }
    std::vector<ValueId> args{object};
    uint32_t byval = 0;
    for (ast::Child arg : ast_.children(c.args))
      args.push_back(pass_argument(child(e, arg), args.size(), byval));
    call_fn(c.ctor, facts_.int_type(), args, ImplicitObject::constructor_or_destructor, true, byval, 0, call_flags);
  }

  // A base subobject's constructor with virtual bases: its base-object entry, given the sub-VTT
  // (Itanium C++ ABI §2.6.1).
  void call_base_constructor(ValueId object, At e, const FunctionInput::BaseEntry& entry) {
    Position here(*this, e.offset);
    auto c = get<ast::CtorCall>(e);
    if (facts_.ellipsis_after(c.ctor)) unsupported(e, "a variadic constructor of a base with virtual bases");
    if (c.zero_first) zero_fill({object, info(e).type}, false);
    std::vector<ValueId> args{object, vtt_entry(entry.vtt_index)};
    uint32_t byval = 0;
    if (!entry.omit_user_parameters) {
      for (ast::Child arg : ast_.children(c.args))
        args.push_back(pass_argument(child(e, arg), args.size(), byval));
    } else if (fn_.compatibility == ast::Compatibility::clang) {
      // Clang evaluates the written arguments even when the inherited constructor is omitted.
      for (ast::Child arg : ast_.children(c.args)) (void)argument(child(e, arg));
    }
    call_fn(entry.base_object, facts_.int_type(), args, ImplicitObject::constructor_or_destructor, true, byval, 0,
            ir::bit(ir::Flag::not_constexpr));
  }

  // A folded immediate invocation has a structural value. Initialize its result place
  // by field and element, so a later materialization obtains its own typed storage.
  void initialize_constant(const Place& p, ast::ConstId value) {
    const TypeClass kind = cls(p.type);
    if (kind != TypeClass::array && kind != TypeClass::record) {
      store_initializer(p, constant(p.type, value));
      return;
    }
    if (!in_.values.is<ast::VAggregate>(value)) throw Unsupported{"an aggregate constant of the wrong kind"};
    const auto aggregate = in_.values.get<ast::VAggregate>(value);
    const auto elements = in_.seqs.elements(aggregate.elems);
    if (aggregate.union_member) {
      if (kind != TypeClass::record || !same_type(ast::without_cv(p.type), aggregate.type) || elements.size() != 1)
        throw Unsupported{"an invalid union constant"};
      const auto owner = facts_.class_entity(p.type);
      const auto type = facts_.field_type(owner, aggregate.union_member);
      if (!facts_.is_union(owner) || !type || !in_.values.is<ast::VInt>(elements.front()) ||
          !same_type(ast::without_cv(*type), in_.values.get<ast::VInt>(elements.front()).type))
        throw Unsupported{"a union constant with a different member type"};
      initialize_constant(subobject(p, ir::Step::field, aggregate.union_member, *type), elements.front());
      return;
    }
    if (kind == TypeClass::array) {
      if (elements.size() != facts_.bound(p.type)) throw Unsupported{"an array constant with the wrong bound"};
      const ast::QualType type = facts_.element(p.type);
      for (uint32_t i = 0; i < elements.size(); ++i)
        initialize_constant(subobject(p, ir::Step::elem, i, type), elements[i]);
      return;
    }
    const ast::EntityId owner = facts_.class_entity(p.type);
    if (!same_type(p.type, aggregate.type) || !facts_.bases_of(owner).empty() ||
        facts_.field_type(owner, uint32_t(elements.size())))
      throw Unsupported{"a record constant with a different layout"};
    for (uint32_t i = 0; i < elements.size(); ++i) {
      const auto type = facts_.field_type(owner, i);
      if (!type) throw Unsupported{"a record constant with a different layout"};
      initialize_constant(subobject(p, ir::Step::field, i, *type), elements[i]);
    }
  }

  // [expr.spaceship]: compares the operands once, then copies the comparison category's static
  // member that names the result ([cmp.categories]): less, equal, greater, or for a NaN operand
  // (a partial ordering's fourth member) unordered.
  void three_way(const Place& p, At e) {
    const auto tw = get<ast::ThreeWay>(e);
    const At l = child(e, tw.lhs), r = child(e, tw.rhs);
    ValueId x{}, y{};
    unsequenced(std::array{l, r}, [&](std::size_t i, At o) { (i ? y : x) = rvalue(o); });
    const auto results = in_.seqs.elements(tw.results);
    if (results.size() < 3) throw Unsupported{"a comparison category without its values"};
    const ast::QualType ot = info(l).type, b = facts_.bool_type(), ptr = facts_.pointer_to(p.type);
    // `x < y`, `x == y` or `x > y` in the operands' common type, as `binary` compares.
    auto compare = [&](ast::BinaryOp op) {
      using enum ast::BinaryOp;
      switch (cls(ot)) {
        case TypeClass::pointer:
        case TypeClass::floating: {
          const ir::Pred p = op == lt ? ir::Pred::lt : op == gt ? ir::Pred::gt : ir::Pred::eq;
          const ir::Op k = cls(ot) == TypeClass::pointer ? ir::Op::ptr_cmp : ir::Op::fcmp;
          return pure(k, b, {x, y}, {std::to_underlying(p)});
        }
        default: {
          const bool s = is_signed(ot);
          const ir::Pred p = op == lt ? (s ? ir::Pred::slt : ir::Pred::ult) : op == gt ? (s ? ir::Pred::sgt : ir::Pred::ugt)
                                      : ir::Pred::eq;
          return pure(ir::Op::icmp, b, {x, y}, {std::to_underlying(p)});
        }
      }
    };
    auto value = [&](std::size_t i) { return pure(ir::Op::global, ptr, {}, {word(results[i])}); };
    const ValueId less = compare(ast::BinaryOp::lt), equal = compare(ast::BinaryOp::eq);
    ValueId otherwise = value(2);
    if (results.size() > 3) {
      // Ordered: false when either operand is a NaN ([expr.rel]), which leaves `unordered`.
      otherwise = pure(ir::Op::select, ptr, {compare(ast::BinaryOp::gt), value(2), value(3)});
    }
    const ValueId source = pure(ir::Op::select, ptr, {less, value(0), pure(ir::Op::select, ptr, {equal, value(1), otherwise})});
    copy(p, {source, p.type});
  }

  // Initializes the object at `p` from the prvalue `e` ([dcl.init]). In a `zeroed` object, a
  // value-initialized element is already zero.
  void initialize(const Place& p, At e, bool zeroed, bool select_class = false) {
    Position here(*this, e.offset);
    // An array of class objects can be partly constructed ([except.ctor]/3). A list records its
    // elements' obligations: sema gives every class array with a destructor one, defaults
    // included (`unit.linux_local_unwind`'s arrays, #2162). Any other form would be a loop over
    // the elements, which records none.
    Unmodeled elements(*this, cls(p.type) == TypeClass::array && destructor_of(p.type) != ast::EntityId::none &&
                                  !is<ast::InitList>(strip_parens(e)));
    if (is<ast::Paren>(e)) return initialize(p, child(e, get<ast::Paren>(e).operand), zeroed, select_class);
    if (is<ast::CoAwait>(e)) {
      co_await_(e, [&](At r) {
        initialize(p, r, zeroed, select_class);
        return 0;
      });
      return;
    }
    if (is<ast::DefaultArg>(e))
      return pinned([&] { initialize(p, child(e, get<ast::DefaultArg>(e).arg), zeroed, select_class); });
    if (is<ast::DefaultSourceContext>(e))
      return with_default_source(e, [&](At arg) { initialize(p, arg, zeroed, select_class); });
    if (facts_.is_reference(p.type)) {
      store(p, address(e));  // a reference member holds its object's address
      return;
    }
    if (is<ast::Literal>(e)) {
      const auto literal = get<ast::Literal>(e);
      if (in_.values.is<ast::VAggregate>(literal.value)) return initialize_constant(p, literal.value);
    }
    if (select_class && class_selection(e)) return initialize_selection(p, e, zeroed);
    if (is<ast::ImplicitConversion>(e)) {
      auto c = get<ast::ImplicitConversion>(e);
      if (c.conversion == ast::ConversionKind::array_copy)
        return copy_array(p, lvalue(child(e, c.operand)));
    }
    if (ordinary_call_expression(e) && class_prvalue(info(e))) {
      call(e, p.ptr);  // the callee initializes the object ([stmt.return])
      return;
    }
    if (member_call_expression(e) && class_prvalue(info(e))) {
      member_call(e, p.ptr);
      return;
    }
    if (is_wasm_pmf(p.type)) {
      if (is<ast::DefaultInit>(e)) return;
      if (is<ast::ValueInit>(e)) {
        if (!zeroed) {
          store_pmf(p, int_constant(pmf_ptr_word_type(), 0), int_constant(pmf_adj_word_type(), 0));
        }
        return;
      }
      auto [pv, av] = pmf_words(e);
      store_pmf(p, pv, av);
      return;
    }
    if (is_wasm_pmd(p.type)) {
      if (is<ast::DefaultInit>(e)) return;
      if (is<ast::ValueInit>(e)) {
        store_pmd(p, int_constant(pmf_adj_word_type(), -1));
        return;
      }
      store_pmd(p, pmd_word(e));
      return;
    }
    if (is_complex(p.type)) {
      if (is<ast::DefaultInit>(e)) return;
      if (is<ast::ValueInit>(e)) {
        if (!zeroed) {
          const ast::QualType elem = complex_elem(p.type);
          store_complex(p, zero(elem), zero(elem));
        }
        return;
      }
      auto [re, im] = complex_parts(e);
      store_complex(p, re, im);
      return;
    }
    if (is<ast::CtorCall>(e)) return call_constructor(p.ptr, e, zeroed);
    if (is<ast::ThreeWay>(e)) return three_way(p, e);
    if (is<ast::BitCast>(e) && cls(p.type) == TypeClass::record) {
      bit_cast(e, p);
      return;
    }
    if (is<ast::VariadicBuiltin>(e) && cls(p.type) == TypeClass::record) {
      ValueId src = *variadic_builtin(e);
      copy(p, {src, p.type});
      return;
    }
    if (is<ast::InitList>(e)) {
      // A later element's initializer can throw after an earlier one is complete: the completed
      // elements are destroyed ([dcl.init.aggr], [except.ctor]/3).
      Obligation elements(*this);
      bool array = cls(p.type) == TypeClass::array;
      // A class's elements are its direct bases, then its members ([dcl.init.aggr]/2).
      ast::EntityId owner = array ? ast::EntityId::none : facts_.class_entity(p.type);
      std::vector<ast::EntityId> bases = array ? std::vector<ast::EntityId>{} : facts_.bases_of(owner);
      const auto& list = get<ast::InitList>(e);
      const auto children = ast_.children(list.elems);
      // [dcl.init.aggr], N3096 §6.7.10. The selected variant is the
      // sole child. Use its physical index for every layout query.
      if (list.union_member) {
        if (array || !bases.empty() || children.size() != 1 || !facts_.is_union(owner))
          unsupported(e, "with an invalid union initializer");
        const auto field = facts_.field_type(owner, list.union_member);
        if (!field || !same_type(*field, info(child(e, children.front())).type))
          unsupported(e, "with an incompatible union member initializer");
      }
      for (uint32_t i = 0; i < uint32_t(children.size());) {
        At x = child(e, children[i]);
        if (i < bases.size()) {
          const Place base = subobject(p, ir::Step::base, std::to_underlying(bases[i]), info(x).type);
          initialize(base, x, zeroed);
          elements.destroy(base, destructor_of(base.type));
          ++i;
          continue;
        }
        uint32_t index = list.union_member + i - uint32_t(bases.size());
        ast::QualType type = info(x).type;
        // A reference initializer is a glvalue of the referent's type. The destination
        // field's reference type tells initialize to store its address ([dcl.init.ref]).
        if (!array)
          if (auto field = facts_.field_type(owner, index); field && facts_.is_reference(*field)) type = *field;
        // When the enclosing array was already allocated zeroed and this element's ValueInit or
        // DefaultInit is a no-op (no subobject-init tracking, no destructor, no Wasm -1 PMD null),
        // skip emitting a dead `ptr_member` node per element.
        if (array && zeroed && p.subobject_init == SubobjectInit::none &&
            destructor_of(type) == ast::EntityId::none &&
            (is<ast::DefaultInit>(x) || (is<ast::ValueInit>(x) && !contains_wasm_pmd(type)))) {
          ++i;
          continue;
        }
        // Coalesce contiguous ValueInit / null-PMD elements containing Wasm PMDs into one counted
        // loop so large arrays such as `HasPMD a[2000] = {};`, `Pmd a[2000] = {};`, or
        // `Pmd m[40][50] = {};` stay compact.
        if (array && (p.subobject_init == SubobjectInit::none || p.subobject_init == SubobjectInit::record_array) &&
            is_wasm_pmd_null_init(x) && destructor_of(type) == ast::EntityId::none && contains_wasm_pmd(type)) {
          uint32_t end = i + 1;
          while (end < uint32_t(children.size()) && is_wasm_pmd_null_init(child(e, children[end]))) ++end;
          if (end - i >= 2) {
            const ast::QualType elem_type = facts_.element(p.type);
            const Place first = subobject(p, ir::Step::elem, 0, elem_type);
            for_index_range(index, index + (end - i), [&](ValueId idx) {
              const Place elem = indexed_element(first, idx);
              if (zeroed || is_wasm_pmd(elem_type)) zero_init_wasm_pmds(elem);
              else zero_fill(elem);
            });
            i = end;
            continue;
          }
        }
        Place destination = subobject(p, array ? ir::Step::elem : ir::Step::field, index, type);
        const bool select_element = select_class && (array || !facts_.potentially_overlapping_field(owner, index));
        if (is<ast::DefaultMemberInit>(x)) {
          Position member_location(*this, x.offset);
          // Only a replayed default uses the destination's `this`. An explicit clause can
          // still refer to the enclosing member function's own object.
          ValueId receiver = p.ptr;
          if (p.type != ast::without_cv(p.type)) {
            ast::QualType pointer = facts_.pointer_to(ast::without_cv(p.type));
            receiver = pure(ir::Op::ptr_cast, pointer, {receiver}, {word(ty(pointer))});
          }
          struct RestoreDefault {
            Gen& gen;
            std::optional<ValueId> receiver;
            bool in_default;
            ~RestoreDefault() {
              gen.this_ = receiver;
              gen.in_aggregate_default_ = in_default;
            }
          } restore{*this, std::exchange(this_, receiver), std::exchange(in_aggregate_default_, true)};
          pinned([&] {
            initialize(initializing_place(destination), child(x, get<ast::DefaultMemberInit>(x).init), false, select_element);
          });
        } else {
          initialize(destination, x, zeroed, select_element);
        }
        elements.destroy(destination, destructor_of(type));
        // [basic.life], [dcl.init.aggr]: a later default can read an earlier initialized
        // scalar member before initialization of the complete aggregate finishes.
        if (!array && bases.empty() && !destination.bit_field && destination.subobject_init != SubobjectInit::scalar) {
          TypeClass kind = cls(type);
          if (kind == TypeClass::bool_ || kind == TypeClass::integer) begin_lifetime(destination);
        }
        ++i;
      }
      return;
    }
    if (is<ast::Lambda>(e)) {
      // A closure object: each capture's member initialized in order ([expr.prim.lambda.capture]/15),
      // the completed ones destroyed if a later one throws ([except.ctor]/3).
      Obligation captures(*this);
      for (ast::Child c : ast_.children(get<ast::Lambda>(e).inits)) {
        At x = child(e, c);
        auto m = get<ast::MemberInit>(x);
        const Place member = subobject(p, ir::Step::field, m.field, m.type);
        initialize(member, child(x, m.init), zeroed);
        captures.destroy(member, destructor_of(m.type));
      }
      return;
    }
    if (is<ast::DefaultInit>(e) || is<ast::ValueInit>(e)) {
      const bool value = is<ast::ValueInit>(e);
      if (p.subobject_init == SubobjectInit::scalar_array) {
        const auto type = facts_.element(p.type);
        const Place first = subobject(p, ir::Step::elem, 0, type);
        // Complete even an omitted array before evaluating the next member's initializer.
        for_array_indices(p.type, [&](ValueId index) {
          const Place leaf = indexed_element(first, index);
          if (value && !zeroed) store_initializer(leaf, zero(type));
          else begin_lifetime(leaf);
        });
        return;
      }
      if (p.subobject_init == SubobjectInit::scalar) {
        if (value && (!zeroed || p.bit_field)) store_initializer(p, zero(p.type));
        else if (!p.bit_field) begin_lifetime(p);
        return;
      }
      if (!value) return;
      if (zeroed) {
        // An omitted flat record can be represented as one ValueInit rather than a list.
        // Commit each field's lifetime before the next array element is evaluated.
        if (p.subobject_init == SubobjectInit::flat_record) {
          const auto owner = facts_.class_entity(p.type);
          for (uint32_t i = 0; auto type = facts_.field_type(owner, i); ++i)
            if (cls(*type) == TypeClass::bool_ || cls(*type) == TypeClass::integer) {
              const Place field = subobject(p, ir::Step::field, i, *type);
              if (field.bit_field) store_initializer(field, zero(*type));
              else begin_lifetime(field);
            }
        }
        if (contains_wasm_pmd(p.type)) zero_init_wasm_pmds(p);
        return;
      }
      // A flat record element's integral fields are initialized one at a time, in order.
      if constexpr (F::evaluating_constants) {
        if (p.subobject_init == SubobjectInit::flat_record) {
          const auto owner = facts_.class_entity(p.type);
          for (uint32_t i = 0; auto type = facts_.field_type(owner, i); ++i)
            store_initializer(subobject(p, ir::Step::field, i, *type), zero(*type));
          return;
        }
      }
      if (cls(p.type) == TypeClass::record || cls(p.type) == TypeClass::array) zero_fill(p);
      else store_initializer(p, zero(p.type));
      return;
    }
    if (cls(p.type) == TypeClass::record || cls(p.type) == TypeClass::array) {
      copy(p, class_source(e));
      return;
    }
    // Lower the complete operand before attaching initialization authority to the store.
    store_initializer(p, rvalue(e));
  }

  // An argument: a glvalue binds a reference parameter, so it passes its object's address.
  ValueId argument(At a) { return is_lvalue(a) ? address(a) : rvalue(a); }

  struct SelectionGuard {
    Gen& gen;
    bool selecting;
    bool selecting_return;
    SelectionGuard(Gen& g, bool active, bool require_checked)
        : gen(g), selecting(g.selecting_initializer_), selecting_return(g.selecting_return_) {
      if (active) {
        gen.selecting_initializer_ = true;
        if (require_checked) gen.selecting_return_ = true;
      }
    }
    ~SelectionGuard() {
      gen.selecting_initializer_ = selecting;
      gen.selecting_return_ = selecting_return;
    }
  };

  // A temporary ([class.temporary]): initialized from a prvalue, ended with the full-expression
  // or, when a reference it is bound to extends it, with that reference's scope.
  Place materialize_value(At site, At value, ast::QualType type,
                          ast::EntityId destructor = ast::EntityId::none,
                          uint32_t extended = 0, bool select_class = false) {
    Position here(*this, site.offset);
    if (extended == 1 && (selecting_initializer_ || branches_ > 0 || in_static_init_))
      unsupported(site, in_static_init_
                            ? "requiring lifetime extension in a static or namespace-scope initializer"
                            : "requiring lifetime extension in a conditional operand or class initializer selection");
    bool zeroed = value_initializes(value);
    Place p = begin_object(type, zeroed ? ir::Init::zero : ir::Init::indeterminate, ir::Storage::temporary);
    {
      const bool selection = select_class || selects_class_initializer(value);
      SelectionGuard guard(*this, selection, !select_class);
      initialize(p, value, zeroed, selection);
    }
    begin_lifetime(p);
    Ending end{p, destructor, ir::Storage::temporary};
    if (extended == 1) scopes_.back().push_back(end);
    else if (temps_.empty()) unsupported(site, "outside a full-expression");
    // In a conditionally evaluated operand, the join passes on the temporary's address, null on
    // the paths that did not create it, and the full-expression ends it only if it exists
    // ([class.temporary]/4, #740).
    else temps_.back().push_back(end);
    return p;
  }

  // A selected class prvalue initializes the temporary directly: `x = c ? T{…} : T{…}` binds the
  // copy assignment's reference parameter to it ([expr.cond]/7, [class.temporary]/2, #740).
  Place materialize(At a, bool select_class = false) {
    const auto m = get<ast::Materialize>(a);
    const At value = child(a, m.operand);
    return materialize_value(a, value, m.info.type, m.destructor, m.extended,
                             select_class || class_selection(value) || has_bit_cast_result(value));
  }

  // The object a class prvalue is copied from: a glvalue of the class converted to a prvalue
  // ([conv.lval]), whose copy constructor is trivial.
  Place class_source(At e) {
    while (is<ast::Paren>(e) || is<ast::DefaultArg>(e))
      e = child(e, is<ast::Paren>(e) ? get<ast::Paren>(e).operand : get<ast::DefaultArg>(e).arg);
    if (is<ast::DefaultSourceContext>(e)) return with_default_source(e, [&](At arg) { return class_source(arg); });
    if (is<ast::ImplicitConversion>(e)) {
      auto c = get<ast::ImplicitConversion>(e);
      if (c.conversion == ast::ConversionKind::lvalue_to_rvalue) return lvalue(child(e, c.operand));
    }
    // N3096 §§6.2.4, 6.5.16.1. The callee may read the old target.
    // Give the result its own storage until the full expression ends.
    if (ordinary_call_expression(e) && class_prvalue(info(e)) && cls(info(e).type) == TypeClass::record &&
        destructor_of(info(e).type) == ast::EntityId::none)
      return materialize_value(e, e, info(e).type);
    unsupported(e, "as a class prvalue");
  }
  void copy(const Place& dst, const Place& src) {
    ValueId ops[] = {dst.ptr, src.ptr};
    std::uint64_t imms[] = {word(ty(dst.type))};
    stateful(ir::Op::copy, {}, ops, imms);
  }
  // Zero-initializes ([dcl.init.general]) an object whose storage was not allocated zero: copies
  // the representation of one that is. Because `ir::Op::copy` copies only a record's non-virtual
  // size (`nvsize`), a complete record with virtual bases also copies each virtual base subobject
  // from the same zeroed temporary.
  void zero_fill(const Place& p, bool complete = true) {
    const Place zeros = begin_object(p.type, ir::Init::zero, ir::Storage::temporary);
    begin_lifetime(zeros);
    copy(p, zeros);
    if constexpr (!F::evaluating_constants) {
      if (complete && cls(p.type) == TypeClass::record) {
        const ast::EntityId owner = facts_.class_entity(p.type);
        for (const ast::EntityId vbase : facts_.virtual_bases_of(owner)) {
          const ast::QualType vbase_type = facts_.interners().intern_type(ast::TClass{vbase});
          const std::uint32_t key = std::to_underlying(vbase);
          copy(subobject(p, ir::Step::base, key, vbase_type),
               subobject(zeros, ir::Step::base, key, vbase_type));
        }
      }
    }
    ValueId ops[] = {zeros.ptr};
    stateful(ir::Op::obj__end, {}, ops);
    std::uint64_t imms[] = {std::to_underlying(ir::Storage::temporary)};
    stateful(ir::Op::dealloc, {}, ops, imms);
    if (contains_wasm_pmd(p.type, complete)) zero_init_wasm_pmds(p, complete);
  }
  ValueId zero(ast::QualType t) {
    if (in_.types.is<ast::TMemberPtr>(in_.types.canon(t))) throw Unsupported{"value-initializing a pointer to member"};
    if (cls(t) == TypeClass::pointer || is_nullptr(t)) return constant(t, facts_.null_constant(t));
    if (cls(t) == TypeClass::floating) return float_constant(t, 0.0);
    return int_constant(t, 0);
  }

  void if_(At a) {
    auto s = get<ast::If>(a);
    push_scope();
    stmt(child(a, s.init));
    ValueId c = condition(child(a, s.condition));
    ir::BlockId then_b = new_block(), join = new_block();
    ir::BlockId else_b = s.else_.id != NodeId::none ? new_block() : join;
    cond_br(c, edge(then_b), edge(else_b));
    enter(then_b);
    substmt(child(a, s.then_));
    if (live_) br(join);
    if (s.else_.id != NodeId::none) {
      enter(else_b);
      substmt(child(a, s.else_));
      if (live_) br(join);
    }
    enter(join);
    pop_scope();
  }

  // [stmt.if]: the first substatement on `consteval_br`'s consteval edge, the second on its
  // runtime edge; `if !consteval` swaps them.
  void if_consteval(At a) {
    auto s = get<ast::IfConsteval>(a);
    ir::BlockId then_b = new_block(), join = new_block();
    ir::BlockId else_b = s.else_.id != NodeId::none ? new_block() : join;
    ir::SuccRef succs[] = {edge(s.negated ? else_b : then_b), edge(s.negated ? then_b : else_b)};
    emit(ir::Op::consteval_br, {}, {}, {}, ir::bit(ir::Flag::observes_context), succs);
    live_ = false;
    enter(then_b);
    substmt(child(a, s.then_));
    if (live_) br(join);
    if (s.else_.id != NodeId::none) {
      enter(else_b);
      substmt(child(a, s.else_));
      if (live_) br(join);
    }
    enter(join);
  }

  // A condition's value ([stmt.pre]); a variable it declares begins in the current scope first.
  ValueId condition(At c) {
    if (is<ast::CondDecl>(c)) {
      auto d = get<ast::CondDecl>(c);
      {
        Position at(*this, child(c, d.var).offset);
        local_var(child(c, d.var));
      }
      return full_expression([&] { return rvalue(child(c, d.value)); });
    }
    return full_expression([&] { return rvalue(c); });
  }

  // [basic.start.dynamic]: the variable's object is initialized, then its destructor is registered
  // with `__cxa_atexit(destructor, &object, &__dso_handle)` ([basic.start.term]). Under a guard,
  // only while the guard's first byte is zero, which it then sets: `if (!*(char*)&guard) { init;
  // *(char*)&guard = 1; atexit(destructor); }`. Startup runs on one thread, so the unit needs no
  // `__cxa_guard_acquire`; a peer's acquire and release read and set the same byte (Itanium C++
  // ABI §2.8, §3.3.3).
  struct StaticInitGuard {
    Gen& gen;
    bool prev;
    explicit StaticInitGuard(Gen& g) : gen(g), prev(std::exchange(g.in_static_init_, true)) {}
    ~StaticInitGuard() { gen.in_static_init_ = prev; }
  };

  void static_init(At a) {
    auto si = get<ast::StaticInit>(a);
    Place p{pure(ir::Op::global, facts_.pointer_to(si.type), {}, {word(si.variable)}), si.type};
    std::optional<Place> guard;
    ir::BlockId join{};
    if (si.guard != ast::EntityId::none) {
      const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
      guard = Place{pure(ir::Op::global, facts_.pointer_to(byte), {}, {word(si.guard)}), byte};
      ValueId fresh = pure(ir::Op::icmp, facts_.bool_type(), {load(*guard), int_constant(byte, 0)},
                           {std::to_underlying(ir::Pred::eq)});
      ir::BlockId init_b = new_block();
      join = new_block();
      cond_br(fresh, edge(init_b), edge(join));
      enter(init_b);
    }
    if (si.init.id != NodeId::none) {
      if (facts_.is_reference(si.type) && materializes_temporary(ast_, si.init.id))
        throw Unsupported{"a materialized temporary in a namespace-scope reference initializer"};
      StaticInitGuard static_guard(*this);
      pinned([&] {
        full_expression([&] {
          initialize(p, child(a, si.init), false);
          return 0;
        });
      });
    }
    if (guard) store(*guard, int_constant(guard->type, 1));
    if (si.destructor != ast::EntityId::none) at_exit(p, si.destructor, si.atexit, si.dso);
    if (guard) {
      br(join);
      enter(join);
    }
  }
  // Registers `destructor` to run on the object at `p` at exit with `__cxa_atexit(destructor,
  // object, &__dso_handle)` ([basic.start.term]).
  void at_exit(const Place& p, ast::EntityId destructor, ast::EntityId atexit_fn, ast::EntityId dso) {
    ast::QualType vp = facts_.pointer_to(facts_.int_type());  // any object pointer: the callee takes void*
    auto atexit = [&](ValueId object) {
      ValueId args[] = {pure(ir::Op::func_addr, vp, {}, {word(destructor)}), object, pure(ir::Op::global, vp, {}, {word(dso)})};
      call_fn(atexit_fn, facts_.int_type(), args);
    };
    if (cls(p.type) != TypeClass::array) return atexit(p.ptr);
    // An array's elements are each registered, the first first, so that the last is destroyed
    // first: a loop over the innermost elements, from the first.
    Place first = p;
    std::uint64_t n = 1;
    while (cls(first.type) == TypeClass::array) {
      n *= facts_.bound(first.type);
      first = subobject(first, ir::Step::elem, 0, facts_.element(first.type));
    }
    ast::QualType it = facts_.ptrdiff_type();
    ir::BlockId head = new_block({it}), body = new_block(), done = new_block();
    br(head, {int_constant(it, 0)});
    enter(head);
    ValueId i = b_.param(head, 1);
    cond_br(pure(ir::Op::icmp, facts_.bool_type(), {i, int_constant(it, std::int64_t(n))}, {std::to_underlying(ir::Pred::slt)}),
            edge(body), edge(done));
    enter(body);
    atexit(pure(ir::Op::ptr_add, facts_.pointer_to(first.type), {first.ptr, i}, {word(ty(first.type))}));
    br(head, {arith(ast::BinaryOp::add, it, i, int_constant(it, 1))});
    enter(done);
  }

  // The entity identifies a static local independently of the declaration's control flow
  // ([stmt.dcl]/3). Form its address where it is needed so a skipped declaration and its reads
  // do not require the interpreter to materialize the object.
  Place static_place(const ast::LocalRec& local) {
    return {pure(ir::Op::global, facts_.pointer_to(local.type), {}, {word(local.entity)}), local.type};
  }

  // [stmt.dcl]/3: a static local's object is its entity's. Unless constant-initialized with
  // nothing to destroy, it is initialized the first time control passes here, once even with
  // several threads: `if (__cxa_guard_acquire(&guard)) { init; atexit(destructor); __cxa_guard_release(&guard); }`
  // (Itanium C++ ABI §3.3.3), the acquire called on every pass.
  void static_var(At a) {
    auto s = get<ast::StaticVar>(a);
    const ast::LocalRec rec = in_.seqs.at(fn_.body.locals, s.local);
    const bool needs_guard = s.destructor != ast::EntityId::none ||
                             (s.value == ast::ConstId::none && s.init.id != NodeId::none);
    const auto g = needs_guard ? std::ranges::find(fn_.guards, rec.entity, &FunctionInput::StaticGuard::variable)
                               : fn_.guards.end();
    const bool inline_guard = !facts_.target().threads || !fn_.threadsafe_statics;
    if (needs_guard && (g == fn_.guards.end() || (!inline_guard && fn_.guard_acquire == ast::EntityId::none))) {
      // Constant evaluation has no guard or exit registration. A usable object is already
      // constant-initialized. Otherwise, passing the declaration is not constant ([expr.const]).
      if (s.usable_in_constant_expressions) return;
      emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::not_constexpr));
      live_ = false;
      return;
    }
    if (!s.usable_in_constant_expressions) {
      // The declaration is forbidden on an evaluated constant path even without a read.
      ir::BlockId invalid = new_block(), runtime = new_block();
      ir::SuccRef succs[] = {edge(invalid), edge(runtime)};
      emit(ir::Op::consteval_br, {}, {}, {}, 0, succs);
      enter(invalid);
      emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::not_constexpr));
      enter(runtime);
    }
    if (!needs_guard) return;
    if (inline_guard) {
      // Single-threaded targets or `-fno-threadsafe-statics`: test/set byte 0 of the guard inline
      // with zero `__cxa_guard_*` runtime calls.
      const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
      const Place guard_byte{pure(ir::Op::global, facts_.pointer_to(byte), {}, {word(g->guard)}), byte};
      const ValueId fresh = pure(ir::Op::icmp, facts_.bool_type(), {load(guard_byte), int_constant(byte, 0)},
                                 {std::to_underlying(ir::Pred::eq)});
      ir::BlockId init_b = new_block(), join = new_block();
      cond_br(fresh, edge(init_b), edge(join));
      enter(init_b);
      const Place p = static_place(rec);
      if (s.init.id != NodeId::none && s.value == ast::ConstId::none) {
        StaticInitGuard static_guard(*this);
        full_expression([&] {
          initialize(p, child(a, s.init), false);
          return 0;
        });
      }
      if (s.destructor != ast::EntityId::none) {
        const ast::EntityId dtor = g->atexit_destructor != ast::EntityId::none ? g->atexit_destructor : s.destructor;
        at_exit(p, dtor, fn_.atexit, fn_.dso);
      }
      store(guard_byte, int_constant(byte, 1));
      br(join);
      enter(join);
      return;
    }
    ast::QualType vp = facts_.pointer_to(facts_.int_type());
    ValueId guard[] = {pure(ir::Op::global, vp, {}, {word(g->guard)})};
    ValueId first = *call_fn(fn_.guard_acquire, facts_.int_type(), guard);
    ValueId taken = pure(ir::Op::icmp, facts_.bool_type(), {first, int_constant(facts_.int_type(), 0)}, {std::to_underlying(ir::Pred::ne)});
    ir::BlockId init_b = new_block(), join = new_block();
    cond_br(taken, edge(init_b), edge(join));
    enter(init_b);
    const Place p = static_place(rec);
    if (s.init.id != NodeId::none && s.value == ast::ConstId::none) {
      // If the initializer throws, the variable is not initialized, and the next pass tries
      // again ([stmt.dcl]/3): __cxa_guard_abort (Itanium C++ ABI §3.3.3).
      Obligation guarded(*this);
      guarded.release(fn_.guard_abort, guard);
      Unmodeled unguarded(*this, fn_.guard_abort == ast::EntityId::none);
      StaticInitGuard static_guard(*this);
      full_expression([&] {
        initialize(p, child(a, s.init), false);
        return 0;
      });
    }
    if (s.destructor != ast::EntityId::none) {
      const ast::EntityId dtor = g->atexit_destructor != ast::EntityId::none ? g->atexit_destructor : s.destructor;
      at_exit(p, dtor, fn_.atexit, fn_.dso);
    }
    call_fn(fn_.guard_release, facts_.int_type(), guard, ImplicitObject::none, true);
    br(join);
    enter(join);
  }

  struct Loop {
    ir::BlockId next, exit;     // where `continue` and `break` go
    std::size_t depth;          // the scopes `break` leaves open
    std::size_t continue_depth; // the scopes `continue` leaves open
    bool in_loop = true;        // false for a switch outside every loop: no `continue`
  };

  // [stmt.break], [stmt.cont]: an expansion's break exits the whole expansion.
  // Its continue leaves this instance's scope and reaches the next instance.
  void expansion_stmt(At a) {
    const auto expansion = get<ast::ExpansionStmt>(a);
    if (expansion.dependent) unsupported(a, "with a dependent expansion statement");
    push_scope();
    stmt(child(a, expansion.init));
    stmt(child(a, expansion.range));
    const ir::BlockId exit = new_block();
    const auto depth = scopes_.size();
    for (ast::Child instance : ast_.children(expansion.body)) {
      const ir::BlockId next = new_block();
      loops_.push_back({next, exit, depth, depth});
      stmt(child(a, instance));
      loops_.pop_back();
      if (live_) br(next);
      enter(next);
    }
    if (live_) br(exit);
    enter(exit);
    pop_scope();
  }

  ValueId openmp_pointer(ValueId value, ast::QualType pointee) {
    const auto pointer = facts_.pointer_to(pointee);
    return pure(ir::Op::ptr_cast, pointer, {value}, {word(ty(pointer))});
  }

  std::optional<Place> openmp_global_reduction(ast::EntityId entity) const {
    for (const auto& [variable, partial] : openmp_reduction_globals_ | std::views::reverse)
      if (variable == entity) return partial;
    return std::nullopt;
  }

  Place global_place(ast::EntityId entity, ast::QualType type) {
    if (const auto partial = openmp_global_reduction(entity)) return *partial;
    return {pure(ir::Op::global, facts_.pointer_to(type), {}, {word(entity)}), type};
  }

  Place openmp_reduction_original(At a, ast::OpenMpReductionItem item, ast::QualType type) {
    if (item.global != ast::EntityId::none) return global_place(item.global, type);
    const auto original = slots_[item.local];
    if (!original) unsupported(a, "an OpenMP reduction without original storage");
    return *original;
  }

  ValueId openmp_environment(At a, std::span<const std::uint32_t> captures, std::span<const Place> controls = {},
                             std::span<const std::uint32_t> firstprivate = {}) {
    const auto opaque = facts_.void_pointer_type();
    const auto opaque_pointee = facts_.pointee(opaque);
    const auto prefix = static_cast<std::uint32_t>(controls.size());
    const auto size = std::max<std::size_t>(1, captures.size() + firstprivate.size() + prefix);
    const auto environment = begin_object(facts_.array_type(opaque, size), ir::Init::indeterminate);
    start_lifetime(environment);
    const auto first = subobject(environment, ir::Step::elem, 0, opaque);
    for (std::uint32_t i = 0; i < prefix; ++i) {
      const auto entry = subobject(environment, ir::Step::elem, i, opaque);
      store(entry, openmp_pointer(controls[i].ptr, opaque_pointee));
    }
    for (std::uint32_t i = 0; i < captures.size(); ++i) {
      if (!slots_[captures[i]]) unsupported(a, "an OpenMP shared variable without storage");
      const auto entry = subobject(environment, ir::Step::elem, i + prefix, opaque);
      store(entry, openmp_pointer(slots_[captures[i]]->ptr, opaque_pointee));
    }
    for (std::uint32_t i = 0; i < firstprivate.size(); ++i) {
      const auto original = slots_[firstprivate[i]];
      if (!original) unsupported(a, "an OpenMP firstprivate variable without original storage");
      const auto snapshot = begin_object(original->type, ir::Init::indeterminate);
      store(snapshot, load(*original));
      start_lifetime(snapshot);
      const auto entry = subobject(environment, ir::Step::elem, i + captures.size() + prefix, opaque);
      store(entry, openmp_pointer(snapshot.ptr, opaque_pointee));
    }
    return openmp_pointer(first.ptr, opaque_pointee);
  }

  void openmp_parallel_for(At a) {
    const auto directive = get<ast::OpenMpFor>(a);
    const At control = child(a, directive.loop);
    const auto loop = get<ast::OpenMpLoop>(control);
    const auto bounds = child(control, loop.bounds);
    const auto endpoints = get<ast::OpenMpLoopBounds>(bounds);
    const auto body = child(a, directive.body);
    const auto ordered = is<ast::OpenMpOrderedLoop>(body) ? std::optional(get<ast::OpenMpOrderedLoop>(body)) : std::nullopt;
    const auto integer = facts_.int_type();
    push_scope();
    const bool runtime_stride = endpoints.stride.id != NodeId::none;
    const auto controls = begin_object(facts_.array_type(integer, runtime_stride ? 3 : 2), ir::Init::indeterminate);
    start_lifetime(controls);
    const auto first = subobject(controls, ir::Step::elem, 0, integer);
    const auto bound = subobject(controls, ir::Step::elem, 1, integer);
    store(first, full_expression([&] { return rvalue(child(bounds, endpoints.initial)); }));
    store(bound, full_expression([&] { return rvalue(child(bounds, endpoints.bound)); }));
    std::optional<ValueId> stride;
    if (runtime_stride) {
      stride = full_expression([&] { return rvalue(child(bounds, endpoints.stride)); });
      store(subobject(controls, ir::Step::elem, 2, integer), *stride);
    }
    std::array<Place, 3> inputs{controls};
    std::uint32_t prefix = 1;
    if (loop.dynamic) {
      const auto cursor = begin_object(facts_.ptrdiff_type(), ir::Init::zero);
      start_lifetime(cursor);
      inputs[prefix++] = cursor;
    }
    std::optional<ValueId> order;
    if (ordered) {
      const auto range = openmp_range(load(first), load(bound), loop, endpoints.step, stride);
      const ValueId args[] = {range.count};
      const auto opaque = facts_.void_pointer_type();
      order = *call_fn(ordered->create, opaque, args);
      inputs[prefix++] = {*order, facts_.pointee(opaque)};
    }
    const auto environment = openmp_environment(a, in_.seqs.elements(directive.shared), std::span(inputs).first(prefix));
    if (loop.has_reduction()) {
      if (!slots_[loop.reduction] || fn_.openmp_runtime == ast::EntityId::none)
        unsupported(a, "an OpenMP reduction without a runtime binding");
      const ValueId args[] = {environment, pure(ir::Op::func_addr, facts_.void_pointer_type(), {}, {word(directive.worker)}),
                              slots_[loop.reduction]->ptr};
      call_fn(fn_.openmp_runtime, integer, args, ImplicitObject::none, true);
    } else {
      openmp_launch(a, environment, directive.worker, directive.threads);
    }
    if (ordered) {
      const ValueId args[] = {*order};
      call_fn(ordered->destroy, integer, args, ImplicitObject::none, true);
    }
    if (loop.lastprivate_index != ast::OpenMpLastprivateIndex::none) {
      const auto original = slots_[loop.induction];
      if (!original) unsupported(a, "an OpenMP lastprivate index without original storage");
      const auto range = openmp_range(load(first), load(bound), loop, endpoints.step, stride);
      if (loop.lastprivate_index == ast::OpenMpLastprivateIndex::including_empty) {
        openmp_store_final_index(*original, range);
      } else {
        const auto copy = new_block(), done = new_block();
        const auto zero = int_constant(facts_.ptrdiff_type(), 0);
        cond_br(openmp_less(zero, range.count), edge(copy), edge(done));
        enter(copy);
        openmp_store_final_index(*original, range);
        br(done);
        enter(done);
      }
    }
    pop_scope();
  }

  void openmp_launch(At a, ValueId environment, ast::EntityId worker, std::uint32_t threads,
                     std::optional<ValueId> enabled = std::nullopt, ast::EntityId conditional = ast::EntityId::none,
                     std::optional<ValueId> message = std::nullopt, bool warning = false) {
    if (fn_.openmp_parallel_runtime == ast::EntityId::none)
      unsupported(a, "an OpenMP parallel region without a runtime binding");
    const auto number_type = ast::builtin(facts_.interners(), ast::Builtin::unsigned_int);
    const auto entry = pure(ir::Op::func_addr, facts_.void_pointer_type(), {}, {word(worker)});
    auto requested = int_constant(number_type, threads);
    if (conditional != ast::EntityId::none) {
      const ValueId args[] = {environment, entry, requested, *enabled};
      if (message) {
        const ValueId diagnostic[] = {environment, entry, requested, *enabled, *message,
                                      int_constant(facts_.bool_type(), warning)};
        call_fn(conditional, facts_.int_type(), diagnostic, ImplicitObject::none, true);
      } else {
        call_fn(conditional, facts_.int_type(), args, ImplicitObject::none, true);
      }
      return;
    }
    if (enabled) requested = pure(ir::Op::select, number_type, {*enabled, requested, int_constant(number_type, 1)});
    const ValueId args[] = {environment, entry, requested};
    call_fn(fn_.openmp_parallel_runtime, facts_.int_type(), args, ImplicitObject::none, true);
  }

  void openmp_parallel(At a) {
    const auto region = get<ast::OpenMpParallel>(a);
    push_scope();
    std::optional<ValueId> enabled, message;
    auto runtime = ast::EntityId::none;
    bool warning = false;
    const auto body = child(a, region.body);
    if (is<ast::OpenMpParallelConditionBody>(body)) {
      const auto configured = get<ast::OpenMpParallelConditionBody>(body);
      enabled = full_expression([&] { return condition(child(body, configured.condition)); });
      if (configured.message.id != ast::NodeId::none)
        message = full_expression([&] { return rvalue(child(body, configured.message)); });
      warning = configured.warning;
      runtime = configured.runtime;
    }
    const auto environment = openmp_environment(a, in_.seqs.elements(region.shared), {},
                                                in_.seqs.elements(region.firstprivate_locals));
    openmp_launch(a, environment, region.worker, region.threads, enabled, runtime, message, warning);
    pop_scope();
  }

  void openmp_teams(At a) {
    const auto region = get<ast::OpenMpTeams>(a);
    const auto number_type = ast::builtin(facts_.interners(), ast::Builtin::unsigned_int);
    const auto opaque = facts_.void_pointer_type();
    push_scope();
    const auto environment = openmp_environment(a, in_.seqs.elements(region.shared));
    const ValueId args[] = {environment, pure(ir::Op::func_addr, opaque, {}, {word(region.worker)}),
                            int_constant(number_type, region.teams), int_constant(number_type, region.thread_limit)};
    call_fn(region.runtime, facts_.int_type(), args, ImplicitObject::none, true);
    pop_scope();
  }

  Place openmp_task_slot(Place environment, std::uint32_t index, ast::QualType type) {
    const auto position = indexed_element(environment, int_constant(facts_.ptrdiff_type(), index));
    return {openmp_pointer(position.ptr, type), type};
  }

  std::vector<ValueId> openmp_dependence_arguments(At a, ast::SeqId<ast::OpenMpDependence> dependences) {
    std::vector<std::uint32_t> reads, writes, mutexes;
    for (const auto& dependence : in_.seqs.elements(dependences)) {
      using enum ast::OpenMpDependenceKind;
      switch (dependence.kind) {
      case read: reads.push_back(dependence.local); break;
      case write: writes.push_back(dependence.local); break;
      case mutex: mutexes.push_back(dependence.local); break;
      }
    }
    const auto opaque = facts_.void_pointer_type();
    const auto size = facts_.size_type();
    std::vector<ValueId> arguments;
    arguments.reserve(mutexes.empty() ? 4 : 6);
    const auto append = [&](std::span<const std::uint32_t> locals) {
      arguments.push_back(openmp_pointer(openmp_environment(a, locals), opaque));
      arguments.push_back(int_constant(size, static_cast<std::int64_t>(locals.size())));
    };
    append(reads);
    append(writes);
    if (!mutexes.empty()) append(mutexes);
    return arguments;
  }

  void openmp_taskwait(At a) {
    const auto wait = get<ast::OpenMpTaskwait>(a);
    if (in_.seqs.size(wait.dependences) == 0) {
      call_fn(wait.runtime, facts_.int_type(), {}, ImplicitObject::none, true);
      return;
    }
    push_scope();
    const auto args = openmp_dependence_arguments(a, wait.dependences);
    call_fn(wait.runtime, facts_.int_type(), args, ImplicitObject::none, true);
    pop_scope();
  }

  void openmp_task(At a) {
    const auto task = get<ast::OpenMpTask>(a);
    auto body = child(a, task.body);
    const auto reduction = is<ast::OpenMpTaskReductionBody>(body) ? std::optional(get<ast::OpenMpTaskReductionBody>(body))
                                                                   : std::nullopt;
    if (reduction) body = child(body, reduction->body);
    const auto final_body = is<ast::OpenMpTaskFinalBody>(body) ? std::optional(get<ast::OpenMpTaskFinalBody>(body))
                                                             : std::nullopt;
    const auto taskloop = is<ast::OpenMpTaskloopBody>(body) ? std::optional(get<ast::OpenMpTaskloopBody>(body))
                                                          : std::nullopt;
    std::optional<OpenMpRange> range;
    std::optional<ir::BlockId> done;
    std::optional<ValueId> loop_immediate, loop_final;
    std::optional<ast::OpenMpTaskloopControl> taskloop_control;
    std::uint32_t taskloop_grainsize = 0;
    if (taskloop) {
      const auto controls = child(body, taskloop->control);
      taskloop_control = get<ast::OpenMpTaskloopControl>(controls);
      taskloop_grainsize = taskloop->grainsize;
      if (taskloop_control->immediate.id != ast::NodeId::none)
        loop_immediate = full_expression([&] { return rvalue(child(controls, taskloop_control->immediate)); });
      if (taskloop_control->final.id != ast::NodeId::none)
        loop_final = full_expression([&] { return rvalue(child(controls, taskloop_control->final)); });
      const auto control = child(controls, taskloop_control->loop);
      const auto loop = get<ast::OpenMpLoop>(control);
      const auto bounds = child(control, loop.bounds);
      const auto endpoints = get<ast::OpenMpLoopBounds>(bounds);
      const auto initial = full_expression([&] { return rvalue(child(bounds, endpoints.initial)); });
      const auto bound = full_expression([&] { return rvalue(child(bounds, endpoints.bound)); });
      range = openmp_range(initial, bound, loop, endpoints.step);
      const auto submit = new_block();
      done = new_block();
      const auto nonempty = openmp_less(int_constant(facts_.ptrdiff_type(), 0), range->count);
      if (taskloop->lastprivate_index == ast::OpenMpLastprivateIndex::including_empty) {
        const auto copy_initial = new_block();
        cond_br(nonempty, edge(submit), edge(copy_initial));
        enter(copy_initial);
        const auto original = slots_[loop.induction];
        if (!original) unsupported(a, "an OpenMP taskloop lastprivate index without original storage");
        store(*original, initial);
        br(*done);
      } else cond_br(nonempty, edge(submit), edge(*done));
      enter(submit);
    }
    const auto shared = in_.seqs.elements(task.shared);
    const auto firstprivate = in_.seqs.elements(task.firstprivate_locals);
    const auto lastprivate = taskloop ? in_.seqs.elements(taskloop->lastprivate_locals)
                                      : std::vector<std::uint32_t>{};
    const auto opaque = facts_.void_pointer_type();
    const auto opaque_pointee = facts_.pointee(opaque);
    const std::uint32_t prefix = taskloop ? 2u + !lastprivate.empty() : 0u;
    const auto count = prefix + shared.size() + firstprivate.size() + lastprivate.size() + reduction.has_value();
    push_scope();
    const auto storage = begin_object(facts_.array_type(opaque, std::max<std::size_t>(1, count)),
                                      ir::Init::indeterminate);
    start_lifetime(storage);
    const auto environment = subobject(storage, ir::Step::elem, 0, opaque);
    std::uint32_t i = prefix;
    for (const auto local : shared) {
      if (!slots_[local]) unsupported(a, "an OpenMP task shared variable without storage");
      store(openmp_task_slot(environment, i++, opaque), openmp_pointer(slots_[local]->ptr, opaque_pointee));
    }
    // Store copies inline because the runtime retains the buffer past the generating statement.
    for (const auto local : firstprivate) {
      if (!slots_[local]) unsupported(a, "an OpenMP task firstprivate variable without original storage");
      const auto original = *slots_[local];
      store(openmp_task_slot(environment, i++, original.type), load(original));
    }
    if (!lastprivate.empty()) {
      const auto wide = facts_.ptrdiff_type();
      const auto end = arith(ast::BinaryOp::add, wide, range->first, range->count);
      store(openmp_task_slot(environment, 2, wide), end);
      for (const auto local : lastprivate) {
        if (!slots_[local]) unsupported(a, "an OpenMP taskloop lastprivate variable without original storage");
        store(openmp_task_slot(environment, i++, opaque), openmp_pointer(slots_[local]->ptr, opaque_pointee));
      }
    }
    if (reduction) {
      const auto original = openmp_reduction_original(a, reduction->item, facts_.int_type());
      const ValueId argument[] = {original.ptr};
      const auto sum = *call_fn(reduction->find, facts_.pointer_to(facts_.int_type()), argument);
      store(openmp_task_slot(environment, i, opaque), openmp_pointer(sum, opaque_pointee));
    }
    std::array<ValueId, 11> args{
        openmp_pointer(environment.ptr, opaque_pointee),
        int_constant(facts_.size_type(), static_cast<std::int64_t>(count * facts_.pointer_size())),
        pure(ir::Op::func_addr, opaque, {}, {word(task.worker)})};
    std::size_t argument_count = 3;
    if (final_body || loop_immediate || loop_final || in_.seqs.size(task.dependences) != 0) {
      const auto dependences = openmp_dependence_arguments(a, task.dependences);
      std::ranges::copy(dependences, args.begin() + argument_count);
      argument_count += dependences.size();
    }
    if (final_body) {
      args[argument_count++] = full_expression([&] { return rvalue(child(body, final_body->condition)); });
      args[argument_count++] = int_constant(facts_.bool_type(), final_body->immediate);
    } else if (loop_immediate || loop_final) {
      const auto disabled = int_constant(facts_.bool_type(), 0);
      args[argument_count++] = loop_final.value_or(disabled);
      args[argument_count++] = loop_immediate.value_or(disabled);
    }
    const auto arguments = std::span(args).first(argument_count);
    if (taskloop_control) openmp_submit_taskloop(*taskloop_control, taskloop_grainsize, *range, environment, task.submit, arguments);
    else call_fn(task.submit, facts_.int_type(), arguments, ImplicitObject::none, true);
    pop_scope();
    if (done) {
      br(*done);
      enter(*done);
    }
  }

  Place openmp_capture(Place environment, std::uint32_t index, ast::QualType type) {
    const auto position = indexed_element(environment, int_constant(facts_.ptrdiff_type(), index));
    return {openmp_pointer(load(position), type), type};
  }

  void openmp_bind_shared(Place environment, ast::SeqId<std::uint32_t> shared, std::uint32_t prefix) {
    const auto captures = in_.seqs.elements(shared);
    for (std::uint32_t i = 0; i < captures.size(); ++i) {
      const auto type = in_.seqs.at(fn_.body.locals, captures[i]).type;
      slots_[captures[i]] = openmp_capture(environment, i + prefix,
                                           facts_.is_reference(type) ? facts_.referee(type) : type);
    }
  }

  ValueId openmp_less(ValueId lhs, ValueId rhs) {
    return pure(ir::Op::icmp, facts_.bool_type(), {lhs, rhs}, {std::to_underlying(ir::Pred::slt)});
  }

  struct OpenMpOrder {
    ValueId state;
    ast::EntityId iteration;
    ast::EntityId finish;
  };

  struct OpenMpRange {
    ValueId first;
    ValueId count;
    std::int64_t step = 1;
    std::optional<ValueId> runtime_stride{};
    std::optional<OpenMpOrder> ordered{};
  };

  struct OpenMpInterval {
    ValueId begin;
    ValueId end;
  };

  void openmp_iteration_body(At statement, ir::BlockId next, ir::BlockId exit) {
    loops_.push_back({next, exit, scopes_.size(), scopes_.size()});
    substmt(statement);
    loops_.pop_back();
    if (live_) br(next);
  }

  ValueId openmp_induction(ValueId first, ValueId iteration, std::int64_t step,
                            std::optional<ValueId> runtime_stride = std::nullopt) {
    const auto wide = facts_.ptrdiff_type();
    if (runtime_stride) iteration = arith(ast::BinaryOp::mul, wide, iteration, *runtime_stride);
    else if (step != 1) iteration = arith(ast::BinaryOp::mul, wide, iteration, int_constant(wide, step));
    return arith(ast::BinaryOp::add, wide, first, iteration);
  }

  void openmp_iteration(At statement, Place index, ValueId iteration, ValueId first,
                        ir::BlockId next, ir::BlockId exit, std::int64_t step = 1,
                        std::optional<ValueId> runtime_stride = std::nullopt,
                        std::optional<OpenMpOrder> ordered = std::nullopt) {
    const auto induction = openmp_induction(first, iteration, step, runtime_stride);
    const auto integer = facts_.int_type();
    store(index, pure(ir::Op::iconv, integer, {induction}));
    const auto finish = ordered ? new_block() : next;
    if (ordered) {
      const ValueId args[] = {ordered->state, iteration};
      call_fn(ordered->iteration, integer, args, ImplicitObject::none, true);
    }
    openmp_iteration_body(statement, finish, exit);
    if (ordered) {
      enter(finish);
      call_fn(ordered->finish, integer, {}, ImplicitObject::none, true);
      br(next);
    }
  }

  void openmp_iterations(At statement, Place index, ValueId begin, ValueId end, ValueId first,
                         std::int64_t step = 1, std::optional<ValueId> runtime_stride = std::nullopt,
                         std::optional<OpenMpOrder> ordered = std::nullopt) {
    const auto wide = facts_.ptrdiff_type();
    const auto head = new_block({wide}), body = new_block(), next = new_block(), exit = new_block();
    br(head, {begin});
    enter(head);
    const auto iteration = b_.param(head, 1);
    cond_br(openmp_less(iteration, end), edge(body), edge(exit));
    enter(body);
    openmp_iteration(statement, index, iteration, first, next, exit, step, runtime_stride, ordered);
    enter(next);
    br(head, {arith(ast::BinaryOp::add, wide, iteration, int_constant(wide, 1))});
    enter(exit);
  }

  ValueId openmp_group_count(ValueId count, const ast::OpenMpLoop& loop) {
    if (loop.unroll_factor == 1) return count;
    const auto wide = facts_.ptrdiff_type();
    const auto rounded = arith(ast::BinaryOp::add, wide, count, int_constant(wide, loop.unroll_factor - 1));
    return arith(ast::BinaryOp::div, wide, rounded, int_constant(wide, loop.unroll_factor));
  }

  void openmp_iteration_groups(At statement, Place index, ValueId begin, ValueId end, OpenMpRange range,
                               const ast::OpenMpLoop& loop) {
    if (loop.unroll_factor == 1) {
      openmp_iterations(statement, index, begin, end, range.first, range.step, range.runtime_stride, range.ordered);
      return;
    }
    const auto wide = facts_.ptrdiff_type();
    const auto factor = int_constant(wide, loop.unroll_factor);
    const auto head = new_block({wide}), body = new_block(), advance = new_block(), exit = new_block();
    br(head, {begin});
    enter(head);
    const auto group = b_.param(head, 1);
    cond_br(openmp_less(group, end), edge(body), edge(exit));
    enter(body);
    const auto start = arith(ast::BinaryOp::mul, wide, group, factor);
    for (std::uint32_t lane = 0; lane < loop.unroll_factor; ++lane) {
      const auto iteration = lane == 0 ? start : arith(ast::BinaryOp::add, wide, start, int_constant(wide, lane));
      const auto run = new_block();
      const auto next = lane + 1 == loop.unroll_factor ? advance : new_block();
      cond_br(openmp_less(iteration, range.count), edge(run), edge(advance));
      enter(run);
      openmp_iteration(statement, index, iteration, range.first, next, exit);
      if (next != advance) enter(next);
    }
    enter(advance);
    br(head, {arith(ast::BinaryOp::add, wide, group, int_constant(wide, 1))});
    enter(exit);
  }

  void openmp_cyclic_chunks(ValueId groups, ValueId rank, ValueId threads, std::uint32_t size,
                            std::function_ref<void(OpenMpInterval)> visit) {
    const auto wide = facts_.ptrdiff_type();
    const auto chunk = int_constant(wide, size);
    const auto stride = arith(ast::BinaryOp::mul, wide, threads, chunk);
    const auto head = new_block({wide}), body = new_block(), exit = new_block();
    br(head, {arith(ast::BinaryOp::mul, wide, rank, chunk)});
    enter(head);
    const auto begin = b_.param(head, 1);
    cond_br(openmp_less(begin, groups), edge(body), edge(exit));
    enter(body);
    const auto past_chunk = arith(ast::BinaryOp::add, wide, begin, chunk);
    const auto end = pure(ir::Op::select, wide, {openmp_less(groups, past_chunk), groups, past_chunk});
    visit({begin, end});
    br(head, {arith(ast::BinaryOp::add, wide, begin, stride)});
    enter(exit);
  }

  OpenMpRange openmp_range(ValueId initial, ValueId bound, const ast::OpenMpLoop& loop, std::uint32_t step,
                           std::optional<ValueId> runtime_stride = std::nullopt) {
    const auto wide = facts_.ptrdiff_type();
    const auto first = pure(ir::Op::iconv, wide, {initial});
    const auto limit = pure(ir::Op::iconv, wide, {bound});
    auto count = arith(ast::BinaryOp::sub, wide, limit, first);
    if (loop.inclusive) count = arith(ast::BinaryOp::add, wide, count, int_constant(wide, 1));
    const auto zero = int_constant(wide, 0);
    count = pure(ir::Op::select, wide, {openmp_less(count, zero), zero, count});
    if (runtime_stride) {
      const auto one = int_constant(wide, 1);
      const auto loaded = pure(ir::Op::iconv, wide, {*runtime_stride});
      const auto valid = openmp_less(zero, loaded);
      const auto stride = pure(ir::Op::select, wide, {valid, loaded, one});
      count = pure(ir::Op::select, wide, {valid, count, zero});
      const auto rounded = arith(ast::BinaryOp::add, wide, count, arith(ast::BinaryOp::sub, wide, stride, one));
      count = arith(ast::BinaryOp::div, wide, rounded, stride);
      runtime_stride = stride;
    } else if (step != 1) {
      const auto rounded = arith(ast::BinaryOp::add, wide, count, int_constant(wide, step - 1));
      count = arith(ast::BinaryOp::div, wide, rounded, int_constant(wide, step));
    }
    return {first, count, step, runtime_stride};
  }

  OpenMpRange openmp_range(At control) {
    const auto loop = get<ast::OpenMpLoop>(control);
    const auto bounds = child(control, loop.bounds);
    const auto endpoints = get<ast::OpenMpLoopBounds>(bounds);
    const auto initial = full_expression([&] { return rvalue(child(bounds, endpoints.initial)); });
    const auto bound = full_expression([&] { return rvalue(child(bounds, endpoints.bound)); });
    return openmp_range(initial, bound, loop, endpoints.step);
  }

  void openmp_submit_taskloop(const ast::OpenMpTaskloopControl& control, std::uint32_t grainsize, OpenMpRange range,
                              Place environment, ast::EntityId submit, std::span<const ValueId> arguments) {
    const auto wide = facts_.ptrdiff_type();
    const auto integer = facts_.int_type();
    const auto zero = int_constant(wide, 0);
    const auto one = int_constant(wide, 1);
    const auto [count, length, remainder] = [&] {
      if (grainsize != 0) {
        const auto grain = int_constant(wide, grainsize);
        const auto before_last = arith(ast::BinaryOp::sub, wide, range.count, one);
        const auto complete_grains = arith(ast::BinaryOp::div, wide, before_last, grain);
        return std::tuple{arith(ast::BinaryOp::add, wide, complete_grains, one), grain, zero};
      }
      const auto request = control.requested_tasks ? int_constant(wide, control.requested_tasks)
          : pure(ir::Op::iconv, wide, {*call_fn(control.threads, integer, {})});
      const auto tasks = pure(ir::Op::select, wide, {openmp_less(range.count, request), range.count, request});
      const auto balanced_length = arith(ast::BinaryOp::div, wide, range.count, tasks);
      const auto extra_tasks = arith(ast::BinaryOp::rem, wide, range.count, tasks);
      return std::tuple{tasks, balanced_length, extra_tasks};
    }();
    const auto limit = grainsize != 0 ? std::optional(arith(ast::BinaryOp::add, wide, range.first, range.count))
                                       : std::nullopt;
    const auto head = new_block({wide, wide});
    const auto body = new_block();
    const auto exit = new_block();
    br(head, {zero, range.first});
    enter(head);
    const auto task_index = b_.param(head, 1);
    const auto begin = b_.param(head, 2);
    cond_br(openmp_less(task_index, count), edge(body), edge(exit));
    enter(body);
    auto chunk_length = length;
    if (!limit) {
      const auto extra = pure(ir::Op::iconv, wide, {openmp_less(task_index, remainder)});
      chunk_length = arith(ast::BinaryOp::add, wide, length, extra);
    }
    auto end = arith(ast::BinaryOp::add, wide, begin, chunk_length);
    if (limit) end = pure(ir::Op::select, wide, {openmp_less(end, *limit), end, *limit});
    store(openmp_task_slot(environment, 0, wide), begin);
    store(openmp_task_slot(environment, 1, wide), end);
    call_fn(submit, integer, arguments, ImplicitObject::none, true);
    br(head, {arith(ast::BinaryOp::add, wide, task_index, one), end});
    enter(exit);
  }

  OpenMpInterval openmp_static_interval(ValueId groups, ValueId rank, ValueId threads) {
    const auto wide = facts_.ptrdiff_type();
    const auto quotient = arith(ast::BinaryOp::div, wide, groups, threads);
    const auto remainder = arith(ast::BinaryOp::rem, wide, groups, threads);
    const auto extra = openmp_less(rank, remainder);
    const auto tail = pure(ir::Op::select, wide, {extra, rank, remainder});
    const auto begin = arith(ast::BinaryOp::add, wide, arith(ast::BinaryOp::mul, wide, rank, quotient), tail);
    const auto length = arith(ast::BinaryOp::add, wide, quotient, pure(ir::Op::iconv, wide, {extra}));
    return {begin, arith(ast::BinaryOp::add, wide, begin, length)};
  }

  void openmp_partition(At body, Place index, OpenMpRange range, ValueId rank, ValueId threads,
                        const ast::OpenMpLoop& loop) {
    const auto wide = facts_.ptrdiff_type();
    const auto groups = openmp_group_count(range.count, loop);
    rank = pure(ir::Op::iconv, wide, {rank});
    threads = pure(ir::Op::iconv, wide, {threads});
    if (loop.chunk != 0) {
      openmp_cyclic_chunks(groups, rank, threads, loop.chunk, [&](OpenMpInterval interval) {
        openmp_iteration_groups(body, index, interval.begin, interval.end, range, loop);
      });
      return;
    }
    const auto interval = openmp_static_interval(groups, rank, threads);
    openmp_iteration_groups(body, index, interval.begin, interval.end, range, loop);
  }

  void openmp_dynamic_partition(At body, Place index, OpenMpRange range, const ast::OpenMpLoop& loop, Place cursor) {
    const auto wide = cursor.type;
    const auto groups = openmp_group_count(range.count, loop);
    const auto chunk = int_constant(wide, loop.chunk);
    const auto next = new_block(), run = new_block(), done = new_block();
    br(next);
    enter(next);
    // Each worker issues at most one ticket past the end. The iteration count, chunk,
    // and team size are bounded by the supported integer loop and thread counts.
    const ir::Ty result[] = {vty(wide)};
    const ValueId arguments[] = {cursor.ptr, chunk};
    const std::uint64_t update[] = {word(wide), std::to_underlying(ir::Rmw::add),
                                   std::to_underlying(ir::MemOrder::relaxed)};
    const auto ticket = stateful(ir::Op::atomic__rmw, result, arguments, update, access_flags(wide));
    const auto begin = b_.result(ticket, 1);
    cond_br(openmp_less(begin, groups), edge(run), edge(done));
    enter(run);
    const auto past_chunk = arith(ast::BinaryOp::add, wide, begin, chunk);
    const auto end = pure(ir::Op::select, wide, {openmp_less(groups, past_chunk), groups, past_chunk});
    openmp_iteration_groups(body, index, begin, end, range, loop);
    br(next);
    enter(done);
  }

  void openmp_unroll(At a) {
    const auto unroll = get<ast::OpenMpUnroll>(a);
    const auto control = child(a, unroll.loop);
    const auto loop = get<ast::OpenMpLoop>(control);
    const auto bounds = child(control, loop.bounds);
    const auto endpoints = get<ast::OpenMpLoopBounds>(bounds);
    const auto body = child(a, unroll.body);
    const auto wide = facts_.ptrdiff_type();
    push_scope();
    const auto initial = full_expression([&] { return rvalue(child(bounds, endpoints.initial)); });
    const auto previous = slots_[loop.induction];
    const auto index = openmp_scalar_slot(loop.induction, facts_.int_type());
    if (unroll.full) {
      if (unroll.full_count != 0) {
        const auto first = pure(ir::Op::iconv, wide, {initial});
        const auto exit = new_block();
        for (std::uint32_t i = 0; i < unroll.full_count; ++i) {
          const auto next = i + 1 == unroll.full_count ? exit : new_block();
          openmp_iteration(body, index, int_constant(wide, i), first, next, exit);
          enter(next);
        }
      }
    } else {
      const auto bound = full_expression([&] { return rvalue(child(bounds, endpoints.bound)); });
      const auto range = openmp_range(initial, bound, loop, endpoints.step);
      openmp_iteration_groups(body, index, int_constant(wide, 0), openmp_group_count(range.count, loop), range, loop);
    }
    slots_[loop.induction] = previous;
    pop_scope();
  }

  ValueId openmp_lastprivate_selected(ValueId count, ValueId rank, ValueId threads, std::uint32_t chunk,
                                      ast::OpenMpLastprivateIndex mode) {
    const auto wide = facts_.ptrdiff_type();
    rank = pure(ir::Op::iconv, wide, {rank});
    threads = pure(ir::Op::iconv, wide, {threads});
    const auto zero = int_constant(wide, 0);
    const auto one = int_constant(wide, 1);
    ValueId owner;
    if (chunk != 0) {
      const auto last_iteration = arith(ast::BinaryOp::sub, wide, count, one);
      const auto last_chunk = arith(ast::BinaryOp::div, wide, last_iteration, int_constant(wide, chunk));
      owner = arith(ast::BinaryOp::rem, wide, last_chunk, threads);
    } else {
      const auto participating = pure(ir::Op::select, wide, {openmp_less(count, threads), count, threads});
      owner = arith(ast::BinaryOp::sub, wide, participating, one);
    }
    const auto empty_owner = mode == ast::OpenMpLastprivateIndex::including_empty
                                 ? zero : int_constant(wide, -1);
    owner = pure(ir::Op::select, wide, {openmp_less(zero, count), owner, empty_owner});
    return pure(ir::Op::icmp, facts_.bool_type(), {rank, owner}, {std::to_underlying(ir::Pred::eq)});
  }

  void openmp_store_final_index(Place original, OpenMpRange range) {
    const auto final = openmp_induction(range.first, range.count, range.step, range.runtime_stride);
    store(original, pure(ir::Op::iconv, facts_.int_type(), {final}));
  }

  void openmp_publish_lastprivate_index(Place original, OpenMpRange range, ValueId rank, ValueId threads,
                                        const ast::OpenMpLoop& loop) {
    const auto selected = openmp_lastprivate_selected(range.count, rank, threads, loop.chunk, loop.lastprivate_index);
    const auto copy = new_block(), join = new_block();
    cond_br(selected, edge(copy), edge(join));
    enter(copy);
    openmp_store_final_index(original, range);
    br(join);
    enter(join);
  }

  ValueId openmp_collapsed_count(ValueId outer, ValueId inner) {
    const auto wide = facts_.ptrdiff_type();
    const auto zero = int_constant(wide, 0);
    const auto one = int_constant(wide, 1);
    const auto divisor = pure(ir::Op::select, wide, {openmp_less(zero, outer), outer, one});
    const auto limit = arith(ast::BinaryOp::div, wide, int_constant(wide, std::numeric_limits<std::int64_t>::max()),
                             divisor);
    const auto overflow = new_block(), valid = new_block();
    cond_br(openmp_less(limit, inner), edge(overflow), edge(valid));
    enter(overflow);
    emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::explicit_trap));
    live_ = false;
    enter(valid);
    return arith(ast::BinaryOp::mul, wide, outer, inner);
  }

  void openmp_collapsed_iteration(At statement, ValueId iteration, OpenMpRange outer, OpenMpRange inner,
                                  Place outer_index, Place inner_index, ir::BlockId next, ir::BlockId exit) {
    const auto wide = facts_.ptrdiff_type();
    const auto integer = facts_.int_type();
    const auto row = arith(ast::BinaryOp::div, wide, iteration, inner.count);
    const auto column = arith(ast::BinaryOp::rem, wide, iteration, inner.count);
    const auto outer_value = openmp_induction(outer.first, row, outer.step);
    const auto inner_value = openmp_induction(inner.first, column, inner.step);
    store(outer_index, pure(ir::Op::iconv, integer, {outer_value}));
    store(inner_index, pure(ir::Op::iconv, integer, {inner_value}));
    openmp_iteration_body(statement, next, exit);
  }

  void openmp_collapsed_iterations(At statement, OpenMpInterval interval, OpenMpRange outer, OpenMpRange inner,
                                   Place outer_index, Place inner_index) {
    const auto wide = facts_.ptrdiff_type();
    const auto head = new_block({wide}), body = new_block(), next = new_block(), exit = new_block();
    br(head, {interval.begin});
    enter(head);
    const auto iteration = b_.param(head, 1);
    cond_br(openmp_less(iteration, interval.end), edge(body), edge(exit));
    enter(body);
    openmp_collapsed_iteration(statement, iteration, outer, inner, outer_index, inner_index, next, exit);
    enter(next);
    br(head, {arith(ast::BinaryOp::add, wide, iteration, int_constant(wide, 1))});
    enter(exit);
  }

  ValueId openmp_ceil_count(ValueId count, std::uint32_t size) {
    const auto wide = facts_.ptrdiff_type();
    const auto rounded = arith(ast::BinaryOp::add, wide, count, int_constant(wide, size - 1));
    return arith(ast::BinaryOp::div, wide, rounded, int_constant(wide, size));
  }

  void openmp_tile_axis(OpenMpRange axis, std::uint32_t size, OpenMpInterval tiles,
                        std::function_ref<void(OpenMpRange)> body) {
    const auto wide = facts_.ptrdiff_type();
    const auto step = int_constant(wide, size);
    const auto head = new_block({wide}), visit = new_block(), exit = new_block();
    br(head, {tiles.begin});
    enter(head);
    const auto tile = b_.param(head, 1);
    cond_br(openmp_less(tile, tiles.end), edge(visit), edge(exit));
    enter(visit);
    const auto offset = arith(ast::BinaryOp::mul, wide, tile, step);
    const auto next = arith(ast::BinaryOp::add, wide, offset, step);
    const auto end = pure(ir::Op::select, wide, {openmp_less(axis.count, next), axis.count, next});
    const auto first = openmp_induction(axis.first, offset, axis.step);
    const auto count = arith(ast::BinaryOp::sub, wide, end, offset);
    body({first, count, axis.step});
    br(head, {arith(ast::BinaryOp::add, wide, tile, int_constant(wide, 1))});
    enter(exit);
  }

  void openmp_tile(At a, const ast::OpenMpWorkshare* workshare = nullptr) {
    const auto tile = get<ast::OpenMpTile>(a);
    const auto controls = child(a, tile.loops);
    const auto loops = get<ast::OpenMpCollapsedLoop>(controls);
    const auto outer = child(controls, loops.outer);
    const auto inner = child(controls, loops.inner);
    const auto outer_loop = get<ast::OpenMpLoop>(outer);
    const auto outer_local = outer_loop.induction;
    const auto inner_local = get<ast::OpenMpLoop>(inner).induction;
    const auto integer = facts_.int_type();
    push_scope();
    const auto outer_range = openmp_range(outer);
    const auto inner_range = openmp_range(inner);
    const auto original_outer = slots_[outer_local], original_inner = slots_[inner_local];
    const auto outer_index = openmp_scalar_slot(outer_local, integer);
    const auto inner_index = openmp_scalar_slot(inner_local, integer);
    const auto wide = facts_.ptrdiff_type();
    const auto zero = int_constant(wide, 0);
    const auto sizes = in_.seqs.elements(tile.sizes);
    struct TileAxes {
      OpenMpRange rows;
      OpenMpRange columns;
    };
    std::vector<TileAxes> inputs(sizes.size());
    TileAxes grid{outer_range, inner_range};
    // Each successive transform takes the grid produced by the transform below it.
    for (std::size_t level = sizes.size(); level > 0;) {
      --level;
      inputs[level] = grid;
      grid = {{zero, openmp_ceil_count(grid.rows.count, sizes[level].rows)},
              {zero, openmp_ceil_count(grid.columns.count, sizes[level].columns)}};
    }
    const auto row_tiles = grid.rows.count;
    const OpenMpInterval column_tiles{zero, grid.columns.count};
    const auto to_interval = [&](OpenMpRange axis) {
      return OpenMpInterval{axis.first, arith(ast::BinaryOp::add, wide, axis.first, axis.count)};
    };
    const auto emit_tile = [&](this auto&& self, std::size_t level, OpenMpInterval rows, OpenMpInterval columns) -> void {
      const auto& input = inputs[level];
      const auto size = sizes[level];
      openmp_tile_axis(input.rows, size.rows, rows, [&](OpenMpRange row_range) {
        openmp_tile_axis(input.columns, size.columns, columns, [&](OpenMpRange column_range) {
          if (level + 1 < sizes.size()) {
            self(level + 1, to_interval(row_range), to_interval(column_range));
            return;
          }
          const auto count = openmp_collapsed_count(row_range.count, column_range.count);
          openmp_collapsed_iterations(child(a, tile.body), {zero, count},
                                       row_range, column_range, outer_index, inner_index);
        });
      });
    };
    const auto visit_tiles = [&](OpenMpInterval interval) { emit_tile(0, interval, column_tiles); };
    if (workshare) {
      const auto rank = pure(ir::Op::iconv, wide, {*call_fn(workshare->rank, integer, {})});
      const auto threads = pure(ir::Op::iconv, wide, {*call_fn(workshare->threads, integer, {})});
      if (outer_loop.chunk) openmp_cyclic_chunks(row_tiles, rank, threads, outer_loop.chunk, visit_tiles);
      else visit_tiles(openmp_static_interval(row_tiles, rank, threads));
    } else {
      visit_tiles({zero, row_tiles});
    }
    slots_[outer_local] = original_outer;
    slots_[inner_local] = original_inner;
    pop_scope();
  }

  void openmp_stripe_axis(OpenMpRange axis, std::uint32_t size, std::function_ref<void(OpenMpRange)> visit) {
    const auto wide = facts_.ptrdiff_type();
    const auto zero = int_constant(wide, 0);
    const auto width = int_constant(wide, size);
    const auto active = pure(ir::Op::select, wide, {openmp_less(axis.count, width), axis.count, width});
    const auto head = new_block({wide}), body = new_block(), exit = new_block();
    br(head, {zero});
    enter(head);
    const auto offset = b_.param(head, 1);
    cond_br(openmp_less(offset, active), edge(body), edge(exit));
    enter(body);
    const auto remaining = arith(ast::BinaryOp::sub, wide, axis.count, offset);
    const auto first = openmp_induction(axis.first, offset, axis.step);
    visit({first, openmp_ceil_count(remaining, size), axis.step * size});
    br(head, {arith(ast::BinaryOp::add, wide, offset, int_constant(wide, 1))});
    enter(exit);
  }

  void openmp_stripe(At a) {
    const auto stripe = get<ast::OpenMpStripe>(a);
    const auto controls = child(a, stripe.loops);
    const auto statement = child(a, stripe.body);
    const auto integer = facts_.int_type();
    const auto zero = int_constant(facts_.ptrdiff_type(), 0);
    push_scope();
    if (stripe.sizes.columns == 0) {
      const auto axis = openmp_range(controls);
      const auto local = get<ast::OpenMpLoop>(controls).induction;
      const auto original = slots_[local];
      const auto index = openmp_scalar_slot(local, integer);
      openmp_stripe_axis(axis, stripe.sizes.rows, [&](OpenMpRange group) {
        openmp_iterations(statement, index, zero, group.count, group.first, group.step);
      });
      slots_[local] = original;
    } else {
      const auto loops = get<ast::OpenMpCollapsedLoop>(controls);
      const auto outer = child(controls, loops.outer), inner = child(controls, loops.inner);
      const auto outer_range = openmp_range(outer), inner_range = openmp_range(inner);
      const auto outer_local = get<ast::OpenMpLoop>(outer).induction;
      const auto inner_local = get<ast::OpenMpLoop>(inner).induction;
      const auto original_outer = slots_[outer_local], original_inner = slots_[inner_local];
      const auto outer_index = openmp_scalar_slot(outer_local, integer);
      const auto inner_index = openmp_scalar_slot(inner_local, integer);
      openmp_stripe_axis(outer_range, stripe.sizes.rows, [&](OpenMpRange rows) {
        openmp_stripe_axis(inner_range, stripe.sizes.columns, [&](OpenMpRange columns) {
          const auto count = openmp_collapsed_count(rows.count, columns.count);
          openmp_collapsed_iterations(statement, {zero, count}, rows, columns, outer_index, inner_index);
        });
      });
      slots_[outer_local] = original_outer;
      slots_[inner_local] = original_inner;
    }
    pop_scope();
  }

  void openmp_fuse(At a) {
    const auto fuse = get<ast::OpenMpFuse>(a);
    const auto wide = facts_.ptrdiff_type();
    const auto integer = facts_.int_type();
    const auto zero = int_constant(wide, 0);
    push_scope();
    for (const auto loop : ast_.children(fuse.before)) stmt(child(a, loop));
    if (!live_) {
      pop_scope();
      return;
    }
    struct FusedLoop {
      At body;
      OpenMpRange range;
      std::uint32_t local;
      std::optional<Place> original;
      Place index;
    };
    std::vector<FusedLoop> loops;
    auto count = zero;
    for (const auto edge : ast_.children(fuse.loops)) {
      const auto loop = child(a, edge);
      const auto entry = get<ast::OpenMpFuseLoop>(loop);
      const auto control = child(loop, entry.control);
      const auto range = openmp_range(control);
      const auto local = get<ast::OpenMpLoop>(control).induction;
      const auto original = entry.predeclared ? slots_[local] : std::nullopt;
      if (entry.predeclared && !original) unsupported(a, "an OpenMP fused index without original storage");
      Place index;
      if (fuse.update_external_index && original) {
        index = *original;
        store(index, pure(ir::Op::iconv, integer, {range.first}));
      } else {
        index = begin_object(integer, ir::Init::indeterminate);
        start_lifetime(index);
      }
      loops.push_back({child(loop, entry.body), range, local, original, index});
      count = pure(ir::Op::select, wide, {openmp_less(count, range.count), range.count, count});
    }
    const auto head = new_block({wide}), body = new_block(), exit = new_block();
    br(head, {zero});
    enter(head);
    const auto index = b_.param(head, 1);
    cond_br(openmp_less(index, count), edge(body), edge(exit));
    enter(body);
    for (const auto& loop : loops) {
      const auto visit = new_block(), next = new_block();
      cond_br(openmp_less(index, loop.range.count), edge(visit), edge(next));
      enter(visit);
      const auto enclosing = slots_[loop.local];
      slots_[loop.local] = loop.index;
      openmp_iteration(loop.body, loop.index, index, loop.range.first, next, exit, loop.range.step);
      slots_[loop.local] = enclosing;
      enter(next);
    }
    br(head, {arith(ast::BinaryOp::add, wide, index, int_constant(wide, 1))});
    enter(exit);
    if (!fuse.update_external_index)
      for (const auto& loop : loops)
        if (loop.original) openmp_store_final_index(*loop.original, loop.range);
    for (const auto loop : ast_.children(fuse.after)) stmt(child(a, loop));
    pop_scope();
  }

  void openmp_flatten(At a) {
    const auto flatten = get<ast::OpenMpFlatten>(a);
    const auto controls = child(a, flatten.loops);
    const auto loops = get<ast::OpenMpCollapsedLoop>(controls);
    const auto outer = child(controls, loops.outer), inner = child(controls, loops.inner);
    const auto statement = child(a, flatten.body);
    const auto wide = facts_.ptrdiff_type();
    const auto integer = facts_.int_type();
    const auto zero = int_constant(wide, 0);
    push_scope();
    const auto outer_range = openmp_range(outer), inner_range = openmp_range(inner);
    const auto outer_local = get<ast::OpenMpLoop>(outer).induction;
    const auto inner_local = get<ast::OpenMpLoop>(inner).induction;
    const auto original_outer = slots_[outer_local], original_inner = slots_[inner_local];
    const auto outer_index = openmp_scalar_slot(outer_local, integer);
    const auto inner_index = openmp_scalar_slot(inner_local, integer);
    const auto count = openmp_collapsed_count(outer_range.count, inner_range.count);
    if (flatten.unroll_factor == 1) {
      openmp_collapsed_iterations(statement, {zero, count}, outer_range, inner_range, outer_index, inner_index);
    } else {
      const auto head = new_block({wide}), exit = new_block();
      br(head, {zero});
      enter(head);
      const auto group = b_.param(head, 1);
      for (std::uint32_t lane = 0; lane < flatten.unroll_factor; ++lane) {
        const auto iteration = lane == 0 ? group : arith(ast::BinaryOp::add, wide, group, int_constant(wide, lane));
        const auto run = new_block(), next = new_block();
        cond_br(openmp_less(iteration, count), edge(run), edge(exit));
        enter(run);
        openmp_collapsed_iteration(statement, iteration, outer_range, inner_range, outer_index, inner_index, next, exit);
        enter(next);
      }
      br(head, {arith(ast::BinaryOp::add, wide, group, int_constant(wide, flatten.unroll_factor))});
      enter(exit);
    }
    slots_[outer_local] = original_outer;
    slots_[inner_local] = original_inner;
    pop_scope();
  }

  void openmp_collapsed_copyout(ValueId selected, std::optional<Place> outer, OpenMpRange outer_range,
                                std::optional<Place> inner, OpenMpRange inner_range) {
    const auto copy = new_block(), join = new_block();
    cond_br(selected, edge(copy), edge(join));
    enter(copy);
    if (outer) openmp_store_final_index(*outer, outer_range);
    if (inner) {
      // An empty outer loop never initializes the inner index in sequential execution.
      const auto inner_copy = new_block();
      cond_br(openmp_less(int_constant(facts_.ptrdiff_type(), 0), outer_range.count), edge(inner_copy), edge(join));
      enter(inner_copy);
      openmp_store_final_index(*inner, inner_range);
    }
    br(join);
    enter(join);
  }

  void openmp_collapsed_workshare(At a, const ast::OpenMpWorkshare& directive, At control) {
    const auto loops = get<ast::OpenMpCollapsedLoop>(control);
    const auto outer_control = child(control, loops.outer);
    const auto inner_control = child(control, loops.inner);
    const auto outer_loop = get<ast::OpenMpLoop>(outer_control);
    const auto inner_loop = get<ast::OpenMpLoop>(inner_control);
    const auto integer = facts_.int_type();
    const auto wide = facts_.ptrdiff_type();
    push_scope();
    const auto outer_range = openmp_range(outer_control);
    const auto inner_range = openmp_range(inner_control);
    const auto count = openmp_collapsed_count(outer_range.count, inner_range.count);
    const auto rank = *call_fn(directive.rank, integer, {});
    const auto threads = *call_fn(directive.threads, integer, {});
    const auto outer_original = slots_[outer_loop.induction], inner_original = slots_[inner_loop.induction];
    const auto outer_index = openmp_scalar_slot(outer_loop.induction, integer);
    const auto inner_index = openmp_scalar_slot(inner_loop.induction, integer);
    const auto private_locals = in_.seqs.elements(directive.private_locals);
    std::vector<std::optional<Place>> enclosing;
    enclosing.reserve(private_locals.size());
    for (const auto local : private_locals) enclosing.push_back(slots_[local]);
    openmp_bind_private(directive.private_locals);
    const auto interval = openmp_static_interval(count, pure(ir::Op::iconv, wide, {rank}),
                                                  pure(ir::Op::iconv, wide, {threads}));
    openmp_collapsed_iterations(child(a, directive.body), interval, outer_range, inner_range, outer_index, inner_index);
    const bool copy_outer = outer_loop.lastprivate_index != ast::OpenMpLastprivateIndex::none;
    const bool copy_inner = inner_loop.lastprivate_index != ast::OpenMpLastprivateIndex::none;
    if (copy_outer || copy_inner) {
      if ((copy_outer && !outer_original) || (copy_inner && !inner_original))
        unsupported(a, "an OpenMP lastprivate index without original storage");
      const auto mode = copy_outer ? outer_loop.lastprivate_index : inner_loop.lastprivate_index;
      const auto selected = openmp_lastprivate_selected(count, rank, threads, 0, mode);
      openmp_collapsed_copyout(selected, copy_outer ? outer_original : std::nullopt, outer_range,
                              copy_inner ? inner_original : std::nullopt, inner_range);
    }
    for (std::size_t i = 0; i < private_locals.size(); ++i) slots_[private_locals[i]] = enclosing[i];
    slots_[outer_loop.induction] = outer_original;
    slots_[inner_loop.induction] = inner_original;
    pop_scope();
    call_fn(directive.completion, integer, {}, ImplicitObject::none, true);
  }

  void openmp_scope(At a) {
    const auto scope = get<ast::OpenMpScope>(a);
    const auto reductions = in_.seqs.elements(scope.reductions);
    struct Binding {
      Place original;
      Place partial;
    };
    std::vector<Binding> bindings;
    bindings.reserve(reductions.size());
    const auto enclosing_globals = openmp_reduction_globals_.size();
    push_scope();
    for (const auto& reduction : reductions) {
      const auto original = openmp_reduction_original(a, reduction.item, reduction.type);
      const auto partial = begin_object(reduction.type, ir::Init::zero);
      start_lifetime(partial);
      bindings.push_back({original, partial});
    }
    for (std::size_t i = 0; i < reductions.size(); ++i) {
      const auto item = reductions[i].item;
      if (item.global == ast::EntityId::none) slots_[item.local] = bindings[i].partial;
      else openmp_reduction_globals_.emplace_back(item.global, bindings[i].partial);
    }

    substmt(child(a, scope.body));
    for (std::size_t i = 0; i < reductions.size(); ++i) {
      const auto& reduction = reductions[i];
      const auto& [original, partial] = bindings[i];
      if (live_) {
        const ValueId args[] = {original.ptr, load(partial)};
        call_fn(reduction.combine, facts_.int_type(), args, ImplicitObject::none, true);
      }
      if (reduction.item.global == ast::EntityId::none) slots_[reduction.item.local] = original;
    }
    openmp_reduction_globals_.resize(enclosing_globals);
    pop_scope();
    if (live_ && scope.completion != ast::EntityId::none)
      call_fn(scope.completion, facts_.int_type(), {}, ImplicitObject::none, true);
  }

  void openmp_workshare(At a) {
    const auto directive = get<ast::OpenMpWorkshare>(a);
    const At control = child(a, directive.loop);
    if (is<ast::OpenMpTile>(control)) {
      openmp_tile(control, &directive);
      if (directive.completion != ast::EntityId::none)
        call_fn(directive.completion, facts_.int_type(), {}, ImplicitObject::none, true);
      return;
    }
    if (is<ast::OpenMpCollapsedLoop>(control)) {
      openmp_collapsed_workshare(a, directive, control);
      return;
    }
    const auto loop = get<ast::OpenMpLoop>(control);
    const auto integer = facts_.int_type();
    push_scope();
    const auto range = openmp_range(control);
    const auto rank = directive.rank == ast::EntityId::none ? int_constant(integer, 0)
                                                            : *call_fn(directive.rank, integer, {});
    const auto threads = directive.threads == ast::EntityId::none ? int_constant(integer, 1)
                                                                  : *call_fn(directive.threads, integer, {});
    const auto index = begin_object(integer, ir::Init::indeterminate);
    start_lifetime(index);
    const auto enclosing_index = slots_[loop.induction];
    slots_[loop.induction] = index;
    const auto private_locals = in_.seqs.elements(directive.private_locals);
    std::vector<std::optional<Place>> enclosing;
    enclosing.reserve(private_locals.size());
    for (const auto local : private_locals) enclosing.push_back(slots_[local]);
    openmp_bind_private(directive.private_locals);

    std::optional<Place> original, accumulator;
    if (loop.has_reduction()) {
      original = slots_[loop.reduction];
      if (!original) unsupported(a, "an OpenMP reduction without original storage");
      accumulator = openmp_scalar_slot(loop.reduction, original->type, loop.reduction_identity);
    }
    openmp_partition(child(a, directive.body), index, range, rank, threads, loop);

    if (loop.lastprivate_index != ast::OpenMpLastprivateIndex::none) {
      if (!enclosing_index) unsupported(a, "an OpenMP lastprivate index without original storage");
      openmp_publish_lastprivate_index(*enclosing_index, range, rank, threads, loop);
    }

    std::optional<ValueId> partial;
    if (accumulator) {
      partial = load(*accumulator);
      slots_[loop.reduction] = original;
    }
    for (std::size_t i = 0; i < private_locals.size(); ++i) slots_[private_locals[i]] = enclosing[i];
    slots_[loop.induction] = enclosing_index;
    pop_scope();
    if (partial) {
      std::array<ValueId, 3> args{original->ptr, *partial};
      const bool logical = loop.logical_reduction != ast::OpenMpLogicalReduction::none;
      if (logical) {
        const auto zero = int_constant(facts_.ptrdiff_type(), 0);
        args[2] = loop.logical_reduction == ast::OpenMpLogicalReduction::preserve_empty
            ? openmp_less(zero, range.count) : int_constant(facts_.bool_type(), 1);
      }
      call_fn(directive.completion, integer, std::span(args).first(logical ? 3 : 2), ImplicitObject::none, true);
    } else if (directive.completion != ast::EntityId::none) {
      call_fn(directive.completion, integer, {}, ImplicitObject::none, true);
    }
  }

  void openmp_rank_body(At statement, ValueId rank, ValueId owner) {
    const auto selected = pure(ir::Op::icmp, facts_.bool_type(), {rank, owner},
                               {std::to_underlying(ir::Pred::eq)});
    const auto body = new_block(), join = new_block();
    cond_br(selected, edge(body), edge(join));
    enter(body);
    substmt(statement);
    if (live_) br(join);
    enter(join);
  }

  void openmp_selected_thread(At statement, ast::EntityId rank_query, int filter) {
    const auto integer = facts_.int_type();
    const auto rank = *call_fn(rank_query, integer, {});
    openmp_rank_body(statement, rank, int_constant(integer, filter));
  }

  void openmp_single(At a) {
    const auto single = get<ast::OpenMpSingle>(a);
    const auto integer = facts_.int_type();
    const auto rank = *call_fn(single.rank, integer, {});
    const auto first = int_constant(integer, 0);
    openmp_rank_body(child(a, single.body), rank, first);
    if (single.publish != ast::EntityId::none) {
      push_scope();
      const auto locals = in_.seqs.elements(single.copyprivate_locals);
      const auto opaque = facts_.void_pointer_type();
      const ValueId sources[] = {openmp_environment(a, locals)};
      const auto published = *call_fn(single.publish, opaque, sources);
      const auto recipient = pure(ir::Op::icmp, facts_.bool_type(), {rank, first}, {std::to_underlying(ir::Pred::ne)});
      const auto copy = new_block(), done = new_block();
      cond_br(recipient, edge(copy), edge(done));
      enter(copy);
      const Place environment{openmp_pointer(published, opaque), opaque};
      for (std::uint32_t i = 0; i < locals.size(); ++i) {
        const auto destination = *slots_[locals[i]];
        store(destination, load(openmp_capture(environment, i, destination.type)));
      }
      br(done);
      enter(done);
      // The selected thread's private values stay live until all recipients finish reading them.
      call_fn(single.barrier, integer, {}, ImplicitObject::none, true);
      pop_scope();
    } else if (single.barrier != ast::EntityId::none) {
      call_fn(single.barrier, integer, {}, ImplicitObject::none, true);
    }
  }

  void openmp_sections(At a) {
    const auto sections = get<ast::OpenMpSections>(a);
    const auto sequences = ast_.children(sections.sequences);
    const auto integer = facts_.int_type();
    push_scope();
    const auto private_locals = in_.seqs.elements(sections.private_locals);
    const auto firstprivate_locals = in_.seqs.elements(sections.firstprivate_locals);
    std::vector<std::pair<std::uint32_t, std::optional<Place>>> enclosing;
    enclosing.reserve(private_locals.size() + firstprivate_locals.size());
    for (const auto local : private_locals) enclosing.emplace_back(local, slots_[local]);
    openmp_bind_private(sections.private_locals);
    for (const auto local : firstprivate_locals) {
      const auto original = slots_[local];
      if (!original) unsupported(a, "an OpenMP sections firstprivate item without original storage");
      enclosing.emplace_back(local, original);
      const auto object = begin_object(original->type, ir::Init::indeterminate);
      store(object, load(*original));
      start_lifetime(object);
      slots_[local] = object;
    }
    if (!sequences.empty()) {
      const auto rank = *call_fn(sections.rank, integer, {});
      const auto threads = *call_fn(sections.threads, integer, {});
      const auto zero = int_constant(integer, 0);
      const auto one = int_constant(integer, 1);
      ValueId owner = zero;
      for (const auto sequence : sequences) {
        openmp_rank_body(child(a, sequence), rank, owner);
        const auto next = pure(ir::Op::add, integer, {owner, one});
        const auto wrap = pure(ir::Op::icmp, facts_.bool_type(), {next, threads},
                               {std::to_underlying(ir::Pred::eq)});
        owner = pure(ir::Op::select, integer, {wrap, zero, next});
      }
    }
    if (sections.barrier != ast::EntityId::none)
      call_fn(sections.barrier, integer, {}, ImplicitObject::none, true);
    for (const auto& [local, original] : enclosing) slots_[local] = original;
    pop_scope();
  }

  void openmp_ordered(At a) {
    const auto ordered = get<ast::OpenMpOrdered>(a);
    const auto integer = facts_.int_type();
    call_fn(ordered.enter, integer, {}, ImplicitObject::none, true);
    substmt(child(a, ordered.body));
    if (live_) call_fn(ordered.leave, integer, {}, ImplicitObject::none, true);
  }

  void openmp_critical(At a) {
    const auto critical = get<ast::OpenMpCritical>(a);
    const ValueId name[] = {rvalue(child(a, critical.argument))};
    const auto handle = *call_fn(critical.enter, facts_.void_pointer_type(), name);
    substmt(child(a, critical.body));
    if (!live_) return;
    const ValueId argument[] = {handle};
    call_fn(critical.leave, facts_.int_type(), argument, ImplicitObject::none, true);
  }

  void openmp_taskgroup(At a) {
    const auto group = get<ast::OpenMpTaskgroup>(a);
    const auto opaque = facts_.void_pointer_type();
    const auto handle = [&] {
      if (group.reduction.local == ast::OpenMpLoop::no_reduction && group.reduction.global == ast::EntityId::none)
        return *call_fn(group.enter, opaque, {});
      const auto original = openmp_reduction_original(a, group.reduction, facts_.int_type());
      const ValueId argument[] = {original.ptr};
      return *call_fn(group.enter, opaque, argument);
    }();
    substmt(child(a, group.body));
    if (live_) {
      const ValueId argument[] = {handle};
      call_fn(group.leave, facts_.int_type(), argument, ImplicitObject::none, true);
    }
  }

  void openmp_bind_private(ast::SeqId<std::uint32_t> locals) {
    for (const auto local : in_.seqs.elements(locals)) {
      const auto type = in_.seqs.at(fn_.body.locals, local).type;
      const auto object = begin_object(type, ir::Init::indeterminate);
      start_lifetime(object);
      slots_[local] = object;
    }
  }

  Place openmp_scalar_slot(std::uint32_t local, ast::QualType type, std::int32_t initial = 0) {
    const auto place = begin_object(type, ir::Init::indeterminate);
    store(place, int_constant(type, initial));
    start_lifetime(place);
    slots_[local] = place;
    return place;
  }

  void openmp_copy_taskloop_lastprivate(Place environment, std::uint32_t offset,
                                       std::span<const std::uint32_t> locals,
                                       std::uint32_t induction, ValueId end) {
    const auto wide = facts_.ptrdiff_type();
    const auto last_end = load(openmp_task_slot(environment, 2, wide));
    const auto is_last = pure(ir::Op::icmp, facts_.bool_type(), {end, last_end}, {std::to_underlying(ir::Pred::eq)});
    const auto copy = new_block(), done = new_block();
    cond_br(is_last, edge(copy), edge(done));
    enter(copy);
    for (const auto local : locals) {
      const auto private_value = *slots_[local];
      const auto value = local == induction ? pure(ir::Op::iconv, private_value.type, {end}) : load(private_value);
      store(openmp_capture(environment, offset++, private_value.type), value);
    }
    br(done);
    enter(done);
  }

  void openmp_worker(At a, std::uint32_t first) {
    const At region = child(a, get<ast::OpenMpWorker>(a).region);
    const auto opaque = facts_.void_pointer_type();
    const auto integer = facts_.int_type();
    const Place environment{openmp_pointer(b_.param(block_, first), opaque), opaque};
    if (is<ast::OpenMpTeams>(region)) {
      const auto teams = get<ast::OpenMpTeams>(region);
      openmp_bind_shared(environment, teams.shared, 0);
      openmp_bind_private(teams.private_locals);
      substmt(child(region, teams.body));
      if (live_) ret_(int_constant(integer, 0));
      return;
    }
    if (is<ast::OpenMpTask>(region)) {
      const auto task = get<ast::OpenMpTask>(region);
      auto body = child(region, task.body);
      const auto reduction = is<ast::OpenMpTaskReductionBody>(body) ? std::optional(get<ast::OpenMpTaskReductionBody>(body))
                                                                     : std::nullopt;
      if (reduction) body = child(body, reduction->body);
      const auto taskloop = is<ast::OpenMpTaskloopBody>(body) ? std::optional(get<ast::OpenMpTaskloopBody>(body))
                                                            : std::nullopt;
      const auto lastprivate = taskloop ? in_.seqs.elements(taskloop->lastprivate_locals)
                                        : std::vector<std::uint32_t>{};
      const std::uint32_t prefix = taskloop ? 2u + !lastprivate.empty() : 0u;
      openmp_bind_shared(environment, task.shared, prefix);
      openmp_bind_private(task.private_locals);
      auto index = prefix + static_cast<std::uint32_t>(in_.seqs.elements(task.shared).size());
      for (const auto local : in_.seqs.elements(task.firstprivate_locals)) {
        const auto type = in_.seqs.at(fn_.body.locals, local).type;
        const auto object = begin_object(type, ir::Init::indeterminate);
        store(object, load(openmp_task_slot(environment, index++, type)));
        start_lifetime(object);
        slots_[local] = object;
      }
      std::optional<Place> partial, accumulator;
      if (reduction) {
        if (reduction->item.global != ast::EntityId::none) {
          partial = begin_object(integer, ir::Init::zero);
          start_lifetime(*partial);
          openmp_reduction_globals_.emplace_back(reduction->item.global, *partial);
        } else {
          partial = openmp_scalar_slot(reduction->item.local, integer);
        }
        accumulator = openmp_capture(environment, index + static_cast<std::uint32_t>(lastprivate.size()), integer);
        const ValueId arguments[] = {partial->ptr, accumulator->ptr};
        call_fn(reduction->bind, integer, arguments, ImplicitObject::none, true);
      }
      if (taskloop) {
        const auto controls = child(body, taskloop->control);
        const auto loop = get<ast::OpenMpLoop>(child(controls, get<ast::OpenMpTaskloopControl>(controls).loop));
        const auto wide = facts_.ptrdiff_type();
        const auto induction = openmp_scalar_slot(loop.induction, integer);
        const auto begin = load(openmp_task_slot(environment, 0, wide));
        const auto end = load(openmp_task_slot(environment, 1, wide));
        openmp_iterations(child(body, taskloop->body), induction, begin, end, int_constant(wide, 0));
        if (!lastprivate.empty()) openmp_copy_taskloop_lastprivate(environment, index, lastprivate, loop.induction, end);
      } else {
        if (is<ast::OpenMpTaskFinalBody>(body)) body = child(body, get<ast::OpenMpTaskFinalBody>(body).body);
        substmt(body);
      }
      if (live_ && partial) {
        const ValueId values[] = {accumulator->ptr, load(*partial)};
        const ir::Ty result[] = {vty(integer)};
        const std::uint64_t update[] = {word(integer), std::to_underlying(ir::Rmw::add),
                                        std::to_underlying(ir::MemOrder::relaxed)};
        stateful(ir::Op::atomic__rmw, result, values, update, access_flags(accumulator->type));
      }
      if (live_) ret_(int_constant(integer, 0));
      openmp_reduction_globals_.clear();
      return;
    }
    if (is<ast::OpenMpParallel>(region)) {
      const auto parallel = get<ast::OpenMpParallel>(region);
      openmp_bind_shared(environment, parallel.shared, 0);
      openmp_bind_private(parallel.private_locals);
      auto index = static_cast<std::uint32_t>(in_.seqs.elements(parallel.shared).size());
      for (const auto local : in_.seqs.elements(parallel.firstprivate_locals)) {
        const auto type = in_.seqs.at(fn_.body.locals, local).type;
        const auto object = begin_object(type, ir::Init::indeterminate);
        store(object, load(openmp_capture(environment, index++, type)));
        start_lifetime(object);
        slots_[local] = object;
      }
      auto body = child(region, parallel.body);
      if (is<ast::OpenMpParallelConditionBody>(body))
        body = child(body, get<ast::OpenMpParallelConditionBody>(body).body);
      substmt(body);
      if (live_) ret_(int_constant(integer, 0));
      return;
    }
    const auto directive = get<ast::OpenMpFor>(region);
    const auto control = child(region, directive.loop);
    const auto loop = get<ast::OpenMpLoop>(control);
    const auto endpoints = get<ast::OpenMpLoopBounds>(child(control, loop.bounds));
    const auto rank = b_.param(block_, first + 1);
    const auto threads = b_.param(block_, first + 2);
    const auto controls = openmp_capture(environment, 0, integer);
    const auto initial = load(controls);
    const auto bound = load(indexed_element(controls, int_constant(facts_.ptrdiff_type(), 1)));
    const auto stride = endpoints.stride.id == NodeId::none ? std::optional<ValueId>{}
        : std::optional(load(indexed_element(controls, int_constant(facts_.ptrdiff_type(), 2))));
    auto range = openmp_range(initial, bound, loop, endpoints.step, stride);
    auto body = child(region, directive.body);
    auto prefix = loop.dynamic ? 2u : 1u;
    if (is<ast::OpenMpOrderedLoop>(body)) {
      const auto ordered = get<ast::OpenMpOrderedLoop>(body);
      const auto state = openmp_capture(environment, prefix++, facts_.pointee(opaque)).ptr;
      range.ordered = OpenMpOrder{state, ordered.iteration, ordered.finish};
      body = child(body, ordered.body);
    }
    openmp_bind_shared(environment, directive.shared, prefix);
    openmp_bind_private(directive.private_locals);
    std::optional<Place> reduction;
    if (loop.has_reduction()) reduction = openmp_scalar_slot(loop.reduction, integer);
    const auto index = openmp_scalar_slot(loop.induction, integer);
    if (loop.dynamic) {
      const auto cursor = openmp_capture(environment, 1, facts_.ptrdiff_type());
      openmp_dynamic_partition(body, index, range, loop, cursor);
    } else {
      openmp_partition(body, index, range, rank, threads, loop);
    }
    ret_(reduction ? load(*reduction) : int_constant(integer, 0));
  }

  // `while`, `do` and `for` ([stmt.iter]): the condition block, the body, then for `for` the
  // increment block, which `continue` reaches. A variable the condition declares lives for one
  // iteration ([stmt.while]/2), through the increment ([stmt.for]/1): `break` and a false
  // condition end it, `continue` goes to the block that ends it.
  void loop(At a, ast::Child init, ast::Child cond, ast::Child incr, ast::Child body, bool body_first,
            std::optional<Place> entered = std::nullopt) {
    push_scope();  // a for-init-statement's scope ([stmt.for])
    if (init.id != NodeId::none) stmt(child(a, init));
    bool decl = cond.id != NodeId::none && is<ast::CondDecl>(child(a, cond));
    ir::BlockId head = new_block(), body_b = new_block(), exit = new_block();
    ir::BlockId next = incr.id != NodeId::none || decl ? new_block() : head;
    br(body_first ? body_b : head);
    enter(head);
    std::size_t outer = scopes_.size();
    if (decl) push_scope();
    if (cond.id != NodeId::none) {
      ValueId c = condition(child(a, cond));
      ir::BlockId out = decl ? new_block() : exit;
      cond_br(c, edge(body_b), edge(out));
      if (decl) {
        enter(out);
        exit_scopes(outer);
        br(exit);
      }
    } else {
      br(body_b);
    }
    enter(body_b);
    if (entered) store(*entered, int_constant(facts_.bool_type(), 1));
    loops_.push_back({next, exit, outer, scopes_.size()});
    substmt(child(a, body));
    loops_.pop_back();
    if (live_) br(next);
    if (next != head) {
      enter(next);
      if (incr.id != NodeId::none)
        full_expression([&] {
          discard(child(a, incr));
          return 0;
        });
      exit_scopes(outer);
      br(head);
    }
    if (decl) drop_scope();
    enter(exit);
    pop_scope();
  }

  void openmp_simd(At a) {
    const auto simd = get<ast::OpenMpSimd>(a);
    const auto statement = child(a, simd.loop);
    const auto control = get<ast::For>(statement);
    if (simd.condition.id != NodeId::none)
      full_expression([&] {
        discard(child(a, simd.condition));
        return 0;
      });
    const bool predeclared = simd.induction != ast::OpenMpSimd::no_induction;
    if (!predeclared && simd.data.id == NodeId::none) {
      stmt(statement);
      return;
    }
    push_scope();
    std::optional<Place> original_index, index;
    if (predeclared) {
      // Keep aliases of a predeclared index bound to its original storage until copy-out.
      original_index = slots_[simd.induction];
      if (!original_index) unsupported(a, "an OpenMP SIMD index without original storage");
      index = openmp_scalar_slot(simd.induction, original_index->type);
    }
    std::vector<std::pair<std::uint32_t, std::optional<Place>>> originals;
    std::vector<std::uint32_t> lastprivate;
    std::optional<Place> original_reduction, partial;
    auto reduction = ast::OpenMpLoop::no_reduction;
    if (simd.data.id != NodeId::none) {
      const auto data = get<ast::OpenMpSimdData>(child(a, simd.data));
      for (const auto local : in_.seqs.elements(data.private_locals)) originals.emplace_back(local, slots_[local]);
      openmp_bind_private(data.private_locals);
      lastprivate = in_.seqs.elements(data.lastprivate_locals);
      reduction = data.reduction;
      if (reduction != ast::OpenMpLoop::no_reduction) {
        original_reduction = slots_[reduction];
        if (!original_reduction) unsupported(a, "an OpenMP SIMD reduction without original storage");
        partial = begin_object(original_reduction->type, ir::Init::zero);
        start_lifetime(*partial);
        slots_[reduction] = partial;
      }
    }
    std::optional<Place> entered;
    if (simd.index == ast::OpenMpLastprivateIndex::nonempty || !lastprivate.empty() || partial) {
      const auto type = facts_.bool_type();
      entered = begin_object(type, ir::Init::indeterminate);
      store(*entered, int_constant(type, 0));
      start_lifetime(*entered);
    }
    loop(statement, control.init, control.condition, control.increment, control.body, false, entered);
    if (simd.index == ast::OpenMpLastprivateIndex::including_empty) store(*original_index, load(*index));
    if (entered) {
      const auto copy = new_block();
      const auto done = new_block();
      cond_br(load(*entered), edge(copy), edge(done));
      enter(copy);
      if (simd.index == ast::OpenMpLastprivateIndex::nonempty) store(*original_index, load(*index));
      for (const auto& [local, original] : originals) {
        if (!std::ranges::binary_search(lastprivate, local)) continue;
        if (!original) unsupported(a, "an OpenMP SIMD lastprivate item without original storage");
        store(*original, load(*slots_[local]));
      }
      if (partial)
        store(*original_reduction, arith(ast::BinaryOp::add, original_reduction->type,
                                        load(*original_reduction), load(*partial)));
      br(done);
      enter(done);
    }
    for (const auto& [local, original] : originals) slots_[local] = original;
    if (original_reduction) slots_[reduction] = original_reduction;
    if (predeclared) slots_[simd.induction] = original_index;
    pop_scope();
  }

  // [stmt.switch]: the condition is compared with each case value in turn, then control goes to
  // `default`, or past the statement. The case labels are found in the body first, since the
  // comparisons come before it.
  struct Cases {
    std::size_t depth;  // the scopes open at the jump
    std::vector<std::pair<At, ir::BlockId>> blocks;
  };
  void switch_(At a) {
    auto s = get<ast::Switch>(a);
    push_scope();
    stmt(child(a, s.init));
    At cond = child(a, s.condition);
    ast::QualType t = is<ast::CondDecl>(cond) ? info(child(cond, get<ast::CondDecl>(cond).value)).type : info(cond).type;
    ValueId c = condition(cond);
    std::vector<At> labels;
    case_labels(child(a, s.body), labels);
    ir::BlockId exit = new_block(), dflt = exit;
    Cases cs{scopes_.size(), {}};
    for (At l : labels) {
      cs.blocks.push_back({l, new_block()});
      if (is<ast::Default>(l)) dflt = cs.blocks.back().second;
    }
    for (auto& [l, b] : cs.blocks) {
      if (!is<ast::Case>(l)) continue;
      ValueId eq = pure(ir::Op::icmp, facts_.bool_type(), {c, constant(t, get<ast::Case>(l).value)},
                        {std::to_underlying(ir::Pred::eq)});
      ir::BlockId more = new_block({t});
      cond_br(eq, edge(b), edge(more, {c}));
      enter(more);
      c = b_.param(more, 1);
    }
    br(dflt);
    cases_.push_back(std::move(cs));
    if (loops_.empty()) loops_.push_back({exit, exit, scopes_.size(), scopes_.size(), false});
    else loops_.push_back({loops_.back().next, exit, scopes_.size(), loops_.back().continue_depth, loops_.back().in_loop});
    substmt(child(a, s.body));
    loops_.pop_back();
    cases_.pop_back();
    if (live_) br(exit);
    enter(exit);
    pop_scope();
  }
  // The case and default labels of a switch's body, in order, outside nested switches.
  void case_labels(At a, std::vector<At>& out) {
    if (a.id == NodeId::none) return;
    auto sub = [&](ast::Child c) { case_labels(child(a, c), out); };
    if (is<ast::Compound>(a)) {
      for (ast::Child c : ast_.children(get<ast::Compound>(a).stmts)) sub(c);
    } else if (is<ast::Case>(a)) {
      out.push_back(a);
      sub(get<ast::Case>(a).stmt);
    } else if (is<ast::Default>(a)) {
      out.push_back(a);
      sub(get<ast::Default>(a).stmt);
    } else if (is<ast::Label>(a)) {
      sub(get<ast::Label>(a).stmt);
    } else if (is<ast::If>(a)) {
      sub(get<ast::If>(a).then_);
      sub(get<ast::If>(a).else_);
    } else if (is<ast::IfConsteval>(a)) {
      sub(get<ast::IfConsteval>(a).then_);
      sub(get<ast::IfConsteval>(a).else_);
    } else if (is<ast::While>(a)) {
      sub(get<ast::While>(a).body);
    } else if (is<ast::Do>(a)) {
      sub(get<ast::Do>(a).body);
    } else if (is<ast::For>(a)) {
      sub(get<ast::For>(a).body);
    }
  }
  void case_label(At a) {
    if (cases_.empty()) unsupported(a, "outside a switch");
    const Cases& cs = cases_.back();
    auto b = std::ranges::find_if(cs.blocks, [&](const auto& p) { return p.first.id == a.id && p.first.offset == a.offset; });
    if (b == cs.blocks.end()) unsupported(a, "not found in its switch");
    auto entered = std::span(scopes_).subspan(cs.depth);
    ir::BlockId target = b->second;
    if (std::ranges::any_of(entered, [](const auto& scope) {
          return std::ranges::any_of(scope, [](const Ending& e) { return !e.obligation; });
        })) {
      target = new_block();
      if (live_) br(target);
      enter(b->second);
      for (const auto& scope : entered)
        for (const Ending& e : scope)
          if (!e.obligation) begin_bypassed(a, e, ir::bit(ir::Flag::switch_bypassed_lifetime));
      br(target);
    } else if (live_) {
      br(target);
    }
    enter(target);
    stmt(child(a, is<ast::Case>(a) ? get<ast::Case>(a).stmt : get<ast::Default>(a).stmt));
  }

  // Labels and `goto` ([stmt.label], [stmt.goto]). A jump ends the objects of the scopes it
  // leaves, and, in the scopes it stays in, those begun after the label ([stmt.jump]/2). A goto
  // before its label branches to a block of its own, filled once the label is placed.
  struct LabelInfo {
    ir::BlockId block;
    bool placed = false;
    std::vector<std::uint32_t> path;  // the ids of the scopes open at the label, outermost first
    std::vector<std::vector<Ending>> scopes;  // the objects active at the label
  };
  struct PendingGoto {
    At at;
    ast::NameId label;
    ir::BlockId from;
    std::vector<std::uint32_t> path;
    std::vector<std::vector<Ending>> scopes;
    std::vector<Try> tries;
    uint32_t loc;
  };
  LabelInfo& label_info(ast::NameId n) {
    auto [it, fresh] = labels_.try_emplace(n);
    if (fresh) it->second.block = new_block();
    return it->second;
  }
  void jump_scopes(At a, std::span<const std::uint32_t> path, CleanupStack scopes,
                   std::span<const Try> tries, const LabelInfo& l) {
    std::size_t k = 0;
    while (k < path.size() && k < l.path.size() && path[k] == l.path[k]) ++k;
    for (std::size_t i = scopes.size(); i-- > 0;)
      for (std::size_t j = scopes[i].size(); j-- > (i < k ? l.scopes[i].size() : 0);)
        if (!scopes[i][j].obligation) end_scope_object(scopes, {}, tries, i, j);
    for (std::size_t i = 0; i < l.scopes.size(); ++i)
      for (std::size_t j = i < k ? scopes[i].size() : 0; j < l.scopes[i].size(); ++j)
        if (!l.scopes[i][j].obligation) begin_bypassed(a, l.scopes[i][j]);
  }
  void goto_(At a) {
    auto g = get<ast::Goto>(a);
    LabelInfo& l = label_info(g.label);
    if (l.placed) {
      jump_scopes(a, scope_ids_, scopes_, tries_, l);
      br(l.block, {}, ir::bit(ir::Flag::not_constexpr));  // a goto is never constant ([expr.const])
      return;
    }
    ir::BlockId from = new_block();
    br(from, {}, ir::bit(ir::Flag::not_constexpr));
    gotos_.push_back({a, g.label, from, scope_ids_, scopes_, tries_, loc_});
  }
  void label(At a) {
    auto s = get<ast::Label>(a);
    LabelInfo& l = label_info(s.name);
    if (live_) br(l.block);
    enter(l.block);
    l.placed = true;
    l.path = scope_ids_;
    l.scopes = scopes_;
    ValueId state = state_;
    for (auto g = gotos_.begin(); g != gotos_.end();) {
      if (g->label != s.name) {
        ++g;
        continue;
      }
      enter(g->from);
      Position at(*this, g->loc);
      jump_scopes(g->at, g->path, g->scopes, g->tries, l);
      br(l.block);
      g = gotos_.erase(g);
    }
    block_ = l.block;
    state_ = state;
    live_ = true;
    stmt(child(a, s.stmt));
  }

  // ------------------------------------------------------------------ expressions

  ast::ExprInfo info(At a) {
    if (a.id == NodeId::none) throw Unsupported{"an initializer that failed to be analysed"};
    ast::ExprInfo r{};
    ast::dispatch<ast::Nodes>(ast::kind_of(a.id), [&]<class T>(std::type_identity<T>) {
      if constexpr (requires(T t) { t.info; }) r = ast_.get<T>(a.id).info;
      else unsupported(a, "as an expression");
    });
    return r;
  }
  bool is_lvalue(At a) { return info(a).category != ast::ValueCategory::prvalue; }

  // Evaluates an expression for its side effects ([expr.context]).
  void discard(At a) {
    if (a.id == NodeId::none) return;
    const At written = strip_parens(a);
    if (is<ast::ScalarAssign>(written)) {
      const auto s = get<ast::ScalarAssign>(written);
      if (s.op == ast::AssignOp::trivial_class_copy) {
        // N3096 §§6.5.16, 6.5.16.1. The result is discarded, so
        // copy directly, including when the two places coincide.
        Position here(*this, written.offset);
        Place dst, src;
        unsequenced(std::array{child(written, s.lhs), child(written, s.rhs)}, [&](std::size_t i, At operand) {
          if (i == 0) dst = lvalue(operand);
          else src = class_source(operand);
        });
        copy(dst, src);
        return;
      }
    }
    // A discarded three-way comparison: only its operands' evaluations remain.
    if (is<ast::ThreeWay>(written)) {
      const auto tw = get<ast::ThreeWay>(written);
      unsequenced(std::array{child(written, tw.lhs), child(written, tw.rhs)},
                  [&](std::size_t, At operand) { discard(operand); });
      return;
    }
    const auto expr = info(a);
    if (expr.category == ast::ValueCategory::prvalue) {
      if (is_wasm_pmf(expr.type)) {
        (void)pmf_words(a);
      } else if (is_wasm_pmd(expr.type)) {
        (void)pmd_word(a);
      } else if (is_complex(expr.type)) {
        (void)complex_parts(a);
      } else if (class_prvalue(expr) && has_bit_cast_result(written)) {
        materialize_value(written, written, expr.type, ast::EntityId::none, /*extended=*/0, /*select_class=*/true);
      } else {
        rvalue_or_void(a);
      }
      return;
    }
    // Discarding a nonvolatile direct field designator does not read its value.
    const auto cv = ast::cv_of(expr.type);
    if (cv == ast::Cv::none || cv == ast::Cv::const_) {
      if (default_field(a)) return;
      // In a thunk, discarding a record glvalue evaluates its effects without requiring
      // the object's address. Preserve the sequence and selected arm of compound expressions.
      if (fn_.thunk && cls(expr.type) == TypeClass::record && access_flags(expr.type) == 0) {
        const At operand = strip_parens(a);
        if (is<ast::OrderedBinary>(operand)) {
          const auto sequence = get<ast::OrderedBinary>(operand);
          if (sequence.op == ast::OrderedOp::comma) {
            discard(child(operand, sequence.lhs));
            discard(child(operand, sequence.rhs));
            return;
          }
        }
        if (is<ast::Conditional>(operand)) {
          conditional(operand, /*glvalue=*/false, ast::builtin(facts_.interners(), ast::Builtin::void_));
          return;
        }
        if (is<ast::DeclRef>(operand) && !get<ast::DeclRef>(operand).reference) return;
        if (is<ast::LocalRef>(operand)) {
          const auto local = get<ast::LocalRef>(operand).local;
          // Naming a reference parameter need not observe the referent when the result is
          // discarded ([expr.const.core]). An actual use still needs its binding.
          if (!facts_.is_reference(in_.seqs.at(fn_.body.locals, local).type) ||
              std::ranges::binary_search(fn_.discardable_reference_parameters, local))
            return;
        }
      }
    }
    lvalue(a);
  }

  ValueId rvalue(At a) {
    auto v = rvalue_or_void(a);
    if (!v) unsupported(a, "of type void used as a value");
    return *v;
  }

  // How much an expression touches memory, for unsequenced operands: 0 not at all, 1 reads, 2
  // writes. A call counts by its arguments only: what the callee does is indeterminately sequenced
  // with the caller's other evaluations, not unsequenced ([intro.execution]), so it is outside
  // any `useq` group.
  int effects(At a) {
    if (a.id == NodeId::none || is<ast::ConstantProbe>(a)) return 0;
    if (is<ast::Assign>(a) || is<ast::ScalarAssign>(a) || is<ast::ExplicitDestroy>(a)) return 2;
    if (is<ast::VariadicBuiltin>(a) && get<ast::VariadicBuiltin>(a).op != ast::VaOp::end) return 2;
    if (is<ast::Unary>(a)) {
      auto op = get<ast::Unary>(a).op;
      if (op == ast::UnaryOp::pre_inc || op == ast::UnaryOp::pre_dec || op == ast::UnaryOp::post_inc ||
          op == ast::UnaryOp::post_dec)
        return 2;
    }
    int e = is<ast::DynamicCastVoid>(a) || is<ast::DynamicCastPointer>(a) || is<ast::DynamicCastReference>(a) ||
            is<ast::TypeidDynamic>(a) ? 1 : 0;
    if (is<ast::BitCast>(a) && is_lvalue(child(a, get<ast::BitCast>(a).source))) e = 1;
    if (is<ast::ImplicitConversion>(a)) {
      auto c = get<ast::ImplicitConversion>(a);
      if (c.conversion == ast::ConversionKind::lvalue_to_rvalue && !is_nullptr(c.info.type)) e = 1;
    }
    ast::Red(ast_, a.id).for_each_child([&](const ast::Red& c) { e = std::max(e, effects({c.id(), 0})); });
    return e;
  }

  // Evaluates unsequenced operands in order, inside a `useq` group when they can conflict.
  template <class Operands, class Each>
  void unsequenced(const Operands& operands, Each&& each, bool reads_first = false) {
    int writers = 0, touchers = 0;
    for (At o : operands) {
      int e = effects(o);
      // A compound assignment loads its first operand without an explicit conversion node.
      if (reads_first) {
        e = std::max(e, 1);
        reads_first = false;
      }
      writers += e == 2;
      touchers += e >= 1;
    }
    bool group = writers >= 1 && touchers >= 2;
    if (group) stateful(ir::Op::useq__begin, {}, {});
    std::size_t i = 0;
    for (At operand : operands) {
      if (group && i) stateful(ir::Op::useq__next, {}, {});
      each(i++, operand);
    }
    if (group) stateful(ir::Op::useq__end, {}, {});
  }

  std::optional<ValueId> rvalue_or_void(At a) {
    Position here(*this, a.offset);
    ast::ExprInfo ei = info(a);
    if (ei.category != ast::ValueCategory::prvalue) unsupported(a, "as a glvalue where a prvalue is expected");
    ast::QualType t = ei.type;
    if (in_.types.is<ast::TMemberPtr>(in_.types.canon(t))) unsupported(a, "with a pointer-to-member value");
    if (is<ast::Literal>(a)) return constant(t, get<ast::Literal>(a).value);
    if (is<ast::ConstantProbe>(a)) return int_constant(t, get<ast::ConstantProbe>(a).proved);
    if (is<ast::BitCast>(a)) return bit_cast(a);
    if (is<ast::SourceLine>(a))
      return int_constant(t, source_line_ != 0 ? source_line_ : get<ast::SourceLine>(a).lexical_line);
    if (is<ast::SourceLocation>(a)) {
      if (source_descriptor_ == ast::ConstId::none) unsupported(a, "without a bound source location");
      return constant(t, source_descriptor_);
    }
    if (is<ast::Paren>(a)) return rvalue_or_void(child(a, get<ast::Paren>(a).operand));
    if (is<ast::DefaultArg>(a)) return pinned([&] { return rvalue_or_void(child(a, get<ast::DefaultArg>(a).arg)); });
    if (is<ast::CoAwait>(a)) return co_await_(a, [&](At r) { return rvalue_or_void(r); });
    if (is<ast::CoroFrameSize>(a)) return pure(ir::Op::coro__size, t, {});
    if (is<ast::CoroFramePtr>(a)) return pure(ir::Op::coro__frame, t, {});
    if (is<ast::DefaultSourceContext>(a)) return with_default_source(a, [&](At arg) { return rvalue_or_void(arg); });
    if (is<ast::ImplicitConversion>(a)) return conversion(a);
    if (is<ast::DynamicCastVoid>(a)) return dynamic_cast_void(a);
    if (is<ast::DynamicCastPointer>(a)) return dynamic_cast_pointer(a);
    if (is<ast::Unary>(a)) return unary(a);
    if (is<ast::Binary>(a)) return binary(a);
    if (is<ast::OrderedBinary>(a)) return ordered(a);
    if (is<ast::ScalarAssign>(a)) return scalar_assign(a);
    if (is<ast::NewObject>(a)) return new_object(a);
    if (is<ast::DeleteObject>(a)) {
      delete_object(a);
      return std::nullopt;
    }
    if (is<ast::VirtualDelete>(a)) {
      virtual_delete(a);
      return std::nullopt;
    }
    if (is<ast::NewArray>(a)) return new_array(a);
    if (is<ast::DeleteArray>(a)) {
      delete_array(a);
      return std::nullopt;
    }
    if (is<ast::ExplicitDestroy>(a)) {
      const auto d = get<ast::ExplicitDestroy>(a);
      const At object = child(a, d.object);
      const ValueId address = rvalue(object);
      if (d.function != ast::EntityId::none) destroy({address, facts_.pointee(info(object).type)}, d.function);
      stateful(ir::Op::obj__end, {}, std::span(&address, 1));
      return std::nullopt;
    }
    if (ordinary_call_expression(a)) return call(a);
    if (member_call_expression(a)) return member_call(a);
    if (is<ast::VariadicBuiltin>(a)) return variadic_builtin(a);
    if (is<ast::AtomicCall>(a)) return atomic_builtin(a);
    if (is<ast::Throw>(a)) {
      if (selecting_initializer_) unsupported(a, "inside a class initializer selection");
      throws_ = true;
      auto expr = get<ast::Throw>(a);
      if (expr.operand.id == NodeId::none) {
        // [expr.throw]/4: the handled exception again, which unwinds this frame as a throw does:
        // through the pads of the objects pending, the active handler's end included.
        ValueId ops[] = {state_};
        if (const auto pad = unwind_destination(true)) {
          const ir::SuccRef successors[] = {{*pad, {}}};
          emit(ir::Op::rethrow, {}, ops, {}, 0, successors);
        } else {
          emit(ir::Op::rethrow, {}, ops);
        }
      } else {
        At operand = child(a, expr.operand);
        const auto exception_type = ast::without_cv(ty(info(operand).type));
        ValueId value;
        ir::Flags flags = 0;
        if (expr.exception_class == ast::EntityId::none) {
          value = rvalue(operand);
        } else if (expr.staged) {
          // Stage the trivial representation before entering the runtime. If the initializer
          // throws, there is no allocated exception object to release.
          const Place payload = begin_object(exception_type, ir::Init::indeterminate, ir::Storage::temporary);
          initialize(payload, operand, false);
          begin_lifetime(payload);
          value = payload.ptr;
        } else {
          // [except.throw]/3: the object is built in the runtime's storage. Until it is complete,
          // an exception from its initialization releases the storage (Itanium C++ ABI §2.4.2);
          // from then on the runtime owns it, so the throw's own pad leaves it alone.
          const ir::Ty storage[] = {vty(facts_.pointer_to(exception_type))};
          const std::uint64_t type[] = {word(in_.canonical(exception_type))};
          const Place payload{b_.result(stateful(ir::Op::exc__alloc, storage, {}, type), 1), exception_type};
          {
            Obligation allocated(*this);
            allocated.free_exception(payload.ptr);
            initialize(payload, operand, false);
          }
          begin_lifetime(payload);
          value = payload.ptr;
          flags = ir::bit(ir::Flag::in_place);
        }
        // The exception unwinds this frame to the pad of the objects still pending, after the
        // operand's evaluation and the copy into the exception object ([except.throw]/3,
        // [except.ctor]/2).
        ValueId ops[] = {state_, value};
        std::uint64_t type[] = {word(exception_type)};
        if (const auto pad = unwind_destination(true)) {
          const ir::SuccRef successors[] = {{*pad, {}}};
          emit(ir::Op::throw_, {}, ops, type, flags, successors);
        } else {
          emit(ir::Op::throw_, {}, ops, type, flags);
        }
      }
      live_ = false;
      ensure_live();
      return std::nullopt;
    }
    if (is<ast::BuiltinCall>(a)) {
      auto b = get<ast::BuiltinCall>(a);
      if (b.op == ast::BuiltinOp::trap || b.op == ast::BuiltinOp::unreachable) {
        // Native code traps on both; constant evaluation names which was reached ([expr.const]).
        const auto flag = b.op == ast::BuiltinOp::trap ? ir::Flag::explicit_trap : ir::Flag::assumed_unreachable;
        emit(ir::Op::unreachable, {}, {}, {}, ir::bit(flag));
        live_ = false;
        // A parent expression can still emit its remaining operands or join edge.
        ensure_live();
        return std::nullopt;
      }
      const auto args = ast_.children(b.args);
      switch (b.op) {
        case ast::BuiltinOp::fabs: return pure(ir::Op::fabs, t, {rvalue(child(a, args[0]))});
        case ast::BuiltinOp::fp_isnan:
        case ast::BuiltinOp::fp_issignaling:
        case ast::BuiltinOp::fp_signbit: return float_class(b.op, t, child(a, args[0]));
        case ast::BuiltinOp::fp_isinf:
        case ast::BuiltinOp::fp_isfinite:
        case ast::BuiltinOp::fp_isnormal:
        case ast::BuiltinOp::fp_classify: return float_range(b.op, t, a, args);
        case ast::BuiltinOp::fp_isgreater:
        case ast::BuiltinOp::fp_isgreaterequal:
        case ast::BuiltinOp::fp_isless:
        case ast::BuiltinOp::fp_islessequal:
        case ast::BuiltinOp::fp_islessgreater:
        case ast::BuiltinOp::fp_isunordered: return float_compare(b.op, t, child(a, args[0]), child(a, args[1]));
        case ast::BuiltinOp::ctzg:
        case ast::BuiltinOp::clzg:
        case ast::BuiltinOp::popcountg:
        case ast::BuiltinOp::parityg:
        case ast::BuiltinOp::ffsg:
        case ast::BuiltinOp::clrsbg:
          return bit_operation(b.op, child(a, args[0]), args.size() > 1 ? std::optional{child(a, args[1])} : std::nullopt);
        case ast::BuiltinOp::bswap16:
        case ast::BuiltinOp::bswap32:
        case ast::BuiltinOp::bswap64:
          return byte_swap(b.op, t, child(a, args[0]));
        case ast::BuiltinOp::ctz_gcc_zero:
        case ast::BuiltinOp::clz:
        case ast::BuiltinOp::clzll: {
          const bool leading = b.op == ast::BuiltinOp::clz || b.op == ast::BuiltinOp::clzll;
          const bool gcc_zero = b.op != ast::BuiltinOp::clz;
          const auto op = leading ? ir::Op::clz : ir::Op::ctz;
          const auto flags = gcc_zero ? ir::bit(ir::Flag::count_zero_gcc) : ir::Flags{0};
          return pure(op, t, {rvalue(child(a, args[0]))}, {}, flags);
        }
        case ast::BuiltinOp::nansl: {
          const ir::Ty result[] = {vty(t)};
          const std::uint64_t fn[] = {word(ir::BuiltinFn::nansl)};
          return b_.result(stateful(ir::Op::builtin, result, {}, fn), 1);
        }
        case ast::BuiltinOp::strlen: {
          const At arg = child(a, args[0]);
          return string_length(t, info(arg).type, rvalue(arg));
        }
        case ast::BuiltinOp::add_overflow:
        case ast::BuiltinOp::sub_overflow:
        case ast::BuiltinOp::mul_overflow: {
          // Sema widened the operands to a 128-bit type that holds the exact result, unsigned
          // when both operands are; its value converted to the destination's type is stored.
          const At left = child(a, args[0]);
          const ValueId operands[] = {rvalue(left), rvalue(child(a, args[1]))};
          const At output = child(a, args[2]);
          const ValueId destination = rvalue(output);
          const ast::QualType integer = info(left).type;
          const auto op = b.op == ast::BuiltinOp::add_overflow   ? ir::Op::add
                          : b.op == ast::BuiltinOp::sub_overflow ? ir::Op::sub
                                                                 : ir::Op::mul;
          const ValueId exact = pure(op, integer, {operands[0], operands[1]});
          const ast::QualType object = facts_.pointee(info(output).type);
          const ast::QualType narrowed_type = ast::without_cv(ty(object));
          const ValueId narrowed = arithmetic(integer, narrowed_type, exact);
          const ValueId restored = arithmetic(narrowed_type, integer, narrowed);
          const ValueId overflow = pure(ir::Op::icmp, t, {exact, restored}, {word(ir::Pred::ne)});
          store({destination, object}, narrowed, ir::bit(ir::Flag::call_body));
          return overflow;
        }
        case ast::BuiltinOp::clear_padding: {
          // Sema gives the padding as runs of bytes with the bits to clear: whole bytes are
          // stored as zero, a byte shared with a bit-field keeps its value bits. The bytes are
          // reached as by `reinterpret_cast`, so the call is not a constant expression, as in
          // GCC and Clang; libycxx calls it only under `if !consteval`.
          const ValueId object = rvalue(child(a, args[0]));
          const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
          const auto bytes_type = facts_.pointer_to(byte);
          const ValueId bytes = pure(ir::Op::ptr_reinterpret, bytes_type, {object}, {word(ty(bytes_type))});
          const auto number = [&](std::size_t i) {
            return in_.values.get<ast::VInt>(get<ast::Literal>(child(a, args[i])).value).bits.lo;
          };
          const auto address = [&](std::uint64_t offset) {
            const ValueId at = int_constant(facts_.ptrdiff_type(), std::int64_t(offset));
            return pure(ir::Op::ptr_add, bytes_type, {bytes, at}, {word(ty(byte))});
          };
          // A run of whole bytes is cleared by the widest stores of at most 8 bytes that its
          // offset and the object's alignment allow.
          const std::uint64_t align = number(1);
          const auto unsigned_of = [&](std::uint64_t width) {
            const ast::Builtin b = width == 8   ? ast::Builtin::unsigned_long_long
                                   : width == 4 ? ast::Builtin::unsigned_int
                                   : width == 2 ? ast::Builtin::unsigned_short
                                                : ast::Builtin::unsigned_char;
            return ast::builtin(facts_.interners(), b);
          };
          for (std::size_t i = 2; i + 2 < args.size(); i += 3) {
            const std::uint64_t offset = number(i), count = number(i + 1), clear = number(i + 2);
            for (std::uint64_t k = 0; k < count;) {
              if (clear != 0xff) {
                const Place place{address(offset + k), byte};
                const ValueId kept = int_constant(byte, std::int64_t(~clear & 0xff));
                store(place, pure(ir::Op::and_, byte, {load(place), kept}));
                ++k;
                continue;
              }
              std::uint64_t width = 8;
              while (width > 1 && (width > count - k || (offset + k) % width != 0 || width > align)) width /= 2;
              const auto type = unsigned_of(width);
              const auto pointer_type = facts_.pointer_to(type);
              const ValueId place = pure(ir::Op::ptr_cast, pointer_type, {address(offset + k)}, {word(ty(pointer_type))});
              store(Place{place, type}, int_constant(type, 0));
              k += width;
            }
          }
          return std::nullopt;
        }
        case ast::BuiltinOp::wasm_memory_size: {
          (void)rvalue(child(a, args[0]));
          const ir::Ty result[] = {vty(t)};
          return b_.result(stateful(ir::Op::wasm_memory_size, result, {}), 1);
        }
        case ast::BuiltinOp::wasm_memory_grow: {
          (void)rvalue(child(a, args[0]));
          const ValueId ops[] = {rvalue(child(a, args[1]))};
          const ir::Ty result[] = {vty(t)};
          return b_.result(stateful(ir::Op::wasm_memory_grow, result, ops), 1);
        }
        case ast::BuiltinOp::wasm_memory_copy: {
          const ValueId dst = rvalue(child(a, args[0]));
          const ValueId ops[] = {dst, rvalue(child(a, args[1])), rvalue(child(a, args[2]))};
          stateful(ir::Op::wasm_memory_copy, {}, ops);
          return dst;
        }
        case ast::BuiltinOp::wasm_memory_fill: {
          const ValueId dst = rvalue(child(a, args[0]));
          const ValueId ops[] = {dst, rvalue(child(a, args[1])), rvalue(child(a, args[2]))};
          stateful(ir::Op::wasm_memory_fill, {}, ops);
          return dst;
        }
        case ast::BuiltinOp::wasm_fp_sqrt:
        case ast::BuiltinOp::wasm_fp_ceil:
        case ast::BuiltinOp::wasm_fp_floor:
        case ast::BuiltinOp::wasm_fp_trunc:
        case ast::BuiltinOp::wasm_fp_nearest: {
          const std::uint64_t sub =
              b.op == ast::BuiltinOp::wasm_fp_sqrt    ? 0u
              : b.op == ast::BuiltinOp::wasm_fp_ceil  ? 1u
              : b.op == ast::BuiltinOp::wasm_fp_floor ? 2u
              : b.op == ast::BuiltinOp::wasm_fp_trunc ? 3u
                                                      : 4u;
          return pure(ir::Op::wasm_fp_unary, t, {rvalue(child(a, args[0]))}, {sub});
        }
        case ast::BuiltinOp::wasm_fp_copysign:
          return pure(ir::Op::wasm_fp_copysign, t, {rvalue(child(a, args[0])), rvalue(child(a, args[1]))});
        case ast::BuiltinOp::return_address:
        case ast::BuiltinOp::frame_address: {
          // Sema gave the level as an `unsigned int` literal.
          const std::uint64_t level[] = {in_.values.get<ast::VInt>(get<ast::Literal>(child(a, args[0])).value).bits.lo};
          const ir::Ty r[] = {vty(t)};
          const ValueId ops[] = {state_};
          const auto op = b.op == ast::BuiltinOp::return_address ? ir::Op::return_address : ir::Op::frame_address;
          return b_.result(emit(op, r, ops, level));
        }
        case ast::BuiltinOp::coro_done:
        case ast::BuiltinOp::coro_resume:
        case ast::BuiltinOp::coro_destroy:
        case ast::BuiltinOp::coro_promise: return coroutine_builtin(b.op, t, a, args);
        case ast::BuiltinOp::complex:
        case ast::BuiltinOp::trap:
        case ast::BuiltinOp::unreachable: std::unreachable();
      }
      std::unreachable();
    }
    if (is<ast::This>(a)) {
      if (!this_) unsupported(a, "outside a non-static member function");
      return *this_;
    }
    if (is<ast::Conditional>(a)) return conditional(a, false).value;
    if (is<ast::ValueInit>(a) && cls(t) != TypeClass::record && cls(t) != TypeClass::array) return zero(t);
    unsupported(a);
  }

  std::optional<ValueId> atomic_builtin(At a) {
    const auto operation = get<ast::AtomicCall>(a);
    const auto args = ast_.children(operation.args);
    std::array<ValueId, 6> values;
    // An OpenMP compound assignment retains the base-language operand order.
    if (operation.rhs_before_address) values[1] = rvalue(child(a, args[1]));
    for (std::size_t i = 0; i < args.size(); ++i) {
      if (i != 1 || !operation.rhs_before_address) values[i] = rvalue(child(a, args[i]));
    }
    const std::uint64_t order[]{operation.order};
    if (operation.op == ast::AtomicOp::fence) {
      stateful(ir::Op::fence, {}, {}, order);
      return std::nullopt;
    }

    const ast::QualType object = facts_.pointee(info(child(a, args[0])).type);
    const ast::QualType element = ast::without_cv(ty(object));
    if (operation.op == ast::AtomicOp::floating_update) {
      openmp_floating_update(operation, object, element, info(child(a, args[1])).type, values[0], values[1]);
      return std::nullopt;
    }
    if (operation.op == ast::AtomicOp::integer_conditional_update) {
      if (ir::Rmw(operation.update) == ir::Rmw::xchg) {
        const ValueId operands[]{values[0], values[2], values[1]};
        const ir::Ty results[]{vty(element), vty(facts_.bool_type())};
        const std::uint64_t orders[]{word(element), operation.order, operation.failure_order};
        stateful(ir::Op::atomic__cmpxchg, results, operands, orders, access_flags(object));
      } else {
        openmp_integer_extremum(operation, object, element, values[0], values[1]);
      }
      return std::nullopt;
    }
    // A pointer object is accessed as the integer of its width, and its arithmetic counts bytes
    // (GNU's `__atomic` builtins on pointers, as by `uintptr_t`).
    const bool pointer = cls(element) == TypeClass::pointer;
    // A boolean value occupies one bit in IR and a byte in memory.
    const bool boolean = !pointer && facts_.integer(element).width == 1;
    const auto integer = pointer ? facts_.ptrdiff_type()
                         : boolean ? ast::builtin(facts_.interners(), ast::Builtin::unsigned_char) : element;
    const auto as_integer = [&](ValueId v) {
      return pointer ? pure(ir::Op::ptr_to_int, integer, {v}) : arithmetic(element, integer, v);
    };
    const auto as_element = [&](ValueId v) {
      return pointer ? pure(ir::Op::int_to_ptr, element, {v}) : arithmetic(integer, element, v);
    };
    const bool offset = pointer && operation.op == ast::AtomicOp::rmw && ir::Rmw(operation.update) != ir::Rmw::xchg;
    if (operation.op != ast::AtomicOp::load && !offset) {
      ValueId& desired = values[operation.op == ast::AtomicOp::compare_exchange ? 2 : 1];
      desired = as_integer(desired);
    }
    const ir::Flags flags = access_flags(object);
    const ir::Ty word_result[]{vty(integer)};
    const std::uint64_t access[]{word(integer), operation.order};
    switch (operation.op) {
      case ast::AtomicOp::load:
        return as_element(
            b_.result(stateful(ir::Op::atomic__load, word_result, std::span(values).first(1), access, flags), 1));
      case ast::AtomicOp::store:
        stateful(ir::Op::atomic__store, {}, std::span(values).first(2), access, flags);
        return std::nullopt;
      case ast::AtomicOp::compare_exchange: {
        const Place expected{values[1], facts_.pointee(info(child(a, args[1])).type)};
        const ValueId compare = as_integer(load(expected, ir::bit(ir::Flag::call_body)));
        const ValueId operands[]{values[0], compare, values[2]};
        const ir::Ty results[]{vty(integer), vty(facts_.bool_type())};
        const std::uint64_t orders[]{word(integer), operation.order, operation.failure_order};
        const auto cas = stateful(ir::Op::atomic__cmpxchg, results, operands, orders, flags);
        const auto success = b_.result(cas, 2);
        const auto miss = new_block(), done = new_block();
        cond_br(success, edge(done), edge(miss));
        enter(miss);
        store(expected, as_element(b_.result(cas, 1)), ir::bit(ir::Flag::call_body));
        br(done);
        enter(done);
        return success;
      }
      case ast::AtomicOp::rmw: {
        const std::uint64_t update[]{word(integer), operation.update, operation.order};
        const auto n = stateful(ir::Op::atomic__rmw, word_result, std::span(values).first(2), update, flags);
        const auto old = b_.result(n, 1);
        if (!operation.returns_new) return as_element(old);
        ir::Op arithmetic;
        switch (ir::Rmw(operation.update)) {
          case ir::Rmw::add: arithmetic = ir::Op::add; break;
          case ir::Rmw::sub: arithmetic = ir::Op::sub; break;
          case ir::Rmw::and_: arithmetic = ir::Op::and_; break;
          case ir::Rmw::or_: arithmetic = ir::Op::or_; break;
          case ir::Rmw::xor_: arithmetic = ir::Op::xor_; break;
          default: std::unreachable();
        }
        // The GNU operations use modular arithmetic even for signed operands.
        return as_element(pure(arithmetic, integer, {old, values[1]}));
      }
      case ast::AtomicOp::fence:
      case ast::AtomicOp::integer_conditional_update:
      case ast::AtomicOp::floating_update: std::unreachable();
    }
    std::unreachable();
  }

  void openmp_integer_extremum(ast::AtomicCall operation, ast::QualType object, ast::QualType integer,
                               ValueId address, ValueId operand) {
    const auto flags = access_flags(object);
    const ir::Ty load_results[]{vty(integer)};
    const ValueId load_args[]{address};
    const std::uint64_t access[]{word(integer), operation.failure_order};
    const auto read = stateful(ir::Op::atomic__load, load_results, load_args, access, flags);
    const auto retry = new_block({integer}), update = new_block(), done = new_block();
    br(retry, {b_.result(read, 1)});
    enter(retry);
    const auto expected = b_.param(retry, 1);
    const bool maximum = ir::Rmw(operation.update) == ir::Rmw::max;
    const auto improves = pure(ir::Op::icmp, facts_.bool_type(), {maximum ? expected : operand, maximum ? operand : expected},
                               {std::to_underlying(ir::Pred::slt)});
    cond_br(improves, edge(update), edge(done));
    enter(update);
    const ir::Ty results[]{vty(integer), vty(facts_.bool_type())};
    const ValueId args[]{address, expected, operand};
    const std::uint64_t orders[]{word(integer), operation.order, operation.failure_order};
    const auto cas = stateful(ir::Op::atomic__cmpxchg, results, args, orders, flags);
    cond_br(b_.result(cas, 2), edge(done), edge(retry, {b_.result(cas, 1)}));
    enter(done);
  }

  void openmp_floating_update(ast::AtomicCall operation, ast::QualType object, ast::QualType storage,
                              ast::QualType computation, ValueId address, ValueId operand) {
    const auto bits = facts_.float_bits_type(storage, false);
    if (!bits) throw Unsupported{"an OpenMP atomic update on this floating representation"};
    const auto flags = access_flags(object);
    const ir::Ty load_results[]{vty(*bits)};
    const ValueId load_args[]{address};
    const std::uint64_t access[]{word(*bits), std::to_underlying(ir::MemOrder::relaxed)};
    const auto read = stateful(ir::Op::atomic__load, load_results, load_args, access, flags);
    const auto retry = new_block({*bits}), done = new_block();
    br(retry, {b_.result(read, 1)});
    enter(retry);
    const auto expected = b_.param(retry, 1);
    const auto old = arithmetic(storage, computation, pure(ir::Op::bit_cast, storage, {expected}));
    const auto op = ir::Rmw(operation.update) == ir::Rmw::add ? ast::BinaryOp::add : ast::BinaryOp::sub;
    const auto value = operation.reverse_operands ? arith(op, computation, operand, old)
                                                  : arith(op, computation, old, operand);
    const auto desired = pure(ir::Op::bit_cast, *bits, {arithmetic(computation, storage, value)});
    const ir::Ty results[]{vty(*bits), vty(facts_.bool_type())};
    const ValueId args[]{address, expected, desired};
    const std::uint64_t orders[]{word(*bits), operation.order, operation.failure_order};
    const auto cas = stateful(ir::Op::atomic__cmpxchg, results, args, orders, flags);
    cond_br(b_.result(cas, 2), edge(done), edge(retry, {b_.result(cas, 1)}));
    enter(done);
  }

  // Sema proved that the fields fill both representations in target byte order. Use
  // ordinary typed reads and initialization so both evaluation paths check the same objects.
  // GNU `__builtin_isnan`, `__builtin_issignaling` and `__builtin_signbit` of a binary32,
  // binary64, x87 or binary128 operand, as an `int` 0 or 1. The latter two test the operand's bits, so a signaling
  // NaN is never quieted by an arithmetic operation first (IEEE 754-2019 §6.2.1).
  ValueId float_class(ast::BuiltinOp op, ast::QualType result, At operand) {
    const ast::QualType type = info(operand).type;
    const ValueId x = rvalue(operand);
    const ast::QualType b = facts_.bool_type();
    ValueId test;
    if (op == ast::BuiltinOp::fp_isnan) {
      test = pure(ir::Op::fcmp, b, {x, x}, {std::to_underlying(ir::Pred::ne)});  // unordered with itself
    } else {
      const auto bits_type = facts_.float_bits_type(type, op == ast::BuiltinOp::fp_signbit);
      if (!bits_type) throw Unsupported{"an extended floating-point format"};
      const ast::FloatFormat format = facts_.float_format(type);
      if (format == ast::FloatFormat::x87_extended) return pure(ir::Op::iconv, result, {x87_class(op, x)});
      const ValueId bits = pure(ir::Op::bit_cast, *bits_type, {x});
      if (op == ast::BuiltinOp::fp_signbit) {
        test = pure(ir::Op::icmp, b, {bits, int_constant(*bits_type, 0)}, {std::to_underlying(ir::Pred::slt)});
      } else if (format == ast::FloatFormat::binary128) {
        test = binary128_signaling(bits);
      } else {
        // A signaling NaN has an all-ones exponent, a clear quiet bit and a nonzero rest of the
        // significand: its magnitude lies strictly between infinity's and the first quiet NaN's.
        const bool single = facts_.integer(*bits_type).width == 32;
        const std::int64_t magnitude_mask = single ? 0x7fff'ffff : 0x7fff'ffff'ffff'ffff;
        const std::int64_t infinity = single ? 0x7f80'0000 : 0x7ff0'0000'0000'0000;
        const std::int64_t quiet = single ? 0x0040'0000 : 0x0008'0000'0000'0000;
        const ValueId magnitude = pure(ir::Op::and_, *bits_type, {bits, int_constant(*bits_type, magnitude_mask)});
        const ValueId above = pure(ir::Op::sub, *bits_type, {magnitude, int_constant(*bits_type, infinity + 1)});
        test = pure(ir::Op::icmp, b, {above, int_constant(*bits_type, quiet - 1)}, {std::to_underlying(ir::Pred::ult)});
      }
    }
    return pure(ir::Op::iconv, result, {test});
  }

  // GNU `__builtin_isinf`, `__builtin_isfinite`, `__builtin_isnormal` and `__builtin_fpclassify`,
  // from ordinary comparisons of the operand's magnitude with infinity and with the least normal
  // number. A NaN compares unordered, so it is neither infinite, finite nor normal. The operands of
  // `__builtin_fpclassify` are evaluated in order, its five results before the classified value.
  ValueId float_range(ast::BuiltinOp op, ast::QualType result, At call, auto args) {
    std::vector<ValueId> results;
    for (std::size_t i = 0; i + 1 < args.size(); ++i) results.push_back(rvalue(child(call, args[i])));
    const At operand = child(call, args[args.size() - 1]);
    const ast::QualType type = info(operand).type;
    const ValueId x = rvalue(operand);
    const ast::QualType b = facts_.bool_type();
    const auto fcmp = [&](ir::Pred p, ValueId l, ValueId r) { return pure(ir::Op::fcmp, b, {l, r}, {std::to_underlying(p)}); };
    const ValueId magnitude = pure(ir::Op::fabs, type, {x});
    const ValueId infinity = float_constant(type, std::numeric_limits<double>::infinity());
    const auto least_normal = [&] {
      if (auto c = facts_.float_min_normal(type)) return constant(type, *c);
      throw Unsupported{"an extended floating-point format"};
    };
    switch (op) {
      case ast::BuiltinOp::fp_isinf: return pure(ir::Op::iconv, result, {fcmp(ir::Pred::eq, magnitude, infinity)});
      case ast::BuiltinOp::fp_isfinite: return pure(ir::Op::iconv, result, {fcmp(ir::Pred::lt, magnitude, infinity)});
      case ast::BuiltinOp::fp_isnormal: {
        const ValueId below = pure(ir::Op::iconv, result, {fcmp(ir::Pred::lt, magnitude, infinity)});
        const ValueId above = pure(ir::Op::iconv, result, {fcmp(ir::Pred::ge, magnitude, least_normal())});
        return pure(ir::Op::and_, result, {below, above});
      }
      default: break;
    }
    // NaN, infinite, normal, subnormal, zero: each test assumes the earlier ones failed.
    const ValueId zero = fcmp(ir::Pred::eq, magnitude, float_constant(type, 0.0));
    ValueId r = pure(ir::Op::select, result, {zero, results[4], results[3]});
    r = pure(ir::Op::select, result, {fcmp(ir::Pred::ge, magnitude, least_normal()), results[2], r});
    r = pure(ir::Op::select, result, {fcmp(ir::Pred::eq, magnitude, infinity), results[1], r});
    return pure(ir::Op::select, result, {fcmp(ir::Pred::ne, x, x), results[0], r});
  }

  // The `<math.h>` comparison macros on two operands of one floating type. Each is false for an
  // unordered pair but for `__builtin_isunordered`.
  ValueId float_compare(ast::BuiltinOp op, ast::QualType result, At left, At right) {
    const ValueId l = rvalue(left);
    const ValueId r = rvalue(right);
    const ast::QualType b = facts_.bool_type();
    const auto test = [&](ir::Pred p, ValueId x, ValueId y) {
      return pure(ir::Op::iconv, result, {pure(ir::Op::fcmp, b, {x, y}, {std::to_underlying(p)})});
    };
    switch (op) {
      case ast::BuiltinOp::fp_isgreater: return test(ir::Pred::gt, l, r);
      case ast::BuiltinOp::fp_isgreaterequal: return test(ir::Pred::ge, l, r);
      case ast::BuiltinOp::fp_isless: return test(ir::Pred::lt, l, r);
      case ast::BuiltinOp::fp_islessequal: return test(ir::Pred::le, l, r);
      case ast::BuiltinOp::fp_islessgreater: return pure(ir::Op::or_, result, {test(ir::Pred::lt, l, r), test(ir::Pred::gt, l, r)});
      default: return pure(ir::Op::or_, result, {test(ir::Pred::ne, l, l), test(ir::Pred::ne, r, r)});
    }
  }

  // The GNU type-generic bit operations (`__builtin_ctzg` and the rest) of an integer of up to 128
  // bits, as an `int`. They are built from the 32- and 64-bit `ctz` and `clz` and ordinary integer
  // operations, which constant evaluation and every target already have. The operand is counted
  // in a working type of 32, 64 or 128 bits: zero-extended, or sign-extended for the signed
  // `ffsg` and `clrsbg`, whose results the extension does not change but for the extra width. A
  // 128-bit value is counted as two 64-bit words.
  ValueId bit_operation(ast::BuiltinOp op, At operand, std::optional<At> fallback) {
    ast::Interners& in = facts_.interners();
    const ast::QualType from = ty(info(operand).type);
    const ast::QualType i = facts_.int_type(), b = facts_.bool_type();
    const std::uint32_t width = cls(from) == TypeClass::bool_ ? 1 : facts_.integer(from).width;
    const std::uint32_t wide = width <= 32 ? 32 : width <= 64 ? 64 : 128;
    const ast::QualType u = ast::builtin(in, wide == 32  ? ast::Builtin::unsigned_int
                                             : wide == 64 ? ast::Builtin::unsigned_long_long
                                                          : ast::Builtin::unsigned_int128);
    const ast::QualType word = ast::builtin(in, ast::Builtin::unsigned_long_long);
    const ValueId v = pure(ir::Op::iconv, u, {rvalue(operand)});
    const std::optional<ValueId> otherwise = fallback ? std::optional{rvalue(*fallback)} : std::nullopt;
    const auto cmp = [&](ir::Pred p, ast::QualType t, ValueId l, std::int64_t r) {
      return pure(ir::Op::icmp, b, {l, int_constant(t, r)}, {std::to_underlying(p)});
    };
    const auto add = [&](ValueId l, std::int64_t r) { return pure(ir::Op::add, i, {l, int_constant(i, r)}); };
    // `y` with its lowest bit set when `zero` holds, so a count of it is defined.
    const auto nonzero = [&](ast::QualType t, ValueId y, ValueId zero) {
      return pure(ir::Op::or_, t, {y, pure(ir::Op::iconv, t, {zero})});
    };
    // The zero bits of `y` in the working type. A zero `y` fails constant evaluation, or gives
    // the working width in GCC mode (docs/compatibility.toml, constexpr-ctz-zero).
    const auto count = [&](bool leading, ValueId y) -> ValueId {
      const auto bit_op = leading ? ir::Op::clz : ir::Op::ctz;
      const auto flags = ir::bit(ir::Flag::count_zero_gcc);
      if (wide != 128) return pure(bit_op, i, {y}, {}, flags);
      const ValueId low = pure(ir::Op::iconv, word, {y});
      const ValueId high = pure(ir::Op::iconv, word, {pure(ir::Op::lshr, u, {y, int_constant(u, 64)})});
      // Count in the word the count starts from, and past it into the other when it is zero. Only
      // a zero value counts a zero word.
      const ValueId first = leading ? high : low, second = leading ? low : high;
      const ValueId first_zero = cmp(ir::Pred::eq, word, first, 0);
      const ValueId first_set = cmp(ir::Pred::ne, word, first, 0);
      const ValueId in_first = pure(bit_op, i, {nonzero(word, first, first_zero)}, {}, flags);
      const ValueId in_second = add(pure(bit_op, i, {nonzero(word, second, first_set)}, {}, flags), 64);
      return pure(ir::Op::select, i, {first_zero, in_second, in_first});
    };
    // The count in the operand's own width. A zero operand gives `width` in GCC mode.
    const std::int64_t extra = std::int64_t(wide - width);
    const auto zeros = [&](bool leading, ValueId y) {
      if (extra == 0) return count(leading, y);
      if (!leading) y = pure(ir::Op::shl, u, {y, int_constant(u, extra)});
      return add(count(leading, y), -extra);
    };
    switch (op) {
      case ast::BuiltinOp::ctzg:
      case ast::BuiltinOp::clzg: {
        const bool leading = op == ast::BuiltinOp::clzg;
        if (!otherwise) return zeros(leading, v);
        const ValueId zero = cmp(ir::Pred::eq, u, v, 0);
        return pure(ir::Op::select, i, {zero, *otherwise, zeros(leading, nonzero(u, v, zero))});
      }
      case ast::BuiltinOp::popcountg:
      case ast::BuiltinOp::parityg: {
        // The bits set in a 64-bit word, summed in fields of 2, 4 and 8 bits, then into the top
        // byte by a multiplication.
        const auto ones = [&](ValueId y) {
          const auto mask = [&](ValueId z, std::int64_t m) { return pure(ir::Op::and_, word, {z, int_constant(word, m)}); };
          const auto shr = [&](ValueId z, std::int64_t n) { return pure(ir::Op::lshr, word, {z, int_constant(word, n)}); };
          y = pure(ir::Op::sub, word, {y, mask(shr(y, 1), 0x5555'5555'5555'5555)});
          y = pure(ir::Op::add, word, {mask(y, 0x3333'3333'3333'3333), mask(shr(y, 2), 0x3333'3333'3333'3333)});
          y = mask(pure(ir::Op::add, word, {y, shr(y, 4)}), 0x0f0f'0f0f'0f0f'0f0f);
          y = shr(pure(ir::Op::mul, word, {y, int_constant(word, 0x0101'0101'0101'0101)}), 56);
          return pure(ir::Op::iconv, i, {y});
        };
        ValueId n = ones(pure(ir::Op::iconv, word, {v}));
        if (wide == 128)
          n = pure(ir::Op::add, i, {n, ones(pure(ir::Op::iconv, word, {pure(ir::Op::lshr, u, {v, int_constant(u, 64)})}))});
        return op == ast::BuiltinOp::parityg ? pure(ir::Op::and_, i, {n, int_constant(i, 1)}) : n;
      }
      case ast::BuiltinOp::ffsg: {
        // One more than the index of the lowest set bit, or 0.
        const ValueId zero = cmp(ir::Pred::eq, u, v, 0);
        return pure(ir::Op::select, i, {zero, int_constant(i, 0), add(count(false, nonzero(u, v, zero)), 1)});
      }
      case ast::BuiltinOp::clrsbg: {
        // The bits after the sign bit that equal it: one less than the leading zeros of the
        // value with its bits flipped when negative. All of them for 0 and -1.
        const ValueId sign = pure(ir::Op::lshr, u, {v, int_constant(u, wide - 1)});
        const ValueId flipped = pure(ir::Op::xor_, u, {v, pure(ir::Op::sub, u, {int_constant(u, 0), sign})});
        const ValueId zero = cmp(ir::Pred::eq, u, flipped, 0);
        const ValueId leading = add(count(true, nonzero(u, flipped, zero)), -1);
        return add(pure(ir::Op::select, i, {zero, int_constant(i, std::int64_t(wide) - 1), leading}), -extra);
      }
      default: std::unreachable();
    }
  }

  // `__builtin_bswap16`, `__builtin_bswap32` and `__builtin_bswap64`, lowered to pure L1
  // integer shifts and masks so constant evaluation and all backends support them uniformly.
  ValueId byte_swap(ast::BuiltinOp op, ast::QualType result, At operand) {
    const ValueId v = rvalue(operand);
    if (op == ast::BuiltinOp::bswap16) {
      const ast::QualType u32 = ast::builtin(facts_.interners(), ast::Builtin::unsigned_int);
      const ValueId x = pure(ir::Op::iconv, u32, {v});
      const ValueId hi = pure(ir::Op::shl, u32, {pure(ir::Op::and_, u32, {x, int_constant(u32, 0x00ff)}), int_constant(u32, 8)});
      const ValueId lo = pure(ir::Op::and_, u32, {pure(ir::Op::lshr, u32, {x, int_constant(u32, 8)}), int_constant(u32, 0x00ff)});
      return pure(ir::Op::iconv, result, {pure(ir::Op::or_, u32, {hi, lo})});
    }
    if (op == ast::BuiltinOp::bswap32) {
      const ValueId b0 = pure(ir::Op::shl, result, {pure(ir::Op::and_, result, {v, int_constant(result, 0x0000'00ff)}), int_constant(result, 24)});
      const ValueId b1 = pure(ir::Op::shl, result, {pure(ir::Op::and_, result, {v, int_constant(result, 0x0000'ff00)}), int_constant(result, 8)});
      const ValueId b2 = pure(ir::Op::and_, result, {pure(ir::Op::lshr, result, {v, int_constant(result, 8)}), int_constant(result, 0x0000'ff00)});
      const ValueId b3 = pure(ir::Op::lshr, result, {v, int_constant(result, 24)});
      return pure(ir::Op::or_, result, {pure(ir::Op::or_, result, {b0, b1}), pure(ir::Op::or_, result, {b2, b3})});
    }
    const auto mask = [&](ValueId z, std::int64_t m) { return pure(ir::Op::and_, result, {z, int_constant(result, m)}); };
    const auto shl = [&](ValueId z, std::int64_t n) { return pure(ir::Op::shl, result, {z, int_constant(result, n)}); };
    const auto shr = [&](ValueId z, std::int64_t n) { return pure(ir::Op::lshr, result, {z, int_constant(result, n)}); };
    const ValueId x1 = pure(ir::Op::or_, result, {shl(mask(v, 0x00ff'00ff'00ff'00ff), 8), mask(shr(v, 8), 0x00ff'00ff'00ff'00ff)});
    const ValueId x2 = pure(ir::Op::or_, result, {shl(mask(x1, 0x0000'ffff'0000'ffff), 16), mask(shr(x1, 16), 0x0000'ffff'0000'ffff)});
    return pure(ir::Op::or_, result, {shl(x2, 32), shr(x2, 32)});
  }

  // `__builtin_issignaling` of a binary128 value from `bits`, its encoding: as for binary64, with
  // the high 64 bits, of which the lowest is set when any of the low 64 bits is.
  ValueId binary128_signaling(ValueId bits) {
    ast::Interners& in = facts_.interners();
    const ast::QualType wide = ast::builtin(in, ast::Builtin::unsigned_int128);
    const ast::QualType word = ast::builtin(in, ast::Builtin::unsigned_long_long);
    const ast::QualType b = facts_.bool_type();
    const ValueId high = pure(ir::Op::iconv, word, {pure(ir::Op::lshr, wide, {bits, int_constant(wide, 64)})});
    const ValueId low = pure(ir::Op::iconv, word, {bits});
    const ValueId low_set = pure(ir::Op::iconv, word, {pure(ir::Op::icmp, b, {low, int_constant(word, 0)},
                                                            {std::to_underlying(ir::Pred::ne)})});
    const ValueId magnitude = pure(ir::Op::or_, word, {pure(ir::Op::and_, word, {high, int_constant(word, 0x7fff'ffff'ffff'ffff)}), low_set});
    constexpr std::int64_t infinity = 0x7fff'0000'0000'0000, quiet = 0x0000'8000'0000'0000;
    const ValueId above = pure(ir::Op::sub, word, {magnitude, int_constant(word, infinity + 1)});
    return pure(ir::Op::icmp, b, {above, int_constant(word, quiet - 1)}, {std::to_underlying(ir::Pred::ult)});
  }

  // `__builtin_signbit` and `__builtin_issignaling` of an x87 value, from its encoding: the
  // significand (with its explicit integer bit 63) and the sign and exponent above it. As GCC
  // has it, an encoding with a nonzero exponent and a clear integer bit (a pseudo-NaN,
  // pseudo-infinity or unnormal) is signaling: x87 arithmetic rejects it as an invalid operand.
  ValueId x87_class(ast::BuiltinOp op, ValueId x) {
    ast::Interners& in = facts_.interners();
    const ast::QualType wide = ast::builtin(in, ast::Builtin::unsigned_int128);
    const ast::QualType word = ast::builtin(in, ast::Builtin::unsigned_long_long);
    const ast::QualType sword = ast::builtin(in, ast::Builtin::long_long);
    const ast::QualType b = facts_.bool_type(), i = facts_.int_type();
    const auto cmp = [&](ir::Pred p, ast::QualType t, ValueId l, std::int64_t r) {
      return pure(ir::Op::icmp, b, {l, int_constant(t, r)}, {std::to_underlying(p)});
    };
    const ValueId bits = pure(ir::Op::bit_cast, wide, {x});
    const ValueId high = pure(ir::Op::iconv, word, {pure(ir::Op::lshr, wide, {bits, int_constant(wide, 64)})});
    if (op == ast::BuiltinOp::fp_signbit) return cmp(ir::Pred::ne, word, pure(ir::Op::and_, word, {high, int_constant(word, 0x8000)}), 0);
    const ValueId exponent = pure(ir::Op::and_, word, {high, int_constant(word, 0x7fff)});
    const ValueId significand = pure(ir::Op::iconv, word, {bits});
    const auto as_int = [&](ValueId t) { return pure(ir::Op::iconv, i, {t}); };
    // A nonzero exponent with a clear integer bit.
    const ValueId invalid = pure(ir::Op::and_, i, {as_int(cmp(ir::Pred::ne, word, exponent, 0)),
                                                  as_int(cmp(ir::Pred::sge, sword, pure(ir::Op::iconv, sword, {significand}), 0))});
    // A NaN with a clear quiet bit: the fraction below the integer bit lies strictly between
    // infinity's and the first quiet NaN's.
    const ValueId fraction = pure(ir::Op::and_, word, {significand, int_constant(word, 0x7fff'ffff'ffff'ffff)});
    const ValueId below_quiet = cmp(ir::Pred::ult, word, pure(ir::Op::sub, word, {fraction, int_constant(word, 1)}),
                                    0x3fff'ffff'ffff'ffff);
    const ValueId signaling = pure(ir::Op::and_, i, {as_int(cmp(ir::Pred::eq, word, exponent, 0x7fff)), as_int(below_quiet)});
    return cmp(ir::Pred::ne, i, pure(ir::Op::or_, i, {invalid, signaling}), 0);
  }

  std::optional<ValueId> bit_cast(At a, std::optional<Place> into = {}) {
    const auto cast = get<ast::BitCast>(a);
    if (!cast.supported || (cls(cast.info.type) == TypeClass::record && !into))
      throw Unsupported{"evaluating __builtin_bit_cast with this object representation"};

    struct FieldValue {
      ast::QualType type;
      ValueId value;
      uint32_t bits;
    };
    std::vector<FieldValue> source;
    const At operand = child(a, cast.source);
    const auto from_type = info(operand).type;
    // An x87 representation is its 80-bit encoding, then padding ([bit.cast]/2); binary128 has none.
    const auto x87 = [&](ast::QualType type) {
      return cls(type) == TypeClass::floating && facts_.float_format(type) == ast::FloatFormat::x87_extended;
    };
    constexpr uint32_t x87_encoding_bits = 80;
    const bool padded_result = x87(cast.info.type), padded_source = x87(from_type);
    uint32_t source_bits = 0;
    auto add_field = [&](ast::QualType type, ValueId value) {
      // A signed integer's bits are read as its unsigned counterpart's, so that a slice of
      // them is never widened with copies of its sign ([basic.fundamental]).
      if (const IntRep rep = facts_.integer(type); rep.is_signed) {
        const ast::Builtin same = rep.width == 8    ? ast::Builtin::unsigned_char
                                  : rep.width == 16 ? ast::Builtin::unsigned_short
                                  : rep.width == 32 ? ast::Builtin::unsigned_int
                                  : rep.width == 64 ? ast::Builtin::unsigned_long_long
                                                    : ast::Builtin::unsigned_int128;
        const ast::QualType bits = ast::builtin(facts_.interners(), same);
        value = arithmetic(type, bits, value);
        type = bits;
      }
      source.push_back({type, value, facts_.integer(type).width});
      source_bits += source.back().bits;
    };
    if (cls(from_type) == TypeClass::record) {
      const Place from = is<ast::Materialize>(operand)
          ? materialize(operand, /*select_class=*/true) : lvalue(operand);
      // An array field is its elements in order.
      const auto add_object = [&](this const auto& self, const Place& p, ast::QualType type) -> void {
        if (cls(type) != TypeClass::array) {
          const bool padding = padded_result && source_bits >= x87_encoding_bits;
          return add_field(type, load(p, padding ? ir::bit(ir::Flag::bit_cast_padding) : ir::Flags{0}));
        }
        const ast::QualType element = facts_.element(type);
        for (std::uint64_t i = 0; i < facts_.bound(type); ++i)
          self(subobject(p, ir::Step::elem, uint32_t(i), element), element);
      };
      const auto owner = facts_.class_entity(from_type);
      for (uint32_t i = 0; const auto field = facts_.field_type(owner, i); ++i)
        add_object(subobject(from, ir::Step::field, i, *field), *field);
    } else if (is_wasm_pmf(from_type)) {
      auto [pv, av] = pmf_words(operand);
      add_field(pmf_ptr_word_type(), pv);
      add_field(pmf_adj_word_type(), av);
    } else if (is_wasm_pmd(from_type)) {
      add_field(pmf_adj_word_type(), pmd_word(operand));
    } else {
      ValueId value = is_lvalue(operand) ? load_glvalue(operand, from_type) : rvalue(operand);
      ast::QualType type = from_type;
      if (cls(from_type) == TypeClass::floating) {
        // Sema admits binary32, binary64, x87 and binary128 scalars: their bits are an unsigned integer's.
        const auto bits = facts_.float_bits_type(from_type, false);
        if (!bits) throw Unsupported{"evaluating __builtin_bit_cast with this object representation"};
        value = pure(ir::Op::bit_cast, *bits, {value});
        type = *bits;
      } else if (cls(from_type) == TypeClass::bool_) {
        // A `bool` source is its byte, 0 or 1.
        const ast::QualType byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
        value = arithmetic(from_type, byte, value);
        type = byte;
      } else if (cls(from_type) == TypeClass::pointer) {
        // A pointer source is its address, which is never a constant ([bit.cast]/3).
        const ast::QualType address = ast::builtin(facts_.interners(), facts_.target().size_type);
        value = pure(ir::Op::ptr_to_int, address, {value});
        type = address;
      }
      add_field(type, value);
    }

    // Each step consumes a contiguous slice of the current source field. Logical shifts
    // discard earlier bits, and conversion and left shift discard bits above the result field.
    std::size_t source_index = 0;
    uint32_t consumed = 0;
    auto result_field = [&](ast::QualType type) {
      const auto width = facts_.integer(type).width;
      ValueId result{};
      for (uint32_t written = 0; written < width;) {
        const auto& field = source[source_index];
        auto value = field.value;
        if (consumed != 0)
          value = shift(false, field.type, value, int_constant(facts_.int_type(), consumed));
        value = arithmetic(field.type, type, value);
        if (written == 0) {
          result = value;
        } else {
          value = shift(true, type, value, int_constant(facts_.int_type(), written));
          result = pure(ir::Op::or_, type, {result, value});
        }
        const auto count = std::min(width - written, field.bits - consumed);
        written += count;
        consumed += count;
        if (consumed == field.bits) {
          ++source_index;
          consumed = 0;
        }
      }
      return result;
    };

    if (!into && cls(cast.info.type) == TypeClass::floating) {
      const auto bits = facts_.float_bits_type(cast.info.type, false);
      if (!bits) throw Unsupported{"evaluating __builtin_bit_cast with this object representation"};
      return pure(ir::Op::bit_cast, cast.info.type, {result_field(*bits)});
    }
    if (!into) return result_field(cast.info.type);
    uint32_t result_bits = 0;
    const auto store_object = [&](this const auto& self, const Place& p, ast::QualType type) -> void {
      if (cls(type) != TypeClass::array) {
        result_bits += facts_.integer(type).width;
        const bool padding = padded_source && result_bits > x87_encoding_bits;
        return store(p, result_field(type), padding ? ir::bit(ir::Flag::bit_cast_padding) : ir::Flags{0});
      }
      const ast::QualType element = facts_.element(type);
      for (std::uint64_t i = 0; i < facts_.bound(type); ++i)
        self(subobject(p, ir::Step::elem, uint32_t(i), element), element);
    };
    const auto owner = facts_.class_entity(into->type);
    for (uint32_t i = 0; const auto field = facts_.field_type(owner, i); ++i)
      store_object(subobject(*into, ir::Step::field, i, *field), *field);
    return std::nullopt;
  }

  ValueId dynamic_cast_void(At a) {
    const auto cast = get<ast::DynamicCastVoid>(a);
    const At operand = child(a, cast.operand);
    const ValueId object = rvalue(operand);
    const ValueId nonnull = pure(ir::Op::tobool, facts_.bool_type(), {object});
    const auto result = cast.info.type;
    const ValueId null = constant(result, facts_.null_constant(result));
    const ir::BlockId adjust = new_block({info(operand).type}), join = new_block({result});
    cond_br(nonnull, edge(adjust, {object}), edge(join, {null}));
    enter(adjust);
    ir::Ty results[] = {vty(result)};
    ValueId operands[] = {state_, b_.param(adjust, 1)};
    const ValueId most_derived = b_.result(emit(ir::Op::rtti__most_derived_addr, results, operands));
    br(join, {most_derived});
    enter(join);
    return b_.param(join, 1);
  }

  // [expr.typeid]/3: the descriptor of the most derived object of a polymorphic glvalue, from its
  // virtual table. In `typeid(*p)`, a null `p` throws std::bad_typeid through the runtime.
  ValueId typeid_dynamic(At a) {
    const auto node = get<ast::TypeidDynamic>(a);
    const At operand = strip_parens(child(a, node.operand));
    ValueId object;
    if (is<ast::Unary>(operand) && get<ast::Unary>(operand).op == ast::UnaryOp::deref) {
      object = rvalue(child(operand, get<ast::Unary>(operand).operand));
      const ValueId nonnull = pure(ir::Op::tobool, facts_.bool_type(), {object});
      const ir::BlockId null = new_block(), valid = new_block();
      cond_br(nonnull, edge(valid), edge(null));
      enter(null);
      call_fn(node.bad_typeid, ast::builtin(facts_.interners(), ast::Builtin::void_), {});
      emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::not_constexpr));
      enter(valid);
    } else {
      object = lvalue(child(a, node.operand)).ptr;
    }
    const ir::Ty results[] = {vty(facts_.pointer_to(node.info.type))};
    const ValueId operands[] = {state_, object};
    return b_.result(emit(ir::Op::rtti__typeid, results, operands));
  }

  // These expressions produce null in both evaluation modes. Their operands still
  // need evaluating, for example when a call supplies a std::nullptr_t result.
  bool known_null_pointer(At a) {
    a = strip_parens(a);
    if (is<ast::ValueInit>(a)) return true;
    if (is<ast::Literal>(a)) return in_.values.is<ast::VNullptr>(get<ast::Literal>(a).value);
    if (!is<ast::ImplicitConversion>(a)) return false;
    const auto c = get<ast::ImplicitConversion>(a);
    if (c.conversion == ast::ConversionKind::null_pointer) return true;
    return (c.conversion == ast::ConversionKind::qualification || c.conversion == ast::ConversionKind::pointer) &&
           known_null_pointer(child(a, c.operand));
  }

  // `__dynamic_cast(object, source RTTI, target RTTI, hint)` (Itanium C++ ABI §2.9.7): the target
  // object's address, or null.
  ValueId dynamic_cast_call(const ast::DynamicCastPointer& cast, ValueId object) {
    auto& in = facts_.interners();
    const auto opaque = facts_.pointer_to(ast::builtin(in, ast::Builtin::void_, ast::Cv::const_));
    const auto result_pointer = facts_.pointer_to(ast::builtin(in, ast::Builtin::void_));
    const auto rtti_pointer = facts_.pointer_to(ast::builtin(in, ast::Builtin::unsigned_char));
    const auto erase_type = [&](ValueId pointer) {
      return pure(ir::Op::ptr_cast, opaque, {pointer}, {word(ty(opaque))});
    };
    const auto rtti = [&](ast::EntityId entity) {
      return erase_type(pure(ir::Op::global, rtti_pointer, {}, {word(entity)}));
    };
    // The runtime takes the original subobject address, including secondary subobjects.
    const ValueId args[] = {erase_type(object), rtti(cast.source_rtti), rtti(cast.target_rtti),
                            int_constant(facts_.ptrdiff_type(), cast.hint)};
    return *call_fn(cast.runtime, result_pointer, args);
  }

  ValueId dynamic_cast_pointer(At a) {
    const auto cast = get<ast::DynamicCastPointer>(a);
    const At operand = child(a, cast.operand);
    const ValueId object = rvalue(operand);
    const auto result = cast.info.type;
    const ValueId null = constant(result, facts_.null_constant(result));
    if (known_null_pointer(operand)) return null;

    const ValueId nonnull = pure(ir::Op::tobool, facts_.bool_type(), {object});
    const ir::BlockId runtime = new_block({info(operand).type}), join = new_block({result});
    cond_br(nonnull, edge(runtime, {object}), edge(join, {null}));
    enter(runtime);
    const ValueId address = dynamic_cast_call(cast, b_.param(runtime, 1));
    const ValueId adjusted = pure(ir::Op::ptr_cast, result, {address}, {word(ty(result))});
    br(join, {adjusted});
    enter(join);
    return b_.param(join, 1);
  }

  // [expr.dynamic.cast]/9: a cast to a reference that fails throws std::bad_cast through the
  // runtime (`__cxa_bad_cast`, Itanium C++ ABI §3.4). The result is the target object's address.
  ValueId dynamic_cast_reference(At a) {
    const auto reference = get<ast::DynamicCastReference>(a);
    const At inner = child(a, reference.cast);
    const auto cast = get<ast::DynamicCastPointer>(inner);
    // The operand's address is never null.
    const ValueId address = dynamic_cast_call(cast, rvalue(child(inner, cast.operand)));
    const ValueId nonnull = pure(ir::Op::tobool, facts_.bool_type(), {address});
    const ir::BlockId failed = new_block(), found = new_block();
    cond_br(nonnull, edge(found), edge(failed));
    enter(failed);
    call_fn(reference.bad_cast, ast::builtin(facts_.interners(), ast::Builtin::void_), {});
    emit(ir::Op::unreachable, {}, {}, {}, ir::bit(ir::Flag::not_constexpr));
    enter(found);
    const auto result = cast.info.type;
    return pure(ir::Op::ptr_cast, result, {address}, {word(ty(result))});
  }

  ValueId string_length(ast::QualType size, ast::QualType pointer, ValueId start) {
    ast::QualType element = facts_.pointee(pointer);
    ir::BlockId head = new_block({pointer, size}), advance = new_block(), done = new_block({size});
    br(head, {start, int_constant(size, 0)});
    enter(head);
    ValueId current = b_.param(head, 1), length = b_.param(head, 2);
    ValueId byte = load({current, element}, ir::bit(ir::Flag::call_body));
    ValueId zero = pure(ir::Op::icmp, facts_.bool_type(), {byte, int_constant(element, 0)}, {word(ir::Pred::eq)});
    cond_br(zero, edge(done, {length}), edge(advance));
    enter(advance);
    ValueId one = int_constant(size, 1);
    ValueId next = pure(ir::Op::ptr_add, pointer, {current, one}, {word(ty(element))});
    br(head, {next, pure(ir::Op::add, size, {length, one})});
    enter(done);
    return b_.param(done, 1);
  }

  std::optional<ValueId> variadic_builtin(At a) {
    auto builtin = get<ast::VariadicBuiltin>(a);
    auto args = ast_.children(builtin.args);
    ValueId cursor[] = {rvalue(child(a, args[0]))};
    switch (builtin.op) {
      case ast::VaOp::start:
        stateful(ir::Op::va_start, {}, cursor);
        return std::nullopt;
      case ast::VaOp::arg: {
        if (cls(builtin.info.type) == TypeClass::record || is_complex(builtin.info.type)) {
          ir::Ty result[] = {vty(facts_.pointer_to(builtin.info.type))};
          return b_.result(stateful(ir::Op::va_arg, result, cursor, {}, ir::bit(ir::Flag::in_place)), 1);
        }
        ir::Ty result[] = {vty(builtin.info.type)};
        return b_.result(stateful(ir::Op::va_arg, result, cursor), 1);
      }
      case ast::VaOp::copy: {
        ValueId operands[] = {cursor[0], rvalue(child(a, args[1]))};
        stateful(ir::Op::va_copy, {}, operands);
        return std::nullopt;
      }
      case ast::VaOp::end:
        stateful(ir::Op::va_end, {}, cursor);
        return std::nullopt;
    }
    std::unreachable();
  }

  // A scalar default's receiver is represented only by its initialized field values.
  // Recognize side-effect-free designators of that receiver's own non-reference fields.
  std::optional<uint32_t> default_field(At operand) {
    const auto owner = fn_.initialized_fields.owner;
    if (owner == ast::EntityId::none || this_) return std::nullopt;
    operand = strip_parens(operand);
    if (!is<ast::Member>(operand)) return std::nullopt;
    const auto member = get<ast::Member>(operand);
    if (member.reference) return std::nullopt;
    At receiver = strip_parens(child(operand, member.object));
    if (!member.arrow) {
      if (!is<ast::Unary>(receiver)) return std::nullopt;
      const auto dereference = get<ast::Unary>(receiver);
      if (dereference.op != ast::UnaryOp::deref) return std::nullopt;
      receiver = strip_parens(child(receiver, dereference.operand));
    }
    if (!is<ast::This>(receiver) || facts_.class_entity(facts_.pointee(info(receiver).type)) != owner)
      return std::nullopt;
    return member.field;
  }

  ValueId load_glvalue(At operand, ast::QualType type) {
    if (fn_.initialized_fields.owner != ast::EntityId::none && !this_) {
      operand = strip_parens(operand);
      // The conversion reads only the glvalue selected by the conditional. Join the
      // values from that read, so neither arm needs an address for any initialized field.
      const auto kind = cls(type);
      if (kind == TypeClass::integer || kind == TypeClass::bool_) {
        if (is<ast::Conditional>(operand))
          return *conditional(operand, false, type).value;
        if (is<ast::OrderedBinary>(operand)) {
          const auto binary = get<ast::OrderedBinary>(operand);
          if (binary.op == ast::OrderedOp::comma) {
            discard(child(operand, binary.lhs));
            return load_glvalue(child(operand, binary.rhs), type);
          }
        }
      }
      if (auto field = default_field(operand)) {
        const auto values = fn_.initialized_fields.values;
        if (*field < values.size()) return constant(type, values[*field]);
        // This field's initialization has not completed. Let a read fail only if it executes.
        return load(begin_object(type, ir::Init::indeterminate));
      }
    }
    return load(lvalue(operand));
  }

  std::optional<ValueId> conversion(At a) {
    auto c = get<ast::ImplicitConversion>(a);
    ast::QualType t = c.info.type;
    At from = child(a, c.operand);
    switch (c.conversion) {
      case ast::ConversionKind::lvalue_to_rvalue: {
        if (!is_nullptr(t)) return load_glvalue(from, t);
        Place p = lvalue(from);
        // [conv.lval]: a std::nullptr_t glvalue is evaluated without accessing its object.
        ir::Ty result[] = {vty(t)};
        ValueId operands[] = {state_, p.ptr};
        return b_.result(emit(ir::Op::nullptr_value, result, operands));
      }
      case ast::ConversionKind::function_to_pointer: return lvalue(from).ptr;
      case ast::ConversionKind::integral:
      case ast::ConversionKind::floating:
      case ast::ConversionKind::floating_integral: return arithmetic(info(from).type, t, rvalue(from));
      case ast::ConversionKind::pointer_to_integral: return pure(ir::Op::ptr_to_int, t, {rvalue(from)});
      case ast::ConversionKind::integral_to_pointer: return pure(ir::Op::int_to_ptr, t, {rvalue(from)});
      case ast::ConversionKind::reinterpret: return pure(ir::Op::ptr_reinterpret, t, {rvalue(from)}, {word(ty(t))});
      case ast::ConversionKind::real_to_complex: unsupported(a, "as a scalar");
      case ast::ConversionKind::boolean:
        if (is_wasm_pmf(info(from).type)) {
          auto [pv, av] = pmf_words(from);
          return pmf_nonnull(pv, av);
        }
        if (is_wasm_pmd(info(from).type)) {
          const ValueId off = pmd_word(from);
          return pure(ir::Op::icmp, t, {off, int_constant(pmf_adj_word_type(), -1)},
                      {std::to_underlying(ir::Pred::ne)});
        }
        return pure(ir::Op::tobool, t, {rvalue(from)});
      case ast::ConversionKind::array_to_pointer: {
        Place arr = lvalue(from);
        ast::QualType elem = facts_.element(arr.type);
        std::uint64_t path[] = {1, ir::encode({ir::Step::elem, 0})};
        return pure(ir::Op::ptr_member, t, {arr.ptr}, {word(ty(elem)), path[0], path[1]});
      }
      case ast::ConversionKind::pointer:
      case ast::ConversionKind::qualification: {
        ValueId v = rvalue(from);
        if (same_type(info(from).type, t)) return v;
        return pure(ir::Op::ptr_cast, t, {v}, {word(ty(t))});
      }
      case ast::ConversionKind::derived_to_base: {
        // A pointer to a derived class's object to its direct base's ([conv.ptr]/3): the base
        // subobject's address, a null pointer to a null pointer.
        ValueId v = rvalue(from);
        ast::QualType b = facts_.pointee(t);
        ast::QualType ft = info(from).type;
        if (const auto index = facts_.virtual_base_index(facts_.class_entity(facts_.pointee(ft)), c.function)) {
          // Only a non-null pointer has a table to read the virtual base's offset from.
          ValueId null = pure(ir::Op::ptr_cmp, facts_.bool_type(), {v, constant(ft, facts_.null_constant(ft))},
                              {std::to_underlying(ir::Pred::eq)});
          ir::BlockId nonnull = new_block(), join = new_block({t});
          cond_br(null, edge(join, {constant(t, facts_.null_constant(t))}), edge(nonnull));
          enter(nonnull);
          br(join, {virtual_base_address(a, v, t, *index)});
          enter(join);
          return b_.param(join, 1);
        }
        std::uint64_t path[] = {1, ir::encode({ir::Step::base, std::to_underlying(c.function)})};
        ValueId moved = pure(ir::Op::ptr_member, t, {v}, {word(ty(b)), path[0], path[1]});
        ValueId null = pure(ir::Op::ptr_cmp, ast::builtin(facts_.interners(), ast::Builtin::bool_), {v, constant(ft, facts_.null_constant(ft))},
                            {std::to_underlying(ir::Pred::eq)});
        return pure(ir::Op::select, t, {null, constant(t, facts_.null_constant(t)), moved});
      }
      case ast::ConversionKind::base_to_derived: return derived_address(a, facts_.pointee(t), /*pointer=*/true);
      case ast::ConversionKind::to_void:
        discard(from);
        return std::nullopt;
      case ast::ConversionKind::null_pointer:
        // [conv.ptr]: a std::nullptr_t operand is evaluated even though the result is known.
        if (is_nullptr(info(from).type)) discard(from);
        return constant(t, facts_.null_constant(t));
      default: unsupported(a, "of this conversion kind");
    }
  }

  // An arithmetic conversion of `v` from `from` to `to` ([conv.integral], [conv.double],
  // [conv.fpprom], [conv.fpint]); bool counts as an integer here, and conversions to bool are
  // `tobool`.
  ValueId arithmetic(ast::QualType from, ast::QualType to, ValueId v) {
    if (same_type(from, to)) return v;
    bool ff = cls(from) == TypeClass::floating, tf = cls(to) == TypeClass::floating;
    if (ff && cls(to) == TypeClass::bool_) return pure(ir::Op::tobool, to, {v});
    return pure(ff && tf ? ir::Op::fconv : ff ? ir::Op::f2i : tf ? ir::Op::i2f : ir::Op::iconv, to, {v});
  }

  // `x + 1` or `x - 1` of `x`'s type, for `++` and `--` ([expr.pre.incr], [expr.post.incr]): the
  // arithmetic is done in the promoted type, so a narrow type wraps through the conversion back.
  ValueId step(ast::QualType t, ValueId old, bool inc, std::uint8_t bit_width) {
    if (cls(t) == TypeClass::pointer) {
      ValueId one = int_constant(facts_.int_type(), inc ? 1 : -1);
      return pure(ir::Op::ptr_add, t, {old, one}, {word(ty(facts_.pointee(t)))});
    }
    if (cls(t) == TypeClass::floating)
      return pure(inc ? ir::Op::fadd : ir::Op::fsub, t, {old, float_constant(t, 1.0)});
    const bool boolean = cls(t) == TypeClass::bool_;
    if (!boolean && cls(t) != TypeClass::integer) throw Unsupported{"++ or -- of a non-integer type"};
    ast::QualType p = facts_.promoted(t, bit_width);
    ValueId v = same_type(p, t) ? old : pure(ir::Op::iconv, p, {old});
    ValueId r = arith(inc ? ast::BinaryOp::add : ast::BinaryOp::sub, p, v, int_constant(p, 1));
    // For C bool, both 2 and -1 convert to true (N3096 §6.3.1.2/1).
    if (boolean) return pure(ir::Op::tobool, t, {r});
    return same_type(p, t) ? r : pure(ir::Op::iconv, t, {r});
  }

  // N3096 §§6.3.1.3, 6.5.3.1, 6.5.16. The C result is the value after
  // storage conversion. Keep the low bits, then extend at the
  // declared signedness. This neither rereads nor reevaluates lhs.
  ValueId stored_value(Place destination, At lhs, ValueId value) {
    if (destination.bit_field) {
      const auto width = info(lhs).bit_width;
      const auto bits = facts_.integer(destination.type).width;
      if (width && width < bits) {
        const auto amount = int_constant(destination.type, bits - width);
        value = pure(ir::Op::shl, destination.type, {value, amount});
        value = pure(is_signed(destination.type) ? ir::Op::ashr : ir::Op::lshr, destination.type, {value, amount});
      }
    }
    return value;
  }

  // C++ prefix designates the object. C prefix yields its new value and
  // postfix yields the old value (N3096 §§6.5.3.1, 6.5.2.4). Evaluate once.
  struct Update {
    Place place;
    ValueId old;
    ValueId next;
  };

  Update unary_update(At operand, ast::UnaryOp op) {
    const Place p = lvalue(operand);
    const ValueId old = load(p);
    const bool inc = op == ast::UnaryOp::pre_inc || op == ast::UnaryOp::post_inc;
    const ValueId next = step(p.type, old, inc, info(operand).bit_width);
    store(p, next);
    return {p, old, next};
  }

  std::optional<ValueId> unary(At a) {
    auto u = get<ast::Unary>(a);
    ast::QualType t = u.info.type;
    At o = child(a, u.operand);
    switch (u.op) {
      case ast::UnaryOp::real_part:
      case ast::UnaryOp::imag_part:
        if (is_complex(info(o).type)) {
          auto [re, im] = complex_parts(o);
          return u.op == ast::UnaryOp::real_part ? re : im;
        }
        return u.op == ast::UnaryOp::real_part ? rvalue(o) : zero(t);
      case ast::UnaryOp::plus: return rvalue(o);
      case ast::UnaryOp::minus: {
        ValueId v = rvalue(o);
        if (cls(t) == TypeClass::floating) return pure(ir::Op::fneg, t, {v});
        return pure(ir::Op::neg, t, {v}, {}, is_signed(t) ? ir::bit(ir::Flag::nsw) : 0);
      }
      case ast::UnaryOp::not_: return pure(ir::Op::xor_, t, {rvalue(o), int_constant(t, 1)});
      case ast::UnaryOp::compl_: return pure(ir::Op::xor_, t, {rvalue(o), int_constant(t, -1)});
      case ast::UnaryOp::address_of: return address(o);
      case ast::UnaryOp::pre_inc:
      case ast::UnaryOp::pre_dec: {
        const auto updated = unary_update(o, u.op);
        return stored_value(updated.place, o, updated.next);
      }
      case ast::UnaryOp::post_inc:
      case ast::UnaryOp::post_dec: return unary_update(o, u.op).old;
      default: unsupported(a, "as a prvalue");
    }
  }

  // An arithmetic or bitwise operation on two values of the computation type `t`.
  ValueId arith(ast::BinaryOp op, ast::QualType t, ValueId x, ValueId y) {
    if (cls(t) == TypeClass::floating) {
      switch (op) {
        case ast::BinaryOp::add: return pure(ir::Op::fadd, t, {x, y});
        case ast::BinaryOp::sub: return pure(ir::Op::fsub, t, {x, y});
        case ast::BinaryOp::mul: return pure(ir::Op::fmul, t, {x, y});
        case ast::BinaryOp::div: return pure(ir::Op::fdiv, t, {x, y});
        default: throw Unsupported{"this floating-point operator"};
      }
    }
    bool s = is_signed(t);
    ir::Flags nsw = s ? ir::bit(ir::Flag::nsw) : 0;
    switch (op) {
      case ast::BinaryOp::add: return pure(ir::Op::add, t, {x, y}, {}, nsw);
      case ast::BinaryOp::sub: return pure(ir::Op::sub, t, {x, y}, {}, nsw);
      case ast::BinaryOp::mul: return pure(ir::Op::mul, t, {x, y}, {}, nsw);
      case ast::BinaryOp::div: return pure(s ? ir::Op::sdiv : ir::Op::udiv, t, {x, y});
      case ast::BinaryOp::rem: return pure(s ? ir::Op::srem : ir::Op::urem, t, {x, y});
      case ast::BinaryOp::bit_and: return pure(ir::Op::and_, t, {x, y});
      case ast::BinaryOp::bit_or: return pure(ir::Op::or_, t, {x, y});
      case ast::BinaryOp::bit_xor: return pure(ir::Op::xor_, t, {x, y});
      default: throw Unsupported{"this arithmetic operator"};
    }
  }
  ir::Flags c_left_shift_flags(ast::QualType t) {
    if (!is_signed(t)) return 0;
    // Clang 23 permits the sign bit in a C integer constant expression
    // if the product fits the corresponding unsigned type (#3505, #3574).
    // Counts and negative inputs keep the same checks in every profile.
    const auto overflow = fn_.thunk && fn_.compatibility == ast::Compatibility::clang
                              ? ir::Flag::nuw : ir::Flag::nsw;
    return ir::bit(overflow) | ir::bit(ir::Flag::nonnegative_lhs);
  }

  // `x << y` and `x >> y` in the promoted type of `x` ([expr.shift]); `y` keeps its own type.
  ValueId shift(bool left, ast::QualType t, ValueId x, ValueId y, ir::Flags left_flags = 0) {
    if (left) return pure(ir::Op::shl, t, {x, y}, {}, left_flags);
    return pure(is_signed(t) ? ir::Op::ashr : ir::Op::lshr, t, {x, y});
  }

  // Pointer arithmetic ([expr.add]): pointer ± integer, integer + pointer, pointer - pointer.
  ValueId pointer_arith(ast::BinaryOp op, ast::QualType t, ast::QualType l, ValueId x, ast::QualType r, ValueId y) {
    bool lp = cls(l) == TypeClass::pointer, rp = cls(r) == TypeClass::pointer;
    if (lp && rp) return pure(ir::Op::ptr_diff, t, {x, y}, {word(ty(facts_.pointee(l)))});
    ValueId p = lp ? x : y, i = lp ? y : x;
    ast::QualType it = lp ? r : l;
    if (op == ast::BinaryOp::sub) i = negated_index(it, i);
    return pure(ir::Op::ptr_add, t, {p, i}, {word(ty(facts_.pointee(t)))});
  }
  // `-j` for `P - j` ([expr.add]), in `ptrdiff_t`: negating in `j`'s own type would turn an
  // unsigned `j` into a huge positive index. No `nsw`: [expr.add] defines `P - j` whenever the
  // result is in the array, and only a `j` that no array can satisfy overflows.
  ValueId negated_index(ast::QualType it, ValueId i) {
    ast::QualType d = facts_.ptrdiff_type();
    if (!same_type(it, d)) i = pure(ir::Op::iconv, d, {i});
    return pure(ir::Op::neg, d, {i});
  }

  std::optional<ValueId> binary(At a) {
    auto bn = get<ast::Binary>(a);
    At l = child(a, bn.lhs), r = child(a, bn.rhs);
    if ((bn.op == ast::BinaryOp::eq || bn.op == ast::BinaryOp::ne) &&
        (is_wasm_pmf(info(l).type) || is_wasm_pmf(info(r).type))) {
      auto [ap, aa] = pmf_words(l);
      auto [bp, ba] = pmf_words(r);
      const ast::QualType bt = bn.info.type;
      const ValueId a_nz = pmf_nonnull(ap, aa), b_nz = pmf_nonnull(bp, ba);
      const ValueId one = int_constant(bt, 1);
      const ValueId a_null = pure(ir::Op::xor_, bt, {a_nz, one});
      const ValueId b_null = pure(ir::Op::xor_, bt, {b_nz, one});
      const ValueId both_null = pure(ir::Op::and_, bt, {a_null, b_null});
      const ValueId ptr_eq = pure(ir::Op::icmp, bt, {ap, bp}, {std::to_underlying(ir::Pred::eq)});
      const ValueId adj_eq = pure(ir::Op::icmp, bt, {aa, ba}, {std::to_underlying(ir::Pred::eq)});
      const ValueId both_eq = pure(ir::Op::and_, bt, {pure(ir::Op::and_, bt, {a_nz, b_nz}),
                                                       pure(ir::Op::and_, bt, {ptr_eq, adj_eq})});
      const ValueId eq_res = pure(ir::Op::or_, bt, {both_null, both_eq});
      return bn.op == ast::BinaryOp::eq ? eq_res : pure(ir::Op::xor_, bt, {eq_res, one});
    }
    if ((bn.op == ast::BinaryOp::eq || bn.op == ast::BinaryOp::ne) &&
        (is_wasm_pmd(info(l).type) || is_wasm_pmd(info(r).type))) {
      const ValueId a_off = pmd_word(l);
      const ValueId b_off = pmd_word(r);
      const ir::Pred p = bn.op == ast::BinaryOp::eq ? ir::Pred::eq : ir::Pred::ne;
      return pure(ir::Op::icmp, bn.info.type, {a_off, b_off}, {std::to_underlying(p)});
    }
    if ((bn.op == ast::BinaryOp::eq || bn.op == ast::BinaryOp::ne) &&
        (is_complex(info(l).type) || is_complex(info(r).type))) {
      auto [ar, ai] = complex_parts(l);
      auto [br, bi] = complex_parts(r);
      const ast::QualType bt = bn.info.type;
      const ValueId re_eq = pure(ir::Op::fcmp, bt, {ar, br}, {std::to_underlying(ir::Pred::eq)});
      const ValueId im_eq = pure(ir::Op::fcmp, bt, {ai, bi}, {std::to_underlying(ir::Pred::eq)});
      const ValueId eq_res = pure(ir::Op::and_, bt, {re_eq, im_eq});
      return bn.op == ast::BinaryOp::eq ? eq_res : pure(ir::Op::xor_, bt, {eq_res, int_constant(bt, 1)});
    }
    ValueId x{}, y{};
    unsequenced(std::array{l, r}, [&](std::size_t i, At o) { (i ? y : x) = rvalue(o); });
    ast::QualType t = bn.info.type, ot = info(l).type;
    using enum ast::BinaryOp;
    // [expr.eq]: two std::nullptr_t values compare equal after both operands are evaluated.
    if ((bn.op == eq || bn.op == ne) && is_nullptr(ot) && is_nullptr(info(r).type))
      return int_constant(t, bn.op == eq);
    switch (bn.op) {
      // Ordinary C shifts use these unsequenced operators. Signed left
      // shift requires a nonnegative left operand and a representable result.
      case shl: case shr: return shift(bn.op == shl, t, x, y, c_left_shift_flags(t));
      case lt: case gt: case le: case ge: case eq: case ne: {
        if (cls(ot) == TypeClass::pointer) {
          ir::Pred p = bn.op == lt ? ir::Pred::lt : bn.op == gt ? ir::Pred::gt : bn.op == le ? ir::Pred::le
                     : bn.op == ge ? ir::Pred::ge : bn.op == eq ? ir::Pred::eq : ir::Pred::ne;
          return pure(ir::Op::ptr_cmp, t, {x, y}, {std::to_underlying(p)});
        }
        if (cls(ot) == TypeClass::floating) {
          // [expr.rel], [expr.eq]: ordered, so false when either is a NaN; `!=` is true then.
          ir::Pred p = bn.op == lt ? ir::Pred::lt : bn.op == gt ? ir::Pred::gt : bn.op == le ? ir::Pred::le
                     : bn.op == ge ? ir::Pred::ge : bn.op == eq ? ir::Pred::eq : ir::Pred::ne;
          return pure(ir::Op::fcmp, t, {x, y}, {std::to_underlying(p)});
        }
        bool s = is_signed(ot);
        ir::Pred p = bn.op == eq ? ir::Pred::eq : bn.op == ne ? ir::Pred::ne
                   : bn.op == lt ? (s ? ir::Pred::slt : ir::Pred::ult)
                   : bn.op == gt ? (s ? ir::Pred::sgt : ir::Pred::ugt)
                   : bn.op == le ? (s ? ir::Pred::sle : ir::Pred::ule)
                                 : (s ? ir::Pred::sge : ir::Pred::uge);
        return pure(ir::Op::icmp, t, {x, y}, {std::to_underlying(p)});
      }
      case add: case sub:
        if (cls(t) == TypeClass::pointer || cls(ot) == TypeClass::pointer)
          return pointer_arith(bn.op, t, info(l).type, x, info(r).type, y);
        return arith(bn.op, t, x, y);
      default: return arith(bn.op, t, x, y);
    }
  }

  std::optional<ValueId> ordered(At a) {
    auto o = get<ast::OrderedBinary>(a);
    At l = child(a, o.lhs), r = child(a, o.rhs);
    ast::QualType t = o.info.type;
    switch (o.op) {
      case ast::OrderedOp::shl:
      case ast::OrderedOp::shr: {
        ValueId x = rvalue(l);
        ValueId y = rvalue(r);
        return shift(o.op == ast::OrderedOp::shl, t, x, y);
      }
      case ast::OrderedOp::logical_and:
      case ast::OrderedOp::logical_or: {
        // [expr.log.and], [expr.log.or]: the right operand is evaluated only if the left one does
        // not decide; the join receives whichever decided.
        bool is_and = o.op == ast::OrderedOp::logical_and;
        ValueId x = rvalue(l);
        const auto rhs = new_block();
        ArmExit left{block_, state_, x};
        ++branches_;
        ArmExit arms[] = {std::move(left), evaluate_arm(rhs, [&] { return rvalue(r); })};
        --branches_;
        return join_arms(arms, t, ShortCircuit{rhs, is_and});
      }
      case ast::OrderedOp::comma:
        discard(l);
        return rvalue_or_void(r);
      default: unsupported(a, "pointer-to-member access");
    }
  }

  struct EvaluatedCallArguments {
    std::vector<ValueId> values;
    std::uint32_t byval = 0;
  };

  ValueId new_object(At a) {
    auto n = get<ast::NewObject>(a);
    At init = child(a, n.init);
    ast::QualType p = n.info.type;
    ast::QualType t = facts_.pointee(p);
    if constexpr (F::evaluating_constants) {
      // [expr.const.core]: a non-placement scalar new-expression omits the call
      // to the selected replaceable allocator during constant evaluation.
      if (!n.placement && cls(t) != TypeClass::record) {
        Place object = begin_object(t, ir::Init::indeterminate, ir::Storage::dynamic);
        initialize(object, init, false);
        begin_lifetime(object);
        return object.ptr;
      }
    }
    // The initialization may throw, and [expr.new]/28 then calls the deallocation function: an
    // `Obligation` while the object is initialized, in a frame with landing pads (#1932, #1135).
    // Elsewhere the frame has no unwind information, so such an exception terminates the
    // program there, before a caller could observe the unreleased storage.
    const At allocation = child(a, n.allocation);
    // A placement deallocation function takes the storage and the new-placement's arguments,
    // the values the allocation call received, each evaluated once ([expr.new]/32).
    // Argument objects stay alive until the full-expression or its unwind cleanup.
    const bool placement_release = n.placement && !n.reuses_storage && n.deallocation != ast::EntityId::none &&
                                   !fn_.thunk && recording();
    EvaluatedCallArguments placement_args;
    ValueId storage;
    if (placement_release) {
      if (!is<ast::Call>(allocation)) unsupported(allocation, "as an allocation");
      Position here(*this, allocation.offset);
      storage = *call(allocation, std::nullopt, &placement_args);
    } else {
      storage = rvalue(allocation);
    }
    if (n.reuses_storage) {
      ValueId objects[] = {storage};
      std::uint64_t types[] = {word(ty(facts_.pointee(p)))};
      stateful(ir::Op::obj__reuse, {}, objects, types);
    }
    ValueId object = pure(ir::Op::ptr_cast, p, {storage}, {word(ty(p))});
    // Evaluation stops at an ordinary allocator or at storage reuse. A namespace-scope
    // initializer can then fall back to runtime without evaluating the new-initializer.
    if (fn_.thunk) return object;
    // [expr.new]/20: an allocation function with a non-throwing exception specification reports
    // failure by returning null; the object is then not initialized and the result is null.
    std::optional<ir::BlockId> join;
    if (!n.reuses_storage && !allocation_may_throw(allocation)) {
      const ir::BlockId body = new_block();
      join = new_block({p});
      cond_br(pure(ir::Op::tobool, facts_.bool_type(), {object}), edge(body), edge(*join, {object}));
      enter(body);
    }
    // [dcl.init.general]/9: value-initialization zero-initializes a class object before any
    // constructor runs, and the allocated storage is not zero. Copy a zero object into it.
    // Zero it in place: a zero temporary would put the whole object on the stack.
    const bool zeroed = cls(t) == TypeClass::record && value_initializes(init);
    if (zeroed) zero_bytes(storage, allocated_size(child(a, n.allocation)));
    {
      Obligation allocated(*this);
      // The usual function takes the size; a placement form's takes the placement arguments (#1135).
      if (!n.placement && n.deallocation != ast::EntityId::none && recording()) {
        const At call = child(a, n.allocation);
        const auto call_args = ast_.children(get<ast::Call>(call).args);
        const At size = child(call, call_args.front());
        // A new-extended alignment: the aligned function takes the allocation's alignment.
        if (n.release == ast::UsualRelease::aligned) {
          if (call_args.size() != 2) unsupported(call, "as an aligned allocation");
          const ValueId args[] = {storage, rvalue(child(call, call_args[1]))};
          allocated.release(n.deallocation, args);
        } else {
          const ValueId args[] = {storage, int_constant(info(size).type, std::int64_t(allocated_size(call)))};
          allocated.release(n.deallocation, std::span(args, n.release == ast::UsualRelease::sized ? 2 : 1));
        }
      } else if (placement_release && placement_args.values.size() > 1) {
        // The allocation's first argument is the size; the deallocation's is the storage.
        placement_args.values.front() = storage;
        allocated.release(n.deallocation, placement_args.values, placement_args.byval);
      }
      initialize({object, t}, init, zeroed);
    }
    ValueId objects[] = {object};
    std::uint64_t types[] = {word(ty(t))};
    stateful(ir::Op::obj__begin, {}, objects, types);
    if (!join) return object;
    br(*join, {object});
    enter(*join);
    return b_.param(*join, 1);
  }

  // Whether a new-expression's allocation call, `allocation`, may throw: false for an allocation
  // function with a non-throwing exception specification ([expr.new]/20).
  bool allocation_may_throw(At allocation) {
    if (!is<ast::Call>(allocation)) unsupported(allocation, "as an allocation");
    return potentially_throwing_type(info(child(allocation, get<ast::Call>(allocation).callee)).type);
  }

  // The byte count a new-expression passes to its allocation function: sema's `sizeof(T)`.
  std::uint64_t allocated_size(At allocation) {
    if (!is<ast::Call>(allocation)) unsupported(allocation, "as an allocation");
    const auto args = ast_.children(get<ast::Call>(allocation).args);
    At size = args.empty() ? At{} : strip_parens(child(allocation, args.front()));
    if (args.empty() || !is<ast::Literal>(size) || !in_.values.is<ast::VInt>(get<ast::Literal>(size).value))
      unsupported(allocation, "with a computed size");
    return in_.values.get<ast::VInt>(get<ast::Literal>(size).value).bits.lo;
  }
  // Stores zero to each of `count` bytes from `storage`, in a loop.
  void zero_bytes(ValueId storage, std::uint64_t count) {
    zero_bytes(storage, int_constant(facts_.ptrdiff_type(), std::int64_t(count)), ir::Pred::slt);
  }
  // The same for a computed count of type `index_type`, compared with `below`.
  void zero_bytes(ValueId storage, ValueId end, ir::Pred below, std::optional<ast::QualType> count_type = std::nullopt) {
    const auto byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const auto bytes = facts_.pointer_to(byte);
    const ValueId first = pure(ir::Op::ptr_cast, bytes, {storage}, {word(ty(bytes))});
    const ast::QualType index_type = count_type.value_or(facts_.ptrdiff_type());
    ir::BlockId head = new_block({index_type}), body = new_block(), done = new_block();
    br(head, {int_constant(index_type, 0)});
    enter(head);
    const ValueId index = b_.param(head, 1);
    cond_br(pure(ir::Op::icmp, facts_.bool_type(), {index, end}, {std::to_underlying(below)}), edge(body), edge(done));
    enter(body);
    store({pure(ir::Op::ptr_add, bytes, {first, index}, {word(ty(byte))}), byte}, zero(byte));
    br(head, {arith(ast::BinaryOp::add, index_type, index, int_constant(index_type, 1))});
    enter(done);
  }

  ValueId new_array(At a) {
    const auto n = get<ast::NewArray>(a);
    if (n.allocation.id == ast::NodeId::none) throw Unsupported{"array allocation"};
    if (fn_.thunk) unsupported(a, "in constant evaluation");
    // The allocation call's first argument is the element size; the others are the
    // new-placement's, each evaluated once after the bound.
    const At allocation = child(a, n.allocation);
    const auto call = get<ast::Call>(allocation);
    const auto written = ast_.children(call.args);
    const At size_argument = strip_parens(child(allocation, written.front()));
    if (!is<ast::Literal>(size_argument) || !in_.values.is<ast::VInt>(get<ast::Literal>(size_argument).value))
      unsupported(allocation, "with a computed element size");
    // [expr.new]/9: the bound, then the allocation of bound × sizeof(T) bytes. A product past
    // SIZE_MAX asks for SIZE_MAX bytes, which the allocator cannot provide. Sema folded a bound
    // of literal arithmetic, and its product is within the limit it checked.
    const At bound = child(a, n.bound);
    const ast::QualType size_type = info(bound).type;
    const std::uint64_t element = in_.values.get<ast::VInt>(get<ast::Literal>(size_argument).value).bits.lo;
    ValueId count_val{};
    ValueId bytes;
    if (is<ast::Literal>(bound) && in_.values.is<ast::VInt>(get<ast::Literal>(bound).value)) {
      const std::uint64_t n_elems = in_.values.get<ast::VInt>(get<ast::Literal>(bound).value).bits.lo;
      count_val = int_constant(size_type, std::int64_t(n_elems));
      bytes = int_constant(size_type, std::int64_t(n_elems * element));
    } else {
      count_val = rvalue(bound);
      const std::uint32_t w = facts_.integer(size_type).width;
      const std::uint64_t size_max = w < 64 ? (std::uint64_t{1} << w) - 1 : ~std::uint64_t{0};
      const ValueId most = int_constant(size_type, std::int64_t(size_max / element));
      const ValueId fits = pure(ir::Op::icmp, facts_.bool_type(), {count_val, most}, {std::to_underlying(ir::Pred::ule)});
      const ValueId product = arith(ast::BinaryOp::mul, size_type, count_val, int_constant(size_type, std::int64_t(element)));
      bytes = pure(ir::Op::select, size_type, {fits, product, int_constant(size_type, -1)});
    }
    std::vector<ValueId> args{bytes};
    for (ast::Child written_argument : written.subspan(1)) {
      const At x = child(allocation, written_argument);
      if (argument_object(x)) unsupported(x, "as a new-placement argument of class type");
      args.push_back(argument(x));
    }
    const bool may_throw = allocation_may_throw(allocation);
    if (may_throw && unwind_cleanup_pending()) refuse_unwind_cleanup(a);
    const ast::QualType void_pointer = facts_.pointer_to(ast::builtin(facts_.interners(), ast::Builtin::void_));
    const ValueId storage = *call_fn(call.function, void_pointer, args);
    // Scalar default-initialization leaves the bytes alone; value-initialization zeroes them
    // ([dcl.init.general]/9). The allocator returned the array address, or null from a
    // non-throwing allocation function, which leaves the elements uninitialized ([expr.new]/20).
    const At init = child(a, n.element_init);
    const ValueId result = pure(ir::Op::ptr_cast, n.info.type, {storage}, {word(ty(n.info.type))});
    if (is<ast::ValueInit>(init)) {
      const ast::QualType elem_type = facts_.pointee(n.info.type);
      auto init_storage = [&] {
        zero_bytes(storage, bytes, ir::Pred::ult, size_type);
        if (contains_wasm_pmd(elem_type)) {
          const Place first{result, elem_type};
          ir::BlockId head = new_block({size_type}), body = new_block(), done = new_block();
          br(head, {int_constant(size_type, 0)});
          enter(head);
          const ValueId idx = b_.param(head, 1);
          cond_br(pure(ir::Op::icmp, facts_.bool_type(), {idx, count_val}, {std::to_underlying(ir::Pred::ult)}),
                  edge(body), edge(done));
          enter(body);
          zero_init_wasm_pmds(indexed_element(first, idx));
          br(head, {arith(ast::BinaryOp::add, size_type, idx, int_constant(size_type, 1))});
          enter(done);
        }
      };
      if (may_throw) init_storage();
      else if_nonnull(storage, init_storage);
    } else if (!is<ast::DefaultInit>(init)) {
      unsupported(a, "with this initializer");
    }
    return result;
  }

  void if_nonnull(ValueId addr, auto&& body) {
    ValueId nonnull = pure(ir::Op::tobool, facts_.bool_type(), {addr});
    ir::BlockId release = new_block(), join = new_block();
    cond_br(nonnull, edge(release), edge(join));
    enter(release);
    body();
    br(join);
    enter(join);
  }

  void delete_object(At a) {
    auto d = get<ast::DeleteObject>(a);
    At operand = child(a, d.address);
    if constexpr (F::evaluating_constants) {
      if (cls(facts_.pointee(info(operand).type)) != TypeClass::record) {
        ValueId object = rvalue(operand);
        if_nonnull(object, [&] {
          ValueId operands[] = {object};
          stateful(ir::Op::obj__end, {}, operands);
          std::uint64_t storage[] = {std::to_underlying(ir::Storage::dynamic)};
          stateful(ir::Op::dealloc, {}, operands, storage);
        });
        return;
      }
    }
    if (fn_.thunk) unsupported(a, "in constant evaluation");
    ValueId object = rvalue(operand);
    if_nonnull(object, [&] {
      // [expr.delete]/6: the destructor ends the object, then its storage is released.
      ast::QualType void_pointer = facts_.pointer_to(d.info.type);
      ValueId address = pure(ir::Op::ptr_cast, void_pointer, {object}, {word(ty(void_pointer))});
      // A class's own `operator delete(void*)` takes the storage alone ([class.free]); the global
      // one the size too, and for a new-extended alignment the alignment ([expr.delete]/11).
      std::vector<ValueId> args{address};
      for (const ast::Child& argument : ast_.children(d.arguments)) args.push_back(rvalue(child(a, argument)));
      if (d.destructor != ast::EntityId::none) {
        // The storage is released even if the destructor throws ([expr.delete]/7).
        Obligation released(*this);
        released.release(d.function, args);
        ValueId self[] = {object};
        call_fn(d.destructor, facts_.int_type(), self, ImplicitObject::constructor_or_destructor, true);
      }
      stateful(ir::Op::obj__end, {}, std::span(&object, 1));
      call_fn(d.function, d.info.type, args);
    });
  }

  void virtual_delete(At a) {
    if (fn_.thunk) unsupported(a, "in constant evaluation");
    const auto d = get<ast::VirtualDelete>(a);
    const At operand = child(a, d.address);
    const ValueId object = rvalue(operand);
    if_nonnull(object, [&] {
      const ast::QualType params[] = {info(operand).type};
      const auto fn = ast::function_type(facts_.interners(), d.info.type, params, {.noexcept_ = true});
      const ValueId args[] = {virtual_callee(object, facts_.pointer_to(fn), d.slot), object};
      call_pointer(fn, d.info.type, args, 0, 0);
    });
  }

  void delete_array(At a) {
    if (fn_.thunk) unsupported(a, "in constant evaluation");
    auto d = get<ast::DeleteArray>(a);
    ValueId operand = rvalue(child(a, d.operand));
    if_nonnull(operand, [&] {
      ast::QualType void_pointer = facts_.pointer_to(d.info.type);
      ValueId address = pure(ir::Op::ptr_cast, void_pointer, {operand}, {word(ty(void_pointer))});
      // The call releases the allocation root, including a zero-length array ([basic.life]).
      call_fn(d.function, d.info.type, std::span(&address, 1));
    });
  }

  // ------------------------------------------------------------------ local unwind cleanups (#1929)

  // Whether a function of type `fn` (a function or pointer-to-function type) may throw ([except.spec]).
  bool potentially_throwing_type(ast::QualType fn) {
    const auto function = in_.types.canon(fn);
    if (!in_.types.is<ast::TFunction>(function)) return true;
    const auto spec = in_.types.get<ast::TFunction>(function).noexcept_;
    return spec == ast::ConstId::none || !in_.values.is<ast::VInt>(spec) || in_.values.get<ast::VInt>(spec).bits.lo == 0;
  }
  bool noexcept_function() { return !potentially_throwing_type(fn_.decl.type); }
  bool coroutine_function_ = false;

  // A normal destructor can unwind to the earlier objects the closing level still owns.
  // Without a cursor, this destruction has no model for that exceptional path yet.
  struct Cleaning {
    Gen& gen;
    const NormalDestruction* previous;
    bool unmodeled;
    explicit Cleaning(Gen& g, const NormalDestruction* destruction = nullptr)
        : gen(g), previous(std::exchange(g.normal_destruction_, destruction)), unmodeled(!destruction) {
      gen.cleaning_ += unmodeled;
    }
    ~Cleaning() {
      gen.cleaning_ -= unmodeled;
      gen.normal_destruction_ = previous;
    }
  };
  // Code whose partially built objects an exception would also have to destroy or release, and
  // that records no `Obligation` for them: a class array initialized element by element in a
  // loop ([except.ctor]/3).
  struct Unmodeled {
    Gen& gen;
    bool on;
    Unmodeled(Gen& g, bool when = true) : gen(g), on(when) { gen.unmodeled_ += on; }
    ~Unmodeled() { gen.unmodeled_ -= on; }
  };

  // The exceptional obligations of an object under construction or destruction (#1932): what an
  // exception must still undo there, besides the complete objects the scopes record. They are
  // entries on the same stacks, in the innermost open full-expression or else the innermost
  // scope, so the landing pads discharge them in the reverse order of their creation:
  //   - each completed element of an aggregate or closure ([dcl.init.aggr], [except.ctor]/3);
  //   - a constructor's initialized bases and members, and a delegating constructor's object
  //     ([except.ctor]/3–4); a destructor's members and bases during its body ([class.dtor]/13);
  //   - a new-expression's storage while its object is initialized ([expr.new]/28), and a delete
  //     expression's while the destructor runs ([expr.delete]/7);
  //   - a static local's guard while its initializer runs (`__cxa_guard_abort`, [stmt.dcl]/3,
  //     Itanium C++ ABI §3.3.3).
  // Only a frame with landing pads records them. Destroying the obligation discharges it on the
  // normal path, where the object it belonged to is complete or the storage is kept.
  struct Obligation {
    Gen& gen;
    std::vector<std::uint32_t> ids;
    explicit Obligation(Gen& g) : gen(g) {}
    Obligation(const Obligation&) = delete;
    ~Obligation() {
      for (std::uint32_t id : ids)
        for (auto* stack : {&gen.temps_, &gen.scopes_})
          for (auto& level : *stack) std::erase_if(level, [&](const Ending& e) { return e.obligation == id; });
    }
    // A subobject or element `place` whose destructor is `destructor` (none if trivial).
    void destroy(const Place& place, ast::EntityId destructor) {
      if (!gen.recording() || destructor == ast::EntityId::none) return;
      Ending e{place, destructor};
      record(std::move(e));
    }
    // A call to `function`, which does not throw, with `args` and their by-value mask.
    void release(ast::EntityId function, std::span<const ValueId> args, std::uint32_t byval = 0) {
      if (!gen.recording() || function == ast::EntityId::none) return;
      Ending e{};
      e.release = function;
      e.release_args.assign(args.begin(), args.end());
      e.release_byval = byval;
      record(std::move(e));
    }
    // The storage `exc.alloc` gave an exception object, while the object is initialized
    // (`__cxa_free_exception`, Itanium C++ ABI §2.4.2).
    void free_exception(ValueId storage) {
      if (!gen.recording()) return;
      Ending e{};
      e.place.ptr = storage;
      e.free_exception = true;
      record(std::move(e));
    }
    // Keeps the obligations after this object is gone: they last as long as their scope.
    void keep() { ids.clear(); }

   private:
    void record(Ending e) {
      e.obligation = ++gen.obligations_;
      ids.push_back(e.obligation);
      (gen.temps_.empty() ? gen.scopes_.back() : gen.temps_.back()).push_back(std::move(e));
    }
  };

  // The objects an exception here must destroy, the oldest first: block locals and extended
  // temporaries, then the open full-expressions' temporaries, each with the obligations created
  // among them. Each object is recorded once its initialization has completed ([except.ctor]/2,
  // [class.temporary]).
  // From a try block's: the levels opened inside it (`Try`).
  static void append_pending(std::vector<Ending>& out, CleanupStack stack, std::size_t from,
                             std::optional<std::size_t> last_count = {}) {
    for (std::size_t i = from; i < stack.size(); ++i) {
      std::span<const Ending> level = stack[i];
      if (last_count && i + 1 == stack.size()) level = level.first(*last_count);
      for (const Ending& e : level)
        if (e.destructor != ast::EntityId::none || e.release != ast::EntityId::none || e.free_exception || e.end_catch)
          out.push_back(e);
    }
  }
  std::vector<Ending> pending_cleanups(std::size_t scopes = 0, std::size_t temps = 0) const {
    std::vector<Ending> out;
    append_pending(out, scopes_, scopes);
    append_pending(out, temps_, temps);
    return out;
  }
  // Whether exceptional obligations are recorded: the frame has landing pads, or a try block's
  // calls have them.
  bool recording() const { return unwinding_ || !tries_.empty(); }

  // Where an exception from a call that may throw goes: a landing pad that destroys the pending
  // objects, or nowhere when none is pending and the exception leaves the function.
  std::optional<ir::BlockId> unwind_destination(bool may_throw) {
    throws_ = throws_ || may_throw;
    if (!may_throw) return std::nullopt;
    if (in_unwind_cleanup_) return terminate_pad(/*match_all=*/true);
    if (normal_destruction_) return destruction_unwind(*normal_destruction_);
    if (!tries_.empty()) {
      const Try& t = tries_.back();
      if (handler_init_terminate_pad_ == t.dispatch) {
        // In particular, leave any temporary used as a constructor argument alive.
        handled_ = true;
        return t.dispatch;
      }
      // Inside a try block, the objects created in it are destroyed on the way to its handler
      // ([except.ctor]/1); the ones outside wait for the handler's exit.
      if (cleaning_ || unmodeled_)
        throw Unsupported{"an exception a handler catches here would need cleanup that landing pads do not express"};
      handled_ = true;
      return landing_pad(pending_cleanups(t.scopes, t.temps), t.dispatch);
    }
    if (!unwinding_) return std::nullopt;
    if (cleaning_ || unmodeled_) {
      unwind_incomplete_ = true;
      return std::nullopt;
    }
    const auto pending = pending_cleanups();
    if (pending.empty()) return std::nullopt;
    return landing_pad(pending, resume_pad());
  }

  std::optional<ir::BlockId> destruction_unwind(const NormalDestruction& destruction) {
    const CleanupCursor& cursor = destruction.cursor;
    const Try* target = nullptr;
    for (const Try& t : cursor.tries | std::views::reverse) {
      if (cursor.temporary ? cursor.temps.size() > t.temps : cursor.scopes.size() > t.scopes) {
        target = &t;
        break;
      }
    }
    if (!target && !unwinding_) return std::nullopt;
    if (cleaning_ || unmodeled_) {
      if (target)
        throw Unsupported{"an exception a handler catches here would need cleanup that landing pads do not express"};
      unwind_incomplete_ = true;
      return std::nullopt;
    }
    if (target) handled_ = true;
    if (target && handler_init_terminate_pad_ == target->dispatch) return target->dispatch;
    std::vector<Ending> pending;
    // GCC destroys the abandoned result after the remaining objects. The draft destroys it
    // first, following reverse order of construction ([except.ctor]/2).
    if (abandoned_result_ && fn_.compatibility == ast::Compatibility::gcc) pending.push_back(*abandoned_result_);
    const std::optional<std::size_t> last = cursor.index;
    append_pending(pending, cursor.scopes, target ? target->scopes : 0, cursor.temporary ? std::nullopt : last);
    append_pending(pending, cursor.temps, target ? target->temps : 0, cursor.temporary ? last : std::nullopt);
    if (!target && pending.empty() && destruction.subobjects.empty() && !abandoned_result_ && !completed_local_)
      return std::nullopt;
    if (destruction.storage) pending.push_back(*destruction.storage);
    pending.insert(pending.end(), destruction.subobjects.begin(), destruction.subobjects.end());
    if (abandoned_result_ && fn_.compatibility == ast::Compatibility::spec) pending.push_back(*abandoned_result_);
    if (completed_local_) pending.push_back(*completed_local_);
    return landing_pad(pending, target ? target->dispatch : resume_pad());
  }

  // A landing pad ends the newest pending object, then goes on to the pad of the rest, the last
  // of which resumes unwinding (Itanium C++ ABI §2.5.3). Calls with the same pending objects
  // share their pads, which take (!state, !exn).
  using PadKey = std::tuple<std::uint32_t, std::uint32_t, std::uint8_t, bool, std::int64_t, std::uint32_t>;
  static PadKey pad_key(const Ending& e) {
    return {ir::raw(e.place.ptr), std::to_underlying(e.destructor), std::to_underlying(e.storage), e.conditional,
            e.bypassable_local ? std::int64_t(*e.bypassable_local) : -1, e.obligation};
  }
  // The last pad of the chain goes on to `last`: the resume pad, or a try block's handler.
  ir::BlockId landing_pad(std::span<const Ending> pending, ir::BlockId last) {
    if (pending.empty()) return last;
    std::vector<PadKey> key{PadKey{ir::raw(last), ~0u, std::uint8_t(0xff), false, -2, 0}};
    for (const Ending& e : pending) key.push_back(pad_key(e));
    if (auto found = pads_.find(key); found != pads_.end()) return found->second;
    const ir::BlockId rest = landing_pad(pending.first(pending.size() - 1), last);
    const auto saved_block = block_;
    const auto saved_state = state_;
    const bool saved_live = live_;
    const ir::Ty params[] = {ir::Ty::state(), ir::Ty::exn()};
    const ir::BlockId pad = b_.add_block(params);
    enter(pad);
    const ValueId exception = b_.param(pad, 1);
    const Ending& newest = pending.back();
    const bool saved_unwind_cleanup = std::exchange(in_unwind_cleanup_, true);
    if (newest.free_exception) {
      const ValueId storage[] = {newest.place.ptr};
      stateful(ir::Op::exc__free, {}, storage);
    } else if (newest.release != ast::EntityId::none) release(newest);
    else if (newest.obligation) {
      Cleaning cleaning(*this);
      destroy(newest.place, newest.destructor);
    } else if (newest.conditional) if_nonnull(newest.place.ptr, [&] { end_lifetime(newest); });
    else end_lifetime(newest);
    in_unwind_cleanup_ = saved_unwind_cleanup;
    br(rest, {exception});
    block_ = saved_block;
    state_ = saved_state;
    live_ = saved_live;
    pads_.emplace(std::move(key), pad);
    return pad;
  }
  // Discharges a release obligation: a call that does not throw ([basic.stc.dynamic.deallocation],
  // Itanium C++ ABI §3.3.3), so it leaves the landing pad as a plain call.
  void release(const Ending& e) {
    const std::uint64_t imms[] = {word(e.release), 0, e.release_byval, 0};
    stateful(ir::Op::call, {}, e.release_args, imms, ir::bit(ir::Flag::not_constexpr));
  }
  ir::BlockId resume_pad() {
    if (resume_pad_) return *resume_pad_;
    const ir::Ty params[] = {ir::Ty::state(), ir::Ty::exn()};
    resume_pad_ = b_.add_block(params);
    const ValueId operands[] = {b_.param(*resume_pad_, 0), b_.param(*resume_pad_, 1)};
    const auto saved_block = block_;
    block_ = *resume_pad_;
    emit(ir::Op::resume, {}, operands);
    block_ = saved_block;
    return *resume_pad_;
  }

  // A call node, or an invoke continuing in a new block when the call may unwind to a pad.
  ir::NodeId call_node(ir::Op call, ir::Op invoke, std::span<const ir::Ty> extra, std::span<const ValueId> operands,
                       std::span<const std::uint64_t> imms, ir::Flags flags, bool may_throw) {
    const auto pad = unwind_destination(may_throw);
    if (!pad) return stateful(call, extra, operands, imms, flags);
    std::vector<ir::Ty> results{ir::Ty::state()};
    results.insert(results.end(), extra.begin(), extra.end());
    std::vector<ValueId> ops{state_};
    ops.insert(ops.end(), operands.begin(), operands.end());
    const auto normal = b_.add_block({});
    const ir::SuccRef successors[] = {{normal, {}}, {*pad, {}}};
    const ir::NodeId n = emit(invoke, results, ops, imms, flags, successors);
    // The normal edge has no arguments and carries the invoke's own results.
    block_ = normal;
    state_ = b_.result(n, 0);
    return n;
  }

  // Whether a potentially throwing call here would need to destroy a local object, which the
  // frame's unwind information cannot do yet.
  bool unwind_cleanup_pending() {
    if (unwinding_) return false;  // landing pads destroy them, or the function is generated again

    const auto checks = fn_.unwind_cleanup_checks;
    // An exception terminates in a noexcept function ([except.spec]), and for now in a coroutine
    // (#318); its locals need no cleanup.
    if (noexcept_function() || coroutine_function_) return false;
    const bool check_unwind = checks == UnwindCleanupChecks::all_calls ||
                              (checks == UnwindCleanupChecks::aggregate_defaults && in_aggregate_default_);
    return check_unwind && std::ranges::any_of(scopes_, [](const auto& scope) {
      return std::ranges::any_of(scope, [](const Ending& e) { return e.destructor != ast::EntityId::none; });
    });
  }
  // At the call itself, so that the diagnostic shows which call it refuses.
  [[noreturn]] void refuse_unwind_cleanup(At call) {
    throw Unsupported{"a potentially throwing call with an unsupported local unwind cleanup", pinned_ ? loc_ : call.offset};
  }
  void check_unwind_cleanup(At a, const ast::Call& c) {
    if (unwind_cleanup_pending()) {
      ast::QualType callee = info(child(a, c.callee)).type;
      if (c.function == ast::EntityId::none) callee = facts_.pointee(callee);
      const auto function = in_.types.canon(callee);
      if (in_.types.is<ast::TFunction>(function)) {
        const auto spec = in_.types.get<ast::TFunction>(function).noexcept_;
        if (spec == ast::ConstId::none || !in_.values.is<ast::VInt>(spec) || in_.values.get<ast::VInt>(spec).bits.lo == 0)
          refuse_unwind_cleanup(a);
      }
    }
  }

  // A call to a named function ([expr.call]). The callee is not evaluated: naming a function has
  // no effect. Arguments are evaluated in order, which is one of the indeterminately sequenced
  // orders the clause allows.
  // `evaluated`, if given, receives the values and by-value mask of the written arguments.
  std::optional<ValueId> call(At a, std::optional<ValueId> into = std::nullopt,
                              EvaluatedCallArguments* evaluated = nullptr) {
    // N3096 §6.5.2.2. Operand sequencing is independent of the
    // result ABI. Pass the same destination through either call form.
    if (is<ast::UnsequencedCall>(a)) {
      const auto c = get<ast::UnsequencedCall>(a);
      return lower_call(a, {c.info, c.function, c.callee, c.args}, into, evaluated);
    }
    return lower_call(a, get<ast::Call>(a), into, evaluated);
  }

  std::optional<ValueId> lower_call(At a, ast::Call c, std::optional<ValueId> into,
                                    EvaluatedCallArguments* evaluated) {
    if (a.id == fn_.cleanup_call) {
      const auto normal = b_.add_block({});
      const ir::Ty pending[] = {ir::Ty::state(), ir::Ty::exn()};
      const auto exceptional = b_.add_block(pending);
      const ValueId args[] = {state_};
      const ir::Ty results[] = {ir::Ty::state()};
      const std::uint64_t imms[] = {word(c.function), 0, 0, 0};
      const ir::SuccRef successors[] = {{normal, {}}, {exceptional, {}}};
      const auto invoke = emit(ir::Op::invoke, results, args, imms, ir::bit(ir::Flag::not_constexpr), successors);
      enter(exceptional);
      exit_scopes(0);
      const ValueId resume[] = {state_, b_.param(exceptional, 1)};
      emit(ir::Op::resume, {}, resume);
      block_ = normal;
      state_ = b_.result(invoke, 0);
      return std::nullopt;
    }
    check_unwind_cleanup(a, c);
    if (class_prvalue(c.info) && !into) unsupported(a, "of class type outside an initialization");
    std::vector<ValueId> args;
    // A call through a pointer to function ([expr.call]/1): the callee, a prvalue pointer, is
    // evaluated first, then the arguments ([expr.call]/7).
    std::optional<ast::QualType> through;
    if (c.function == ast::EntityId::none) {
      At callee = child(a, c.callee);
      At unwrapped = strip_parens(callee);
      if (is<ast::OrderedBinary>(unwrapped)) {
        const auto ob = get<ast::OrderedBinary>(unwrapped);
        if ((ob.op == ast::OrderedOp::dot_star || ob.op == ast::OrderedOp::arrow_star) &&
            is_wasm_pmf(info(child(unwrapped, ob.rhs)).type))
          return pmf_call(a, c, unwrapped, into);
      }
      through = facts_.pointee(info(callee).type);
      args.push_back(rvalue(callee));
    }
    if (into) args.push_back(*into);
    const std::size_t callee_slots = through ? 1 : 0;
    uint32_t byval = 0;
    const auto arguments = ast_.children(c.args) | std::views::transform([&](ast::Child arg) { return child(a, arg); });
    const auto pass = [&](At operand) {
      args.push_back(pass_argument(operand, args.size() - callee_slots, byval));
    };
    // The direct C callee is inert. Keep sibling argument accesses in
    // distinct segments before the call itself (N3096 §§6.5, 6.5.2.2).
    if (is<ast::UnsequencedCall>(a))
      unsequenced(arguments, [&](std::size_t, At operand) { pass(operand); });
    else
      for (At operand : arguments) pass(operand);
    if (evaluated) {
      const auto hidden_result = into ? 1 : 0;
      evaluated->values.assign(args.begin() + std::ptrdiff_t(callee_slots + hidden_result), args.end());
      evaluated->byval = byval >> hidden_result;
    }
    if (through) return call_pointer(*through, result_type(c.info), args, byval, into ? 1 : 0);
    if (c.builtin != ast::LibraryBuiltin::none) return library_builtin(a, c, args);
    return call_fn(c.function, result_type(c.info), args, ImplicitObject::none, false, byval, into ? 1 : 0);
  }
  enum class MemcmpOperand { unknown, written_row, pointer_load };

  // Retain the direct argument form before pointer conversions erase it. Only classify cases
  // where a written subscript or a named pointer load remains visible through the conversions.
  MemcmpOperand memcmp_operand(At a) {
    using enum ast::ConversionKind;
    for (;;) {
      a = strip_parens(a);
      if (is<ast::Binary>(a)) {
        const auto binary = get<ast::Binary>(a);
        if (binary.op != ast::BinaryOp::add && binary.op != ast::BinaryOp::sub) break;
        At base = child(a, binary.lhs), index = child(a, binary.rhs);
        if (binary.op == ast::BinaryOp::add && cls(info(index).type) == TypeClass::pointer)
          std::swap(base, index);
        index = strip_parens(index);
        if (!is<ast::Literal>(index)) break;
        const auto constant = get<ast::Literal>(index).value;
        if (!in_.values.is<ast::VInt>(constant)) break;
        const auto bits = in_.values.get<ast::VInt>(constant).bits;
        if (bits.lo != 0 || bits.hi != 0) break;
        a = base;
        continue;
      }
      if (!is<ast::ImplicitConversion>(a)) break;
      const auto conversion = get<ast::ImplicitConversion>(a);
      const At operand = strip_parens(child(a, conversion.operand));
      if (conversion.conversion == pointer || conversion.conversion == qualification) {
        a = operand;
        continue;
      }
      if (conversion.conversion == lvalue_to_rvalue && cls(info(operand).type) == TypeClass::pointer &&
          (is<ast::DeclRef>(operand) || is<ast::LocalRef>(operand)))
        return MemcmpOperand::pointer_load;
      if (conversion.conversion != array_to_pointer || !is<ast::Subscript>(operand)) break;
      const At base = strip_parens(child(operand, get<ast::Subscript>(operand).base));
      if (!is<ast::ImplicitConversion>(base)) break;
      const auto decay = get<ast::ImplicitConversion>(base);
      if (decay.conversion != array_to_pointer) break;
      const At array = strip_parens(child(base, decay.operand));
      if (is<ast::DeclRef>(array) || is<ast::LocalRef>(array)) return MemcmpOperand::written_row;
      break;
    }
    return MemcmpOperand::unknown;
  }

  // A builtin's call of a C library function, its arguments evaluated: in constant evaluation the
  // interpreter reads the bytes (`ir::BuiltinFn`); at run time it is the library call, and `lower`
  // keeps only that edge.
  ValueId library_builtin(At a, const ast::Call& c, std::span<const ValueId> args) {
    const ast::QualType result = result_type(c.info);
    const ir::BlockId evaluated = new_block(), library = new_block(), join = new_block({result});
    const ir::SuccRef succs[] = {edge(evaluated), edge(library)};
    emit(ir::Op::consteval_br, {}, {}, {}, 0, succs);
    enter(evaluated);
    const ir::Ty value[] = {vty(result)};
    auto fn = c.builtin == ast::LibraryBuiltin::memchr ? ir::BuiltinFn::memchr : ir::BuiltinFn::memcmp;
    // GCC may fold differently in an authored constexpr function body. Keep the distinction at
    // the synthetic entry used to evaluate a written constant expression.
    if (fn_.thunk && fn == ir::BuiltinFn::memcmp) {
      const auto written = ast_.children(c.args);
      const auto left = memcmp_operand(child(a, written[0]));
      const auto right = memcmp_operand(child(a, written[1]));
      const bool distinct = (left == MemcmpOperand::written_row && right == MemcmpOperand::pointer_load) ||
                            (right == MemcmpOperand::written_row && left == MemcmpOperand::pointer_load);
      fn = distinct ? ir::BuiltinFn::memcmp_distinct_row_operands : ir::BuiltinFn::memcmp;
    }
    const std::uint64_t imms[] = {word(fn)};
    const ValueId computed = b_.result(stateful(ir::Op::builtin, value, args, imms), 1);
    br(join, {computed});
    enter(library);
    const ValueId called = *call_fn(c.function, result, args);
    br(join, {called});
    enter(join);
    return b_.param(join, 1);
  }
  // `__builtin_coro_*` (sema's `builtin_coro_call`, #318) on a frame whose header GCC, Clang or
  // ycxx laid out: the byte at the call's offset from the operand is the promise, or the header
  // word holding the resume or destroy function, a `void(void*)` that `coro_resume` and
  // `coro_destroy` call with the frame. The words are reached as by `reinterpret_cast`, so none
  // is a constant expression. The call may throw: a resumed coroutine's exception reaches its
  // resumer ([dcl.fct.def.coroutine]/14).
  std::optional<ValueId> coroutine_builtin(ast::BuiltinOp op, ast::QualType result, At a, auto args) {
    const ValueId frame = rvalue(child(a, args[0]));
    const auto offset = std::int64_t(in_.values.get<ast::VInt>(get<ast::Literal>(child(a, args[1])).value).bits.lo);
    ast::Interners& in = facts_.interners();
    const ast::QualType byte = ast::builtin(in, ast::Builtin::unsigned_char), bytes_type = facts_.pointer_to(byte);
    ValueId at = pure(ir::Op::ptr_reinterpret, bytes_type, {frame}, {word(ty(bytes_type))});
    if (offset != 0) at = pure(ir::Op::ptr_add, bytes_type, {at, int_constant(facts_.ptrdiff_type(), offset)}, {word(ty(byte))});
    if (op == ast::BuiltinOp::coro_promise) return pure(ir::Op::ptr_reinterpret, result, {at}, {word(ty(result))});
    const ast::QualType void_type = ast::builtin(in, ast::Builtin::void_);
    const ast::QualType params[] = {facts_.pointer_to(void_type)};
    const ast::QualType fn = ast::function_type(in, void_type, params);
    const ast::QualType fn_pointer = facts_.pointer_to(fn), slot_type = facts_.pointer_to(fn_pointer);
    const ValueId callee = load(Place{pure(ir::Op::ptr_reinterpret, slot_type, {at}, {word(ty(slot_type))}), fn_pointer});
    if (op == ast::BuiltinOp::coro_done)
      return pure(ir::Op::ptr_cmp, result, {callee, constant(fn_pointer, facts_.null_constant(fn_pointer))},
                  {std::to_underlying(ir::Pred::eq)});
    const ValueId call_args[] = {callee, frame};
    call_pointer(fn, void_type, call_args, 0, 0);
    return std::nullopt;
  }
  // A call through a function pointer, `args[0]`, of function type `fn`: `call_fn`'s `call_ind`.
  // `byval` and `result_arg` already exclude the callee pointer from their indices.
  std::optional<ValueId> call_pointer(ast::QualType fn, ast::QualType result, std::span<const ValueId> args, uint32_t byval,
                                      uint32_t result_arg) {
    std::vector<ir::Ty> results;
    if (args.size() > 33) throw Unsupported{"a call with more than 32 arguments"};
    bool has_value = !result_arg && cls(result) != TypeClass::void_;
    if (has_value) results.push_back(vty(result));
    auto f = in_.types.get<ast::TFunction>(in_.types.canon(fn));
    if (selection_unwinds()) {
      const auto spec = f.noexcept_;
      if (spec == ast::ConstId::none || !in_.values.is<ast::VInt>(spec) || in_.values.get<ast::VInt>(spec).bits.lo == 0)
        throw Unsupported{"a potentially throwing indirect call in a class initializer selection"};
    }
    std::size_t named = in_.seqs.size(f.params), passed = args.size() - 1 - (result_arg ? 1 : 0);
    std::size_t through_ellipsis = f.variadic && passed > named ? passed - named : 0;
    std::uint64_t imms[] = {through_ellipsis, byval, result_arg};
    ir::Flags flags = f.variadic ? ir::bit(ir::Flag::variadic) : 0;
    ir::NodeId n = call_node(ir::Op::call_ind, ir::Op::invoke_ind, results, args, imms, flags,
                             potentially_throwing_type(fn));
    if (has_value) return b_.result(n, 1);
    return std::nullopt;
  }
  // Itanium ABI §3.2.4: the vptr of this subobject is at offset zero.
  ValueId virtual_callee(ValueId receiver, ast::QualType callee, std::uint32_t virtual_slot) {
    const auto table_type = facts_.pointer_to(callee);
    const auto receiver_type = facts_.pointer_to(table_type);
    const ValueId vptr = pure(ir::Op::ptr_cast, receiver_type, {receiver}, {word(ty(receiver_type))});
    const ValueId table = load({vptr, table_type});
    const ValueId index = int_constant(facts_.ptrdiff_type(), virtual_slot);
    const ValueId slot = pure(ir::Op::ptr_add, table_type, {table, index}, {word(ty(callee))});
    return load({slot, callee});
  }

  std::optional<ValueId> virtual_member_call(At a, std::optional<ValueId> into = std::nullopt) {
    const auto c = get<ast::VirtualMemberCall>(a);
    const auto selection = in_.seqs.at(c.selection, 0);
    if constexpr (F::evaluating_constants) {
      if (selection.function != ast::EntityId::none && c.info.category == ast::ValueCategory::prvalue &&
          !class_prvalue(c.info) && !facts_.ellipsis_after(selection.function))
        return evaluated_virtual_call(a, c.info, selection.function, c.object, c.args, ir::VirtualCallKind::ordinary);
    }
    if (fn_.thunk) unsupported(a, "in constant evaluation");
    if (class_prvalue(c.info) && !into) unsupported(a, "of class type outside an initialization");
    const ValueId receiver = rvalue(child(a, c.object));
    const ValueId callee = virtual_callee(receiver, c.callee, selection.slot);
    // As `member_call`: the receiver, then the address of the object a class result initializes
    // ([stmt.return]), then the arguments, a class one being its argument object's address
    // ([expr.call]/7). `call_pointer`'s masks do not count the callee.
    std::vector<ValueId> args{callee, receiver};
    if (into) args.push_back(*into);
    uint32_t byval = 0;
    for (ast::Child arg : ast_.children(c.args))
      args.push_back(pass_argument(child(a, arg), args.size() - 1, byval));
    if (!into && facts_.returns_this(selection.function)) {
      const ast::QualType void_ptr = facts_.pointer_to(ast::builtin(facts_.interners(), ast::Builtin::void_));
      (void)call_pointer(facts_.pointee(c.callee), void_ptr, args, byval, 0);
      return std::nullopt;
    }
    return call_pointer(facts_.pointee(c.callee), result_type(c.info), args, byval, into ? 2 : 0);
  }
  std::optional<ValueId> evaluated_virtual_call(At a, ast::ExprInfo info, ast::EntityId function,
                                                ast::Child object, ast::ChildList arguments, ir::VirtualCallKind kind) {
    Position here(*this, a.offset);
    std::vector<ValueId> args{rvalue(child(a, object))};
    for (ast::Child arg : ast_.children(arguments)) {
      At x = child(a, arg);
      if (argument_object(x)) unsupported(a, "of a virtual function with a by-value class argument");
      args.push_back(argument(x));
    }
    if (args.size() > 32) unsupported(a, "with more than 32 arguments");
    const auto result = result_type(info);
    const ir::Ty value[] = {vty(result)};
    const bool has_value = cls(result) != TypeClass::void_;
    const std::uint64_t imms[] = {word(function), word(kind)};
    const auto n = stateful(ir::Op::call_virtual, std::span(value).first(has_value ? 1 : 0), args, imms);
    return has_value ? std::optional(b_.result(n, 1)) : std::nullopt;
  }
  std::optional<ValueId> immediate_virtual_call(At a) {
    const auto call = get<ast::ImmediateVirtualCall>(a);
    const auto kind = call.qualified ? ir::VirtualCallKind::qualified_immediate : ir::VirtualCallKind::immediate;
    return evaluated_virtual_call(a, call.info, call.function, call.object, call.args, kind);
  }

  bool ordinary_call_expression(At a) {
    return is<ast::Call>(a) || is<ast::UnsequencedCall>(a);
  }
  bool member_call_expression(At a) {
    return is<ast::MemberCall>(a) || is<ast::VirtualMemberCall>(a) || is<ast::ImmediateVirtualCall>(a) ||
           is<ast::AssignmentCall>(a);
  }
  // A non-static member function's call: the object's address is the first ABI argument.
  std::optional<ValueId> member_call(At a, std::optional<ValueId> into = std::nullopt) {
    if (is<ast::VirtualMemberCall>(a)) return virtual_member_call(a, into);
    if (is<ast::ImmediateVirtualCall>(a)) return immediate_virtual_call(a);
    if (is<ast::AssignmentCall>(a)) {
      auto c = get<ast::AssignmentCall>(a);
      if (class_prvalue(c.info) && !into) unsupported(a, "of class type outside an initialization");
      At rhs = child(a, c.rhs);
      uint32_t byval = 0;
      ValueId value = pass_argument(rhs, into ? 2 : 1, byval);
      std::vector<ValueId> args{rvalue(child(a, c.object))};
      if (into) args.push_back(*into);
      args.push_back(value);
      return call_fn(c.function, result_type(c.info), args, ImplicitObject::member, false, byval, into ? 2 : 0);
    }
    auto c = get<ast::MemberCall>(a);
    if (class_prvalue(c.info) && !into) unsupported(a, "of class type outside an initialization");
    std::vector<ValueId> args{rvalue(child(a, c.object))};
    if (into) args.push_back(*into);
    uint32_t byval = 0;
    for (ast::Child arg : ast_.children(c.args))
      args.push_back(pass_argument(child(a, arg), args.size(), byval));
    return call_fn(c.function, result_type(c.info), args, ImplicitObject::member, false, byval, into ? 2 : 0);
  }
  // A call whose result is a class object (or Wasm member pointer) of its own, which a hidden argument names
  // ([stmt.return]); a call returning a reference to a class is a glvalue.
  bool class_prvalue(const ast::ExprInfo& i) {
    return i.category == ast::ValueCategory::prvalue && (cls(i.type) == TypeClass::record || is_wasm_mp(i.type));
  }
  // An argument object for a parameter of class type, which sema marks ([expr.call]/7).
  bool argument_object(At x) {
    x = strip_parens(x);
    return is<ast::Materialize>(x) && get<ast::Materialize>(x).extended == 2;
  }
  // Lower a single call argument, materializing by-value Wasm member-pointer / record arguments and setting `byval`.
  ValueId pass_argument(At x, std::size_t index, uint32_t& byval) {
    if (argument_object(x)) {
      if (index >= 32) throw Unsupported{"a call with more than 32 arguments"};
      byval |= 1u << index;
      return argument(x);
    }
    if ((is_wasm_mp(info(x).type) || (facts_.target().is_wasm() && cls(info(x).type) == TypeClass::record)) &&
        !is_lvalue(x)) {
      if (index >= 32) throw Unsupported{"a call with more than 32 arguments"};
      byval |= 1u << index;
      return materialize_value(x, x, info(x).type).ptr;
    }
    return argument(x);
  }
  At strip_parens(At a) {
    while (is<ast::Paren>(a)) a = child(a, get<ast::Paren>(a).operand);
    return a;
  }
  // The IR type of a call's result: a glvalue's is a pointer to its object ([expr.call]).
  ast::QualType result_type(const ast::ExprInfo& i) {
    return i.category == ast::ValueCategory::prvalue ? i.type : facts_.pointer_to(i.type);
  }
  enum class ImplicitObject { none, member, constructor_or_destructor };

  // WebAssembly pointer-to-member helpers:
  // - PMF: `{ ptr: uintptr_t, adj: ptrdiff_t }` with virtual flag in `adj & 1` and `this` adjust in `adj >> 1`.
  // - PMD: `ptrdiff_t` byte offset with `-1` for null.
  bool is_member_fn_ptr(ast::QualType q) const {
    const ast::QualType c = in_.types.canon(q);
    return in_.types.is<ast::TMemberPtr>(c) &&
           in_.types.is<ast::TFunction>(in_.types.canon(in_.types.get<ast::TMemberPtr>(c).member));
  }
  bool is_member_data_ptr(ast::QualType q) const {
    const ast::QualType c = in_.types.canon(q);
    return in_.types.is<ast::TMemberPtr>(c) &&
           !in_.types.is<ast::TFunction>(in_.types.canon(in_.types.get<ast::TMemberPtr>(c).member));
  }
  bool is_complex(ast::QualType q) const { return in_.types.is<ast::TComplex>(in_.types.canon(q)); }
  ast::QualType complex_elem(ast::QualType q) const { return in_.types.get<ast::TComplex>(in_.types.canon(q)).elem; }
  bool is_wasm_pmf(ast::QualType q) const { return facts_.target().is_wasm() && is_member_fn_ptr(q); }
  bool is_wasm_pmd(ast::QualType q) const { return facts_.target().is_wasm() && is_member_data_ptr(q); }
  bool is_wasm_mp(ast::QualType q) const { return is_wasm_pmf(q) || is_wasm_pmd(q) || is_complex(q); }
  bool contains_pmd_subobject(ast::QualType q, bool complete = true) {
    if (is_member_data_ptr(q)) return true;
    const TypeClass kind = cls(q);
    if (kind == TypeClass::array)
      return facts_.bound(q) > 0 && contains_pmd_subobject(facts_.element(q), true);
    if (kind == TypeClass::record) {
      const ast::EntityId owner = facts_.class_entity(q);
      if (facts_.is_union(owner)) {
        const auto first = facts_.field_type(owner, 0);
        return first && !facts_.is_reference(*first) && contains_pmd_subobject(*first, true);
      }
      for (const ast::EntityId base : facts_.bases_of(owner)) {
        if (facts_.virtual_base_index(owner, base).has_value()) continue;
        const ast::QualType base_type = facts_.interners().intern_type(ast::TClass{base});
        if (contains_pmd_subobject(base_type, false)) return true;
      }
      if (complete) {
        for (const ast::EntityId vbase : facts_.virtual_bases_of(owner)) {
          const ast::QualType vbase_type = facts_.interners().intern_type(ast::TClass{vbase});
          if (contains_pmd_subobject(vbase_type, false)) return true;
        }
      }
      for (uint32_t i = 0; const auto field = facts_.field_type(owner, i); ++i)
        if (!facts_.is_reference(*field) && contains_pmd_subobject(*field, true)) return true;
    }
    return false;
  }
  bool is_wasm_pmd_null_init(At x) {
    if (is<ast::ValueInit>(x)) return true;
    if (is<ast::InitList>(x)) {
      const auto& list = get<ast::InitList>(x);
      const auto elems = ast_.children(list.elems);
      if (cls(list.info.type) == TypeClass::record && facts_.is_union(facts_.class_entity(list.info.type)) &&
          elems.size() != 1)
        return false;
      for (ast::Child c : elems)
        if (!is_wasm_pmd_null_init(child(x, c))) return false;
      return true;
    }
    if (is<ast::Literal>(x)) {
      const auto lit = get<ast::Literal>(x);
      if (in_.values.is<ast::VMemberPtr>(lit.value)) {
        const auto& mp = in_.values.get<ast::VMemberPtr>(lit.value);
        return mp.field == ast::VMemberPtr::null_field && is_wasm_pmd(lit.info.type);
      }
    }
    return false;
  }
  bool contains_wasm_pmd(ast::QualType q, bool complete = true) {
    if constexpr (F::evaluating_constants) {
      return false;
    } else {
      return facts_.target().is_wasm() && contains_pmd_subobject(q, complete);
    }
  }
  // Itanium ABI / Wasm: a null pointer-to-data-member has representation -1, not 0.
  // After all-zero byte initialization, store -1 into every PMD leaf subobject (recursing through
  // non-union direct non-virtual bases as non-complete subobjects, all transitive virtual bases
  // once from the enclosing complete object, non-reference fields and union first members as
  // complete objects, and compact counted loops for arrays).
  void zero_init_wasm_pmds(const Place& p, bool complete = true) {
    if (!contains_wasm_pmd(p.type, complete)) return;
    if (is_wasm_pmd(p.type)) {
      store_pmd(p, int_constant(pmf_adj_word_type(), -1));
      return;
    }
    const TypeClass kind = cls(p.type);
    if (kind == TypeClass::array) {
      const ast::QualType elem = facts_.element(p.type);
      const Place first = subobject(p, ir::Step::elem, 0, elem);
      for_array_indices(p.type, [&](ValueId index) {
        zero_init_wasm_pmds(indexed_element(first, index), true);
      });
      return;
    }
    if (kind == TypeClass::record) {
      const ast::EntityId owner = facts_.class_entity(p.type);
      if (facts_.is_union(owner)) {
        if (const auto first = facts_.field_type(owner, 0);
            first && !facts_.is_reference(*first) && contains_wasm_pmd(*first, true))
          zero_init_wasm_pmds(subobject(p, ir::Step::field, 0, *first), true);
        return;
      }
      for (const ast::EntityId base : facts_.bases_of(owner)) {
        if (facts_.virtual_base_index(owner, base).has_value()) continue;
        const ast::QualType base_type = facts_.interners().intern_type(ast::TClass{base});
        if (contains_wasm_pmd(base_type, false))
          zero_init_wasm_pmds(subobject(p, ir::Step::base, std::to_underlying(base), base_type), false);
      }
      if (complete) {
        for (const ast::EntityId vbase : facts_.virtual_bases_of(owner)) {
          const ast::QualType vbase_type = facts_.interners().intern_type(ast::TClass{vbase});
          if (contains_wasm_pmd(vbase_type, false))
            zero_init_wasm_pmds(subobject(p, ir::Step::base, std::to_underlying(vbase), vbase_type), false);
        }
      }
      for (uint32_t i = 0; const auto field = facts_.field_type(owner, i); ++i)
        if (!facts_.is_reference(*field) && contains_wasm_pmd(*field, true))
          zero_init_wasm_pmds(subobject(p, ir::Step::field, i, *field), true);
    }
  }
  ast::QualType pmf_ptr_word_type() const { return ast::builtin(facts_.interners(), facts_.target().size_type); }
  ast::QualType pmf_adj_word_type() const { return facts_.ptrdiff_type(); }

  void store_complex(const Place& p, ValueId re_val, ValueId im_val) {
    const ast::QualType elem = complex_elem(p.type);
    const ast::QualType elem_ptr = facts_.pointer_to(elem);
    const ValueId p0 = pure(ir::Op::ptr_cast, elem_ptr, {p.ptr}, {word(ty(elem_ptr))});
    const ir::Flags fl = access_flags(p.type);
    store({p0, elem}, re_val, fl);
    const ValueId p1 = pure(ir::Op::ptr_add, elem_ptr, {p0, int_constant(pmf_adj_word_type(), 1)}, {word(ty(elem))});
    store({p1, elem}, im_val, fl);
  }
  std::pair<ValueId, ValueId> load_complex(const Place& p) {
    const ast::QualType elem = complex_elem(p.type);
    const ast::QualType elem_ptr = facts_.pointer_to(elem);
    const ValueId p0 = pure(ir::Op::ptr_cast, elem_ptr, {p.ptr}, {word(ty(elem_ptr))});
    const ir::Flags fl = access_flags(p.type);
    const ValueId re = load({p0, elem}, fl);
    const ValueId p1 = pure(ir::Op::ptr_add, elem_ptr, {p0, int_constant(pmf_adj_word_type(), 1)}, {word(ty(elem))});
    const ValueId im = load({p1, elem}, fl);
    return {re, im};
  }
  std::pair<ValueId, ValueId> complex_parts(At e) {
    if (is<ast::Paren>(e)) return complex_parts(child(e, get<ast::Paren>(e).operand));
    if (is<ast::DefaultArg>(e)) return pinned([&] { return complex_parts(child(e, get<ast::DefaultArg>(e).arg)); });
    if (is<ast::DefaultSourceContext>(e))
      return with_default_source(e, [&](At arg) { return complex_parts(arg); });
    const ast::QualType cty = info(e).type;
    const ast::QualType elem = complex_elem(cty);
    if (is<ast::BuiltinCall>(e) && get<ast::BuiltinCall>(e).op == ast::BuiltinOp::complex) {
      const auto args = ast_.children(get<ast::BuiltinCall>(e).args);
      return {rvalue(child(e, args[0])), rvalue(child(e, args[1]))};
    }
    if (is<ast::ImplicitConversion>(e)) {
      const auto c = get<ast::ImplicitConversion>(e);
      const At from = child(e, c.operand);
      if (c.conversion == ast::ConversionKind::real_to_complex) return {rvalue(from), zero(elem)};
      if (c.conversion == ast::ConversionKind::lvalue_to_rvalue) return load_complex(lvalue(from));
      if (c.conversion == ast::ConversionKind::qualification) return complex_parts(from);
    }
    if (is<ast::Unary>(e)) {
      const auto u = get<ast::Unary>(e);
      auto [re, im] = complex_parts(child(e, u.operand));
      if (u.op == ast::UnaryOp::minus) return {pure(ir::Op::fneg, elem, {re}), pure(ir::Op::fneg, elem, {im})};
      return {re, im};
    }
    if (is<ast::Binary>(e)) {
      const auto bn = get<ast::Binary>(e);
      auto [ar, ai] = complex_parts(child(e, bn.lhs));
      auto [br, bi] = complex_parts(child(e, bn.rhs));
      switch (bn.op) {
        case ast::BinaryOp::add:
          return {pure(ir::Op::fadd, elem, {ar, br}), pure(ir::Op::fadd, elem, {ai, bi})};
        case ast::BinaryOp::sub:
          return {pure(ir::Op::fsub, elem, {ar, br}), pure(ir::Op::fsub, elem, {ai, bi})};
        case ast::BinaryOp::mul: {
          const ValueId ac = pure(ir::Op::fmul, elem, {ar, br});
          const ValueId bd = pure(ir::Op::fmul, elem, {ai, bi});
          const ValueId ad = pure(ir::Op::fmul, elem, {ar, bi});
          const ValueId bc = pure(ir::Op::fmul, elem, {ai, br});
          return {pure(ir::Op::fsub, elem, {ac, bd}), pure(ir::Op::fadd, elem, {ad, bc})};
        }
        case ast::BinaryOp::div: {
          const ValueId cc = pure(ir::Op::fmul, elem, {br, br});
          const ValueId dd = pure(ir::Op::fmul, elem, {bi, bi});
          const ValueId denom = pure(ir::Op::fadd, elem, {cc, dd});
          const ValueId ac = pure(ir::Op::fmul, elem, {ar, br});
          const ValueId bd = pure(ir::Op::fmul, elem, {ai, bi});
          const ValueId bc = pure(ir::Op::fmul, elem, {ai, br});
          const ValueId ad = pure(ir::Op::fmul, elem, {ar, bi});
          return {pure(ir::Op::fdiv, elem, {pure(ir::Op::fadd, elem, {ac, bd}), denom}),
                  pure(ir::Op::fdiv, elem, {pure(ir::Op::fsub, elem, {bc, ad}), denom})};
        }
        default: break;
      }
    }
    if (is<ast::ValueInit>(e) || is<ast::DefaultInit>(e)) return {zero(elem), zero(elem)};
    if (is_lvalue(e)) return load_complex(lvalue(e));
    if (is<ast::VariadicBuiltin>(e)) {
      ValueId src = *variadic_builtin(e);
      return load_complex({src, cty});
    }
    if (is<ast::Call>(e) || member_call_expression(e)) {
      Place tmp = materialize_value(e, e, cty);
      return load_complex(tmp);
    }
    unsupported(e, "as a complex value");
  }

  void store_pmd(const Place& p, ValueId off_val) {
    const ast::QualType adj_t = pmf_adj_word_type();
    const ast::QualType slot_ptr_t = facts_.pointer_to(adj_t);
    store({pure(ir::Op::ptr_cast, slot_ptr_t, {p.ptr}, {word(ty(slot_ptr_t))}), adj_t}, off_val, access_flags(p.type));
  }
  ValueId load_pmd(const Place& p) {
    const ast::QualType adj_t = pmf_adj_word_type();
    const ast::QualType slot_ptr_t = facts_.pointer_to(adj_t);
    return load({pure(ir::Op::ptr_cast, slot_ptr_t, {p.ptr}, {word(ty(slot_ptr_t))}), adj_t}, access_flags(p.type));
  }
  ValueId pmd_word(At e) {
    if (is<ast::Paren>(e)) return pmd_word(child(e, get<ast::Paren>(e).operand));
    if (is<ast::DefaultArg>(e)) return pinned([&] { return pmd_word(child(e, get<ast::DefaultArg>(e).arg)); });
    if (is<ast::DefaultSourceContext>(e))
      return with_default_source(e, [&](At arg) { return pmd_word(arg); });
    const ast::QualType adj_t = pmf_adj_word_type();
    if (is<ast::OrderedBinary>(e)) {
      const auto ob = get<ast::OrderedBinary>(e);
      if (ob.op == ast::OrderedOp::comma) {
        discard(child(e, ob.lhs));
        return pmd_word(child(e, ob.rhs));
      }
    }
    if (is<ast::Literal>(e)) {
      const auto lit = get<ast::Literal>(e);
      if (in_.values.is<ast::VMemberPtr>(lit.value)) {
        const auto& mp = in_.values.get<ast::VMemberPtr>(lit.value);
        if (mp.field == ast::VMemberPtr::null_field) return int_constant(adj_t, -1);
        const auto t_mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(lit.info.type));
        const ast::QualType cls_ptr = facts_.pointer_to(t_mp.cls);
        const ast::QualType field_ptr = facts_.pointer_to(t_mp.member);
        const ValueId null_cls = constant(cls_ptr, facts_.null_constant(cls_ptr));
        const std::uint64_t path[] = {1, ir::encode({ir::Step::field, mp.field})};
        const ValueId field_addr = pure(ir::Op::ptr_member, field_ptr, {null_cls}, {word(ty(t_mp.member)), path[0], path[1]});
        ValueId off = pure(ir::Op::ptr_to_int, adj_t, {field_addr});
        if (mp.adjustment != 0) off = pure(ir::Op::add, adj_t, {off, int_constant(adj_t, mp.adjustment)});
        return off;
      }
    }
    if (is<ast::ValueInit>(e) || is<ast::DefaultInit>(e)) return int_constant(adj_t, -1);
    if (is<ast::ImplicitConversion>(e)) {
      const auto c = get<ast::ImplicitConversion>(e);
      const At from = child(e, c.operand);
      if (c.conversion == ast::ConversionKind::null_pointer) {
        if (is_nullptr(info(from).type)) discard(from);
        return int_constant(adj_t, -1);
      }
      if (c.conversion == ast::ConversionKind::lvalue_to_rvalue) return load_pmd(lvalue(from));
      if (c.conversion == ast::ConversionKind::qualification) return pmd_word(from);
      if (c.conversion == ast::ConversionKind::base_to_derived) {
        const ValueId v = pmd_word(from);
        const auto dst_mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(c.info.type));
        const auto src_mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(info(from).type));
        const ast::QualType dst_ptr = facts_.pointer_to(dst_mp.cls);
        const ast::QualType src_ptr = facts_.pointer_to(src_mp.cls);
        const ValueId null_dst = constant(dst_ptr, facts_.null_constant(dst_ptr));
        const std::uint64_t path[] = {1, ir::encode({ir::Step::base, std::to_underlying(c.function)})};
        const ValueId base_addr = pure(ir::Op::ptr_member, src_ptr, {null_dst}, {word(ty(src_mp.cls)), path[0], path[1]});
        const ValueId delta = pure(ir::Op::ptr_to_int, adj_t, {base_addr});
        const ValueId added = pure(ir::Op::add, adj_t, {v, delta});
        const ValueId nonnull = pure(ir::Op::icmp, facts_.bool_type(), {v, int_constant(adj_t, -1)},
                                     {std::to_underlying(ir::Pred::ne)});
        return pure(ir::Op::select, adj_t, {nonnull, added, v});
      }
    }
    if (is_lvalue(e)) return load_pmd(lvalue(e));
    if (is<ast::Call>(e) || member_call_expression(e)) {
      Place tmp = materialize_value(e, e, info(e).type);
      return load_pmd(tmp);
    }
    unsupported(e, "as a pointer-to-data-member value");
  }

  void store_pmf(const Place& p, ValueId ptr_val, ValueId adj_val) {
    const ast::QualType ptr_t = pmf_ptr_word_type(), adj_t = pmf_adj_word_type();
    const ast::QualType byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const ast::QualType bytes_t = facts_.pointer_to(byte);
    const ast::QualType ptr_slot_t = facts_.pointer_to(ptr_t);
    const ast::QualType adj_slot_t = facts_.pointer_to(adj_t);
    store({pure(ir::Op::ptr_cast, ptr_slot_t, {p.ptr}, {word(ty(ptr_slot_t))}), ptr_t}, ptr_val);
    const ValueId raw = pure(ir::Op::ptr_cast, bytes_t, {p.ptr}, {word(ty(bytes_t))});
    const ValueId next = pure(ir::Op::ptr_add, bytes_t, {raw, int_constant(adj_t, facts_.target().pointer_size)},
                              {word(ty(byte))});
    store({pure(ir::Op::ptr_cast, adj_slot_t, {next}, {word(ty(adj_slot_t))}), adj_t}, adj_val);
  }
  std::pair<ValueId, ValueId> load_pmf(const Place& p) {
    const ast::QualType ptr_t = pmf_ptr_word_type(), adj_t = pmf_adj_word_type();
    const ast::QualType byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const ast::QualType bytes_t = facts_.pointer_to(byte);
    const ast::QualType ptr_slot_t = facts_.pointer_to(ptr_t);
    const ast::QualType adj_slot_t = facts_.pointer_to(adj_t);
    const ValueId pv = load({pure(ir::Op::ptr_cast, ptr_slot_t, {p.ptr}, {word(ty(ptr_slot_t))}), ptr_t});
    const ValueId raw = pure(ir::Op::ptr_cast, bytes_t, {p.ptr}, {word(ty(bytes_t))});
    const ValueId next = pure(ir::Op::ptr_add, bytes_t, {raw, int_constant(adj_t, facts_.target().pointer_size)},
                              {word(ty(byte))});
    const ValueId av = load({pure(ir::Op::ptr_cast, adj_slot_t, {next}, {word(ty(adj_slot_t))}), adj_t});
    return {pv, av};
  }
  ValueId pmf_nonnull(ValueId ptr_val, ValueId adj_val) {
    const ast::QualType bt = facts_.bool_type();
    const ast::QualType ptr_t = pmf_ptr_word_type(), adj_t = pmf_adj_word_type();
    const ValueId p_nz = pure(ir::Op::icmp, bt, {ptr_val, int_constant(ptr_t, 0)}, {std::to_underlying(ir::Pred::ne)});
    const ValueId v_bit = pure(ir::Op::and_, adj_t, {adj_val, int_constant(adj_t, 1)});
    const ValueId v_nz = pure(ir::Op::icmp, bt, {v_bit, int_constant(adj_t, 0)}, {std::to_underlying(ir::Pred::ne)});
    return pure(ir::Op::or_, bt, {p_nz, v_nz});
  }
  std::pair<ValueId, ValueId> pmf_words(At e) {
    if (is<ast::Paren>(e)) return pmf_words(child(e, get<ast::Paren>(e).operand));
    if (is<ast::DefaultArg>(e)) return pinned([&] { return pmf_words(child(e, get<ast::DefaultArg>(e).arg)); });
    if (is<ast::DefaultSourceContext>(e))
      return with_default_source(e, [&](At arg) { return pmf_words(arg); });
    const ast::QualType ptr_t = pmf_ptr_word_type(), adj_t = pmf_adj_word_type();
    if (is<ast::OrderedBinary>(e)) {
      const auto ob = get<ast::OrderedBinary>(e);
      if (ob.op == ast::OrderedOp::comma) {
        discard(child(e, ob.lhs));
        return pmf_words(child(e, ob.rhs));
      }
    }
    if (is<ast::Conditional>(e)) {
      const auto c = get<ast::Conditional>(e);
      const ValueId cv = rvalue(child(e, c.condition));
      const ir::BlockId then_b = new_block(), else_b = new_block();
      cond_br(cv, edge(then_b), edge(else_b));
      struct PmfArm {
        ir::BlockId block = ir::BlockId(ir::none);
        ValueId state = ValueId(ir::none);
        std::optional<std::pair<ValueId, ValueId>> words;
        std::vector<Ending> temporaries{};
        bool reaches_join = false;
      };
      auto eval = [&](ir::BlockId entry, At arm_e) -> PmfArm {
        enter(entry);
        temps_.emplace_back();
        std::optional<std::pair<ValueId, ValueId>> words;
        if (cls(info(arm_e).type) == TypeClass::void_) {
          discard(arm_e);
          if (live_) {
            emit(ir::Op::unreachable, {}, {});
            live_ = false;
          }
        } else {
          words = pmf_words(arm_e);
        }
        PmfArm arm{block_, state_, words, std::move(temps_.back()), live_};
        temps_.pop_back();
        if (!arm.reaches_join) arm.temporaries.clear();
        if (!arm.temporaries.empty() && temps_.empty()) throw Unsupported{"a temporary outside a full-expression"};
        return arm;
      };
      ++branches_;
      PmfArm arms[] = {eval(then_b, child(e, c.then_)), eval(else_b, child(e, c.else_))};
      --branches_;
      std::vector<ir::Ty> parameters{ir::Ty::state(), vty(ptr_t), vty(adj_t)};
      for (const auto& arm : arms)
        for (const auto& temporary : arm.temporaries)
          parameters.push_back(vty(facts_.pointer_to(temporary.place.type)));
      const ir::BlockId join = b_.add_block(parameters);
      for (const auto& arm : arms) {
        if (!arm.reaches_join || !arm.words) continue;
        block_ = arm.block;
        state_ = arm.state;
        ir::SuccRef next{join, {state_, arm.words->first, arm.words->second}};
        for (const auto& source : arms)
          for (const auto& temporary : source.temporaries)
            next.args.push_back(&arm == &source ? temporary.place.ptr : zero(facts_.pointer_to(temporary.place.type)));
        emit(ir::Op::br, {}, {}, {}, 0, std::span(&next, 1));
      }
      enter(join);
      uint32_t index = 3;
      for (auto& arm : arms)
        for (auto& temporary : arm.temporaries) {
          temporary.place.ptr = b_.param(join, index++);
          temporary.conditional = true;
          temps_.back().push_back(temporary);
        }
      return {b_.param(join, 1), b_.param(join, 2)};
    }
    if (is<ast::Literal>(e)) {
      const auto lit = get<ast::Literal>(e);
      if (in_.values.is<ast::VMemberPtr>(lit.value)) {
        const auto& mp = in_.values.get<ast::VMemberPtr>(lit.value);
        if (mp.function == ast::EntityId::none) return {int_constant(ptr_t, 0), int_constant(adj_t, 0)};
        if (mp.virtual_slot != ast::VMemberPtr::null_field) {
          const std::int64_t byte_off = std::int64_t(mp.virtual_slot) * facts_.target().pointer_size;
          return {int_constant(ptr_t, byte_off), int_constant(adj_t, (mp.adjustment << 1) | 1)};
        }
        const ast::QualType member_fn = in_.types.get<ast::TMemberPtr>(in_.types.canon(lit.info.type)).member;
        const ValueId fn_ptr = pure(ir::Op::func_addr, facts_.pointer_to(member_fn), {}, {word(mp.function)});
        return {pure(ir::Op::ptr_to_int, ptr_t, {fn_ptr}), int_constant(adj_t, mp.adjustment << 1)};
      }
    }
    if (is<ast::ValueInit>(e) || is<ast::DefaultInit>(e))
      return {int_constant(ptr_t, 0), int_constant(adj_t, 0)};
    if (is<ast::ImplicitConversion>(e)) {
      const auto c = get<ast::ImplicitConversion>(e);
      const At from = child(e, c.operand);
      if (c.conversion == ast::ConversionKind::null_pointer) {
        if (is_nullptr(info(from).type)) discard(from);
        return {int_constant(ptr_t, 0), int_constant(adj_t, 0)};
      }
      if (c.conversion == ast::ConversionKind::lvalue_to_rvalue) return load_pmf(lvalue(from));
      if (c.conversion == ast::ConversionKind::qualification) return pmf_words(from);
      if (c.conversion == ast::ConversionKind::base_to_derived) {
        auto [pv, av] = pmf_words(from);
        const auto dst_mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(c.info.type));
        const auto src_mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(info(from).type));
        const ast::QualType dst_ptr = facts_.pointer_to(dst_mp.cls);
        const ast::QualType src_ptr = facts_.pointer_to(src_mp.cls);
        const ValueId null_dst = constant(dst_ptr, facts_.null_constant(dst_ptr));
        const std::uint64_t path[] = {1, ir::encode({ir::Step::base, std::to_underlying(c.function)})};
        const ValueId base_addr = pure(ir::Op::ptr_member, src_ptr, {null_dst}, {word(ty(src_mp.cls)), path[0], path[1]});
        const ValueId delta = pure(ir::Op::ptr_to_int, adj_t, {base_addr});
        const ValueId shifted = pure(ir::Op::shl, adj_t, {delta, int_constant(adj_t, 1)});
        const ValueId added = pure(ir::Op::add, adj_t, {av, shifted});
        const ValueId nonnull = pmf_nonnull(pv, av);
        return {pv, pure(ir::Op::select, adj_t, {nonnull, added, av})};
      }
    }
    if (is_lvalue(e)) return load_pmf(lvalue(e));
    if (is<ast::Call>(e) || member_call_expression(e)) {
      Place tmp = materialize_value(e, e, info(e).type);
      return load_pmf(tmp);
    }
    unsupported(e, "as a pointer-to-member-function value");
  }
  std::optional<ValueId> pmf_call(At a, const ast::Call& c, At access, std::optional<ValueId> into) {
    const auto ob = get<ast::OrderedBinary>(access);
    const At obj_expr = child(access, ob.lhs);
    const At pmf_expr = child(access, ob.rhs);
    const ValueId raw_obj = ob.op == ast::OrderedOp::arrow_star ? rvalue(obj_expr) : address(obj_expr);
    auto [pmf_ptr, pmf_adj] = pmf_words(pmf_expr);
    const auto mp = in_.types.get<ast::TMemberPtr>(in_.types.canon(info(pmf_expr).type));
    const ast::QualType owner_ptr = facts_.pointer_to(mp.cls);
    const auto mfn = in_.types.get<ast::TFunction>(in_.types.canon(mp.member));
    std::vector<ast::QualType> fn_params{owner_ptr};
    for (ast::QualType pt : in_.seqs.elements(mfn.params)) fn_params.push_back(pt);
    const ast::QualType fn_ty = facts_.interners().intern_type(
        ast::TFunction{mfn.ret, facts_.interners().intern_seq(std::span<const ast::QualType>(fn_params)),
                       mfn.noexcept_, mfn.variadic, ast::Cv::none, ast::RefQual::none, mfn.linkage});
    const ast::QualType fn_ptr_ty = facts_.pointer_to(fn_ty);
    const ast::QualType byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
    const ast::QualType bytes_ty = facts_.pointer_to(byte);
    const ast::QualType adj_t = pmf_adj_word_type();
    const ValueId this_delta = pure(ir::Op::ashr, adj_t, {pmf_adj, int_constant(adj_t, 1)});
    const ValueId obj_bytes = pure(ir::Op::ptr_cast, bytes_ty, {raw_obj}, {word(ty(bytes_ty))});
    const ValueId adj_bytes = pure(ir::Op::ptr_add, bytes_ty, {obj_bytes, this_delta}, {word(ty(byte))});
    const ValueId adj_this = pure(ir::Op::ptr_cast, owner_ptr, {adj_bytes}, {word(ty(owner_ptr))});
    const ValueId is_virt = pure(ir::Op::icmp, facts_.bool_type(),
                                 {pure(ir::Op::and_, adj_t, {pmf_adj, int_constant(adj_t, 1)}), int_constant(adj_t, 0)},
                                 {std::to_underlying(ir::Pred::ne)});
    const ir::BlockId virt_b = new_block(), nonvirt_b = new_block(), call_b = new_block({fn_ptr_ty});
    cond_br(is_virt, edge(virt_b), edge(nonvirt_b));
    enter(virt_b);
    const ast::QualType vptr_ty = facts_.pointer_to(bytes_ty);
    const ValueId vptr = load({pure(ir::Op::ptr_cast, vptr_ty, {adj_bytes}, {word(ty(vptr_ty))}), bytes_ty});
    const ValueId vslot = pure(ir::Op::ptr_add, bytes_ty, {vptr, pmf_ptr}, {word(ty(byte))});
    const ast::QualType fn_slot_ty = facts_.pointer_to(fn_ptr_ty);
    const ValueId vfn = load({pure(ir::Op::ptr_cast, fn_slot_ty, {vslot}, {word(ty(fn_slot_ty))}), fn_ptr_ty});
    br(call_b, {vfn});
    enter(nonvirt_b);
    const ValueId nfn = pure(ir::Op::int_to_ptr, fn_ptr_ty, {pmf_ptr});
    br(call_b, {nfn});
    enter(call_b);
    std::vector<ValueId> args{b_.param(call_b, 1), adj_this};
    if (into) args.push_back(*into);
    uint32_t byval = 0;
    for (ast::Child arg : ast_.children(c.args))
      args.push_back(pass_argument(child(a, arg), args.size() - 1, byval));
    return call_pointer(fn_ty, result_type(c.info), args, byval, into ? 2 : 0);
  }

  // A call to `f`. An implicit object argument precedes the parameters. The arguments following
  // the parameters match the ellipsis ([expr.call]/12), and sema has already promoted them.
  // `byval` and `result_arg` are the call op's masks (ir/ops.cppm); a class result is written
  // through the argument `result_arg` names and gives no value.
  std::optional<ValueId> call_fn(ast::EntityId f, ast::QualType result, std::span<const ValueId> args,
                                 ImplicitObject object = ImplicitObject::none, bool void_ = false,
                                 uint32_t byval = 0, uint32_t result_arg = 0,
                                 ir::Flags flags = 0) {
    // The selected arm has a normal cleanup edge. An exception would also need to destroy
    // any completed argument, older condition temporaries and, during cleanup, the result.
    if (selection_unwinds() && !std::ranges::binary_search(fn_.nonthrowing_functions, f))
      throw Unsupported{"a potentially throwing call in a class initializer selection"};
    std::vector<ir::Ty> results;
    if (args.size() > 32) throw Unsupported{"a call with more than 32 arguments"};
    const bool abi_returns_this = !result_arg && facts_.returns_this(f);
    bool has_value = !void_ && !result_arg && cls(result) != TypeClass::void_;
    if (has_value) results.push_back(vty(result));
    else if (abi_returns_this) results.push_back(vty(facts_.pointer_to(ast::builtin(facts_.interners(), ast::Builtin::void_))));
    std::size_t through_ellipsis = 0;
    std::size_t hidden = (object != ImplicitObject::none ? 1 : 0) + (result_arg ? 1 : 0);
    const auto named = facts_.ellipsis_after(f);
    if (named && args.size() > hidden + *named)
      through_ellipsis = args.size() - hidden - *named;
    std::uint64_t imms[] = {word(f), through_ellipsis, byval, result_arg};
    if (!facts_.is_constexpr(f)) flags |= ir::bit(ir::Flag::not_constexpr);
    // Constant evaluation rejects a non-constexpr call itself ([expr.const]). Check the
    // receiver only when the interpreter could enter an ordinary member's body.
    if (object == ImplicitObject::member && !(flags & ir::bit(ir::Flag::not_constexpr)))
      stateful(ir::Op::obj__check_receiver, {}, args.first(1));
    if (named) flags |= ir::bit(ir::Flag::variadic);
    ir::NodeId n = call_node(ir::Op::call, ir::Op::invoke, results, args, imms, flags,
                             !std::ranges::binary_search(fn_.nonthrowing_functions, f));
    if (has_value) return b_.result(n, 1);
    return std::nullopt;
  }

  // `c ? x : y` ([expr.cond]): a join with the chosen value, or for a glvalue the chosen object.
  struct Chosen {
    std::optional<ValueId> value;
    Place place;
  };
  Chosen conditional(At a, bool glvalue, std::optional<ast::QualType> load_type = std::nullopt) {
    auto c = get<ast::Conditional>(a);
    ast::QualType t = load_type.value_or(c.info.type);
    bool has_value = glvalue || cls(t) != TypeClass::void_;
    ast::QualType jt = glvalue ? facts_.pointer_to(t) : t;
    ValueId cv = rvalue(child(a, c.condition));
    ir::BlockId then_b = new_block(), else_b = new_block();
    const bool bit_field_result = glvalue && c.info.bit_width != 0;
    Place bit_field{};
    cond_br(cv, edge(then_b), edge(else_b));
    auto operand = [&](At x) -> std::optional<ValueId> {
      if (!has_value) {
        discard(x);
        return {};
      }
      if (cls(info(x).type) == TypeClass::void_) {
        // This arm is a throw-expression and never supplies a value to the join.
        discard(x);
        emit(ir::Op::unreachable, {}, {});
        live_ = false;
        return {};
      }
      if (!glvalue) return load_type ? load_glvalue(x, t) : rvalue(x);
      Place place = lvalue(x);
      if (!bit_field_result) return place.ptr;
      // The only arm that reaches the join owns the enclosing record pointer.
      bit_field = place;
      return {};
    };
    ++branches_;
    ArmExit arms[] = {evaluate_arm(then_b, [&] { return operand(child(a, c.then_)); }),
                      evaluate_arm(else_b, [&] { return operand(child(a, c.else_)); })};
    --branches_;
    auto value = join_arms(arms, has_value && !bit_field_result ? std::optional(jt) : std::nullopt);
    if (!has_value) return {};
    if (bit_field_result) return {std::nullopt, bit_field};
    ValueId v = *value;
    return {glvalue ? std::nullopt : std::optional(v), {v, t}};
  }

  // The object a glvalue designates ([basic.lval]).
  Place lvalue(At a) {
    Position here(*this, a.offset);
    ast::ExprInfo ei = info(a);
    if (ei.category == ast::ValueCategory::prvalue) unsupported(a, "as a prvalue where a glvalue is expected");
    ast::QualType t = ei.type;
    if (is<ast::CoAwait>(a)) return co_await_(a, [&](At r) { return lvalue(r); });
    if (is<ast::CoroParam>(a)) {
      // A parameter itself, not its copy ([dcl.fct.def.coroutine]/9, /13).
      const auto local = get<ast::CoroParam>(a).local;
      if (!coroutine_ || local >= coroutine_->originals.size() || !coroutine_->originals[local])
        unsupported(a, "naming a parameter outside a coroutine's prologue");
      return *coroutine_->originals[local];
    }
    if (is<ast::LocalRef>(a)) {
      uint32_t i = get<ast::LocalRef>(a).local;
      if (i >= slots_.size()) unsupported(a, "naming a local that is not declared yet");
      if (!openmp_reduction_globals_.empty()) {
        const auto entity = in_.seqs.at(fn_.body.locals, i).entity;
        if (entity != ast::EntityId::none)
          if (const auto partial = openmp_global_reduction(entity)) return *partial;
      }
      if (!slots_[i]) {
        const ast::LocalRec rec = in_.seqs.at(fn_.body.locals, i);
        if (rec.entity != ast::EntityId::none && !facts_.is_reference(rec.type))
          return static_place(rec);
        unsupported(a, "naming a local that is not declared yet");
      }
      Place p = *slots_[i];
      if (auto binding = jump_bindings_.find(i); binding != jump_bindings_.end()) p.ptr = load(binding->second.address);
      return p;
    }
    // A derived class's object as its direct base's ([conv.ptr]/3, [dcl.init.ref]): the base
    // subobject, named by the base class's entity.
    if (is<ast::ImplicitConversion>(a)) {
      const auto c = get<ast::ImplicitConversion>(a);
      if (c.conversion == ast::ConversionKind::derived_to_base) {
        Place p = lvalue(child(a, c.operand));
        if (const auto index = facts_.virtual_base_index(facts_.class_entity(p.type), c.function))
          return {virtual_base_address(a, p.ptr, facts_.pointer_to(t), *index), t};
        return subobject(p, ir::Step::base, std::to_underlying(c.function), t);
      }
      if (c.conversion == ast::ConversionKind::base_to_derived)
        return {derived_address(a, t, /*pointer=*/false), t};
      if (c.conversion == ast::ConversionKind::reinterpret) {
        // [expr.reinterpret.cast]/11: the same object through a glvalue of another type.
        Place p = lvalue(child(a, c.operand));
        const auto ptr_type = facts_.pointer_to(t);
        return {pure(ir::Op::ptr_reinterpret, ptr_type, {p.ptr}, {word(ty(ptr_type))}), t};
      }
      if (c.conversion == ast::ConversionKind::qualification) {
        // An explicit xvalue cast preserves storage while carrying the target type's qualifiers.
        Place p = lvalue(child(a, c.operand));
        if (!same_type(p.type, t)) {
          const auto ptr_type = facts_.pointer_to(t);
          p.ptr = pure(ir::Op::ptr_cast, ptr_type, {p.ptr}, {word(ty(ptr_type))});
        }
        p.type = t;
        return p;
      }
    }
    if (is<ast::DeclRef>(a)) {
      auto d = get<ast::DeclRef>(a);
      ast::QualType ptr = facts_.pointer_to(t);
      // A namespace-scope reference's symbol holds its referent's address ([dcl.ref]).
      if (d.reference) return {load({pure(ir::Op::global, facts_.pointer_to(ptr), {}, {word(d.entity)}), ptr}), t};
      // A function designator's address is the function's ([conv.func], [expr.unary.op]).
      if (cls(t) == TypeClass::function) return {pure(ir::Op::func_addr, ptr, {}, {word(d.entity)}), t};
      // A namespace-scope variable: its address is a constant of the entity ([basic.stc.static]).
      return global_place(d.entity, t);
    }
    // [expr.typeid]: the type_info object, a namespace-scope object of the runtime or the unit.
    if (is<ast::TypeidStatic>(a)) return global_place(get<ast::TypeidStatic>(a).object, t);
    if (is<ast::TypeidDynamic>(a)) return {typeid_dynamic(a), t};
    if (is<ast::DynamicCastReference>(a)) return {dynamic_cast_reference(a), t};
    if (is<ast::Literal>(a)) {
      // A string literal names a static array object ([lex.string]).
      ast::ConstId addr = facts_.string_address(get<ast::Literal>(a).value);
      return {constant(facts_.pointer_to(t), addr), t};
    }
    if (is<ast::Paren>(a)) return lvalue(child(a, get<ast::Paren>(a).operand));
    if (is<ast::DefaultArg>(a)) return pinned([&] { return lvalue(child(a, get<ast::DefaultArg>(a).arg)); });
    if (is<ast::DefaultSourceContext>(a)) return with_default_source(a, [&](At arg) { return lvalue(arg); });
    if (is<ast::Unary>(a)) {
      auto u = get<ast::Unary>(a);
      At o = child(a, u.operand);
      if (u.op == ast::UnaryOp::deref) return {rvalue(o), t};
      if ((u.op == ast::UnaryOp::real_part || u.op == ast::UnaryOp::imag_part) && is_complex(info(o).type)) {
        Place p = lvalue(o);
        const ast::QualType elem = complex_elem(p.type);
        const ast::QualType elem_ptr = facts_.pointer_to(elem);
        ValueId slot = pure(ir::Op::ptr_cast, elem_ptr, {p.ptr}, {word(ty(elem_ptr))});
        if (u.op == ast::UnaryOp::imag_part)
          slot = pure(ir::Op::ptr_add, elem_ptr, {slot, int_constant(pmf_adj_word_type(), 1)}, {word(ty(elem))});
        return {slot, t};
      }
      if (u.op == ast::UnaryOp::pre_inc || u.op == ast::UnaryOp::pre_dec) return unary_update(o, u.op).place;
      unsupported(a, "as a glvalue");
    }
    if (is<ast::Subscript>(a)) {
      // [expr.sub]: `E1[E2]` is `*(E1 + E2)`, with E1 sequenced before E2.
      auto s = get<ast::Subscript>(a);
      At base = child(a, s.base), index = child(a, s.index);
      ValueId x = rvalue(base);
      ValueId y = rvalue(index);
      bool base_is_ptr = cls(info(base).type) == TypeClass::pointer;
      ValueId p = base_is_ptr ? x : y, i = base_is_ptr ? y : x;
      return {pure(ir::Op::ptr_add, facts_.pointer_to(t), {p, i}, {word(ty(t))}), t};
    }
    if (is<ast::Member>(a)) {
      // [expr.ref]: the member subobject of the object, or of the object the pointer points to;
      // for a reference member, the object it refers to.
      auto m = get<ast::Member>(a);
      At o = child(a, m.object);
      ValueId base = m.arrow ? rvalue(o) : lvalue(o).ptr;
      auto owner = m.arrow ? facts_.pointee(info(o).type) : info(o).type;
      if (!m.reference) return subobject({base, owner}, ir::Step::field, m.field, t);
      Place ref = subobject({base, owner}, ir::Step::field, m.field, facts_.pointer_to(t));
      return {load(ref), t};
    }
    if (is<ast::Materialize>(a)) return materialize(a);
    if (is<ast::Call>(a) || member_call_expression(a)) {
      auto v = is<ast::Call>(a) ? call(a) : member_call(a);
      return {*v, t};  // a call returning a reference designates the object it refers to
    }
    if (is<ast::Assign>(a)) return assign(a);
    if (is<ast::Conditional>(a)) return conditional(a, true).place;
    if (is<ast::OrderedBinary>(a)) {
      auto o = get<ast::OrderedBinary>(a);
      if (o.op == ast::OrderedOp::comma) {
        discard(child(a, o.lhs));
        return lvalue(child(a, o.rhs));
      }
      if (o.op == ast::OrderedOp::dot_star || o.op == ast::OrderedOp::arrow_star) {
        const At lhs_e = child(a, o.lhs), rhs_e = child(a, o.rhs);
        if (is_wasm_pmd(info(rhs_e).type)) {
          const ValueId base_ptr = o.op == ast::OrderedOp::arrow_star ? rvalue(lhs_e) : address(lhs_e);
          const ValueId off = pmd_word(rhs_e);
          const ast::QualType byte = ast::builtin(facts_.interners(), ast::Builtin::unsigned_char);
          const ast::QualType bytes_t = facts_.pointer_to(byte);
          const ValueId raw = pure(ir::Op::ptr_cast, bytes_t, {base_ptr}, {word(ty(bytes_t))});
          const ValueId shifted = pure(ir::Op::ptr_add, bytes_t, {raw, off}, {word(ty(byte))});
          const ast::QualType res_ptr = facts_.pointer_to(o.info.type);
          return {pure(ir::Op::ptr_cast, res_ptr, {shifted}, {word(ty(res_ptr))}), o.info.type};
        }
        unsupported(a, "with a pointer-to-member value");
      }
    }
    unsupported(a, "as a glvalue");
  }

  // The RHS is already converted. Convert the old value to the computation
  // type and the result back to the destination type ([expr.assign], N3096 §6.5.16.2).
  ValueId compound_value(At a, ast::AssignOp op, ast::QualType destination, ast::QualType computation,
                         ValueId old, ValueId rhs, ast::QualType rhs_type, ir::Flags left_flags = 0) {
    using enum ast::AssignOp;
    if (cls(destination) == TypeClass::pointer) {
      if (op != add && op != sub) unsupported(a, "on a pointer");
      return pointer_arith(op == add ? ast::BinaryOp::add : ast::BinaryOp::sub,
                           destination, destination, old, rhs_type, rhs);
    }
    if (op == add && cls(destination) == TypeClass::bool_ && cls(computation) == TypeClass::pointer) {
      const auto offset = arithmetic(destination, facts_.int_type(), old);
      const auto sum = pointer_arith(ast::BinaryOp::add, computation, facts_.int_type(), offset, rhs_type, rhs);
      return pure(ir::Op::tobool, destination, {sum});
    }
    const ValueId lhs = arithmetic(destination, computation, old);
    ValueId result{};
    if (op == shl || op == shr) {
      result = shift(op == shl, computation, lhs, rhs, left_flags);
    } else {
      const auto binary_op = [&] {
        using B = ast::BinaryOp;
        switch (op) {
          case mul: return B::mul;
          case div: return B::div;
          case rem: return B::rem;
          case add: return B::add;
          case sub: return B::sub;
          case bit_and: return B::bit_and;
          case bit_xor: return B::bit_xor;
          case bit_or: return B::bit_or;
          default: unsupported(a, "as a scalar compound assignment");
        }
      };
      result = arith(binary_op(), computation, lhs, rhs);
    }
    if (cls(destination) == TypeClass::bool_) return pure(ir::Op::tobool, destination, {result});
    return arithmetic(computation, destination, result);
  }

  ValueId scalar_assign(At a) {
    const auto s = get<ast::ScalarAssign>(a);
    if (s.op == ast::AssignOp::trivial_class_copy) unsupported(a, "as a scalar assignment result");
    const bool compound = s.op != ast::AssignOp::assign;
    const At rhs = child(a, s.rhs);
    Place destination;
    ValueId old{}, value{};
    unsequenced(std::array{child(a, s.lhs), rhs}, [&](std::size_t i, At operand) {
      if (i == 0) {
        destination = lvalue(operand);
        if (compound) old = load(destination);
      } else {
        value = rvalue(operand);
      }
    }, /*reads_first=*/compound);
    if (compound) {
      const auto flags = s.op == ast::AssignOp::shl ? c_left_shift_flags(s.computation) : 0;
      value = compound_value(a, s.op, destination.type, s.computation, old, value, info(rhs).type, flags);
    }
    value = stored_value(destination, child(a, s.lhs), value);
    store(destination, value);
    return value;
  }

  // `a = b` and `a op= b` ([expr.assign]): the right operand is sequenced before the left. In a
  // compound assignment the right operand already has the computation type (for shifts, its own
  // promoted type); the left is loaded once, converted to it, and the result converted back.
  Place assign(At a) {
    auto s = get<ast::Assign>(a);
    // An array is assigned as a whole only in a defaulted or implicit assignment operator's definition.
    if (cls(s.info.type) == TypeClass::record || s.op == ast::AssignOp::trivial_class_copy) return assign_class(a);
    if (is_wasm_pmf(s.info.type) && s.op == ast::AssignOp::assign) {
      auto [pv, av] = pmf_words(child(a, s.rhs));
      Place p = lvalue(child(a, s.lhs));
      store_pmf(p, pv, av);
      return p;
    }
    if (is_wasm_pmd(s.info.type) && s.op == ast::AssignOp::assign) {
      const ValueId off = pmd_word(child(a, s.rhs));
      Place p = lvalue(child(a, s.lhs));
      store_pmd(p, off);
      return p;
    }
    if (is_complex(s.info.type) && s.op == ast::AssignOp::assign) {
      auto [re, im] = complex_parts(child(a, s.rhs));
      Place p = lvalue(child(a, s.lhs));
      store_complex(p, re, im);
      return p;
    }
    const At rhs = child(a, s.rhs);
    ValueId v = rvalue(rhs);
    Place p = lvalue(child(a, s.lhs));
    if (s.op != ast::AssignOp::assign)
      v = compound_value(a, s.op, p.type, s.computation, load(p), v, info(rhs).type);
    store(p, v);
    return p;
  }

  // Assignment of a class object by its trivial copy assignment operator ([class.copy.assign]):
  // from a glvalue, a copy of its object; from a braced list (a constructor call, for a class
  // with constructors) or a call's result, a copy of the temporary it initializes
  // ([expr.assign]/9), which ends with the full-expression
  // ([class.temporary]).
  Place assign_class(At a) {
    auto s = get<ast::Assign>(a);
    if (s.op != ast::AssignOp::trivial_class_copy) unsupported(a, "without proven trivial copy assignment");
    At rhs = child(a, s.rhs);
    ast::QualType t = s.computation;
    std::optional<Place> temp;
    Place src;
    // A call's result is an object of its own, the temporary it initializes ([stmt.return]).
    if (is_lvalue(rhs)) {
      src = lvalue(rhs);
    } else if (is<ast::InitList>(rhs) || is<ast::ValueInit>(rhs) || is<ast::CtorCall>(rhs) ||
               selects_class_initializer(rhs)) {
      bool zeroed = value_initializes(rhs);
      temp = begin_object(t, zeroed ? ir::Init::zero : ir::Init::indeterminate, ir::Storage::temporary);
      {
        const bool selection = selects_class_initializer(rhs);
        SelectionGuard guard(*this, selection, true);
        initialize(*temp, rhs, zeroed, selection);
      }
      ValueId ops[] = {temp->ptr};
      std::uint64_t imms[] = {word(ty(t))};
      stateful(ir::Op::obj__begin, {}, ops, imms);
      src = *temp;
    } else {
      src = class_source(rhs);
    }
    Place p = lvalue(child(a, s.lhs));
    copy(p, src);
    if (temp) {
      ValueId ops[] = {temp->ptr};
      stateful(ir::Op::obj__end, {}, ops);
      std::uint64_t imms[] = {std::to_underlying(ir::Storage::temporary)};
      stateful(ir::Op::dealloc, {}, ops, imms);
    }
    return p;
  }

  // ------------------------------------------------------------------ state

  const ast::Interners& in_;
  const ast::Ast& ast_;
  const FunctionInput& fn_;
  F& facts_;
  ir::Builder b_;
  ir::FunctionDebug debug_;  // by emission id until `run` remaps it
  ir::BlockId block_{};
  ValueId state_{};
  bool live_ = false;
  uint32_t loc_ = 0;
  std::vector<std::vector<Ending>> scopes_;
  std::vector<std::uint32_t> scope_ids_;  // parallel to scopes_, for jumps (`LabelInfo`)
  std::uint32_t next_scope_ = 0;
  std::vector<Loop> loops_;
  std::vector<Cases> cases_;                       // the switches being generated, innermost last
  std::map<ast::NameId, LabelInfo> labels_;
  std::vector<PendingGoto> gotos_;                 // before their labels
  std::vector<std::optional<Place>> slots_;  // by local index
  std::vector<std::pair<ast::EntityId, Place>> openmp_reduction_globals_;
  const std::set<uint32_t>* planned_bypasses_;
  ConstantByteCapture* capture_;
  std::set<uint32_t> bypassed_locals_;       // discovered from scope transitions during first emission
  struct JumpBinding {
    Place address;  // points to the address of the current instance
    std::size_t debug_index = 0;
  };
  std::map<uint32_t, JumpBinding> jump_bindings_;
  std::optional<ValueId> this_;              // a non-static member function's `this`
  std::optional<ValueId> vtt_;               // a base-object variant's VTT (`FunctionInput::vtt_parameter`)
  ast::EntityId pending_constructor_table_ = ast::EntityId::none;  // installed before the first member
  std::optional<Place> result_;              // the object a class result initializes
  uint32_t byval_params_ = 0, result_param_ = 0;  // as ir::Function's
  // The coroutine being emitted (`coroutine_body`): the scope of the frame's objects, the block
  // that evaluates the final await, the next suspend point's index, and the parameters'
  // objects, which `CoroParam` names.
  struct Coroutine {
    std::size_t frame_depth = 0;
    ir::BlockId final_block{};
    std::uint32_t next_index = 1;
    At deallocation{};
    std::vector<std::optional<Place>> originals;
  };
  std::optional<Coroutine> coroutine_;
  std::vector<std::vector<Ending>> temps_;   // the open full-expressions' temporaries
  std::vector<At> epilogue_;                 // a destructor's DestroyMember statements
  std::optional<Ending> abandoned_result_;  // a completed result while its return still cleans up
  std::optional<Ending> completed_local_;    // completed just before its initializer's temporary cleanup
  int branches_ = 0;                         // conditionally evaluated operands entered
  bool selecting_initializer_ = false;      // class initializer selection and its cleanup
  // Whether an exception from a call in the selected arm could unwind through this frame's
  // cleanups. Only a certified hosted catch or cleanup frame has unwind information with
  // cleanups: an exception reaching any other frame terminates there ([except.terminate]), and
  // a cleanup-free frame has nothing to destroy (#219).
  bool selection_unwinds() const {
    return selecting_initializer_ && fn_.exceptions_enabled && (fn_.hosted_catch || fn_.cleanup_call != ast::NodeId::none);
  }
  bool selecting_return_ = false;           // a return selection requires checked class copies
  bool in_static_init_ = false;              // evaluating a static or namespace-scope dynamic initializer
  bool in_aggregate_default_ = false;        // evaluating a selected default member initializer
  bool unwinding_ = false;                   // calls may unwind to landing pads (FunctionInput)
  bool catching_ = false;                    // try blocks get handlers (`FunctionInput::catches`)
  bool handled_ = false;                     // and a call or throw unwinds to one
  std::vector<Try> tries_;
  bool throws_ = false;                      // FunctionIr::throws
  bool unwind_incomplete_ = false;           // and something the pads cannot express may throw
  int cleaning_ = 0;                         // ending objects' lifetimes (`Cleaning`)
  const NormalDestruction* normal_destruction_ = nullptr;
  bool in_unwind_cleanup_ = false;
  int unmodeled_ = 0;                        // building objects the stacks do not record (`Unmodeled`)
  std::uint32_t obligations_ = 0;            // the last `Obligation` entry's id
  std::map<std::vector<PadKey>, ir::BlockId> pads_;
  std::optional<ir::BlockId> resume_pad_;
  std::optional<ir::BlockId> terminate_pad_;  // a noexcept frame's, for its try blocks (#2454)
  std::optional<ir::BlockId> handler_init_terminate_pad_;  // catches an exception from initializing a handler parameter
  int pinned_ = 0;                           // depth inside trees from other items (`Position`)
  uint32_t source_line_ = 0;                 // outermost active default argument's invocation line
  ast::ConstId source_descriptor_ = ast::ConstId::none;  // its descriptor address
};

template <Facts F>
std::expected<FunctionIr, Refusal> function_ir(const ast::Interners& in, const FunctionInput& fn, F& facts) {
  // BOOTSTRAP: contracts: `pre` on a function template is dropped when it is instantiated through
  // an import (STATUS), so the precondition is asserted here. A dependent tree cannot reach IR
  // generation (ast.md §3.7); the check joins this one once #33 has dependent kinds.
  contract_assert(in.ast.contains(fn.body.tree));
  return Gen<F>(in, fn, facts).run();
}

template <Facts F>
std::expected<FunctionIr, Refusal> constant_byte_capture_ir(const ast::Interners& in, const FunctionInput& fn,
                                                           F& facts, ConstantByteCapture& capture) {
  contract_assert(fn.thunk && fn.entity == ast::EntityId::none);
  return Gen<F>(in, fn, facts, nullptr, &capture).run();
}

}  // namespace ycxx::irgen
