// `lower`: L1 to L2 (optimization design §2.1, §2.3's last column; #26). C++ is erased:
//   - C++ scalar types become `iN`, `ptr`, `f32` and `f64` by their size from `layout`; `bool` is
//     `i1` as a value and one byte in memory. A 128-bit integer is an `i128` whatever the target;
//     `legalize` expands what the target lacks (#1172). Only where the calling convention passes
//     one in two 64-bit words does `lower` split it;
//   - access paths and pointer arithmetic become byte offsets from `layout`;
//   - automatic and temporary `alloc`s become `alloca` frame objects, an `erroneous` or `zero`
//     initial state becomes stores of zero (the erroneous value is zero on every target), an
//     `indeterminate` one nothing;
//   - lifetime markers, `union.activate` and unsequenced-group markers are dropped (the slice
//     gives every frame object its own slot, so there is no stack-slot liveness to record yet);
//   - `is_const_eval` is `false` and `consteval_br` takes its runtime edge; blocks only the
//     consteval edge reached are dropped;
//   - a result narrower than `config.min_result_bits` is returned extended to it and truncated by
//     the caller; arguments and parameters keep their width, and a call records which arguments
//     are signed, so code generation can extend them as the calling convention places them
//     (Apple arm64 extends register arguments to 32 bits but packs stack arguments by size), and
//     how many of them the callee's ellipsis matches, which the calling convention may place
//     apart (Apple arm64 puts them on the stack).
//
// This is the α-slice subset (epic #39): what C-like functions need. Any other op is an error
// naming the node, not a silent miscompile. Aggregates are memory only: `alloc`, access paths and
// `copy` (δ, #86). Native Linux `int` throws use a certified cleanup-free frame (#578).
// Not yet: `switch`, exception handlers and cleanups, coroutines,
// vptr loads, poison for indeterminate reads beyond "no store".
export module ycxx.ir.lower;

import std;
import ycxx.ast.target;
import ycxx.ir;
import ycxx.ir.l2;

namespace ycxx::ir {

// What `lower` needs from the `layout` query (AST design Part D) until types and constants (#33)
// provide it. Each answer is a pure function of its key.
export enum class TypeKind : std::uint8_t { void_, boolean, integer, pointer, array, record, function, other, floating, member_pointer, complex };

export struct TypeLayout {
  TypeKind kind = TypeKind::other;
  std::uint64_t size = 0;
  std::uint32_t align = 1;
  bool is_signed = false;  // integers
  QualType pointee{};      // pointers: the pointed-to type
  // Records: trivially copyable for calls ([class.temporary]/3): a trivial, non-deleted copy or
  // move constructor and destructor, so the target's convention may pass it in registers.
  bool trivial_calls = true;
  bool empty = false;  // records: no non-static data members
  // Records: a homogeneous floating-point aggregate (AAPCS64 §5.9.5): `hfa` members, 1 to 4, at
  // any depth and through arrays, all of one floating type `hfa_bytes` bytes wide; 0 otherwise.
  std::uint8_t hfa = 0;
  std::uint8_t hfa_bytes = 0;
  // Records: the bytes a trivial copy writes, nvsize (Itanium §2.4), none for an empty class: not
  // the tail padding a derived class's members may occupy when the object is a base subobject.
  std::uint64_t data = 0;
  bool contains_member_pointer = false;  // a scalar member pointer or an aggregate containing one
  // Records: the bits of each INTEGER or SSE eightbyte in the supported AMD64 slice, zero
  // otherwise, and of those the SSE ones (psABI §3.2.3).
  std::uint8_t sysv_eightbytes = 0;
  std::uint8_t sysv_sse_eightbytes = 0;
  bool sysv_stack_record = false;  // by-value MEMORY argument and hidden-pointer result
  bool sysv_x87_record = false;    // X87 then X87UP: by-value MEMORY argument and a result in ST0
  bool sysv_empty_record = false;  // a call-trivial empty record classified as NO_CLASS
  // Linux: a call-trivial record whose bases and members, through arrays, are all such records
  bool no_data_record = false;
  bool copy_abi_unknown = false;  // records whose defaulted copy has unresolved triviality
  bool calls_abi_uncertain = false;  // records whose non-triviality for calls is not established
  bool layout_uncertain = false;     // records whose source layout directives are not applied
  bool contains_explicit_alignment = false;  // a class-head requirement raises this object or a subobject's alignment
  bool unusable_class_alignment = false;  // no native object layout under the selected compatibility mode
  ast::FloatFormat format = ast::FloatFormat::none;  // floating: the value's format, not its size
  // WebAssembly BasicCABI record classification (populated when targeting WebAssembly):
  bool wasm_empty = false;                   // ignored in calls and returns (0 params / 0 results)
  l2::Type wasm_singleton = l2::Type::state; // state = indirect; else unwrapped scalar type
};

export struct SubObject {
  std::uint64_t offset = 0;  // from the start of the enclosing object
  QualType type{};
  ast::BitField bit_field{};
};

// A constant's value: an integral, bool or null pointer value, a floating value's encoding, or the
// address of an entity's object (a variable, a string literal) plus a byte offset. An integer
// converts to one.
export struct ConstValue {
  std::int64_t bits = 0;            // the value (a 128-bit one's low half), or the offset from `base`
  std::int64_t high = 0;            // a 128-bit integer's high half
  std::optional<EntityId> base{};   // an address constant
  bool is_function = false;         // true when `base` names a function entity (Wasm table index)
  constexpr ConstValue(std::int64_t v = 0) : bits(v), high(v < 0 ? -1 : 0) {}
  constexpr ConstValue(std::int64_t low, std::int64_t high) : bits(low), high(high) {}
  constexpr ConstValue(EntityId e, std::int64_t offset, bool fn = false)
      : bits(offset), base(e), is_function(fn) {}
};

export template <class L>
concept layout_source = requires(const L& l, QualType t, PathStep s, ConstId c) {
  { l.type(t) } -> std::convertible_to<TypeLayout>;
  { l.step(t, s) } -> std::convertible_to<SubObject>;     // [class.mem], [dcl.array]
  { l.constant(c) } -> std::convertible_to<ConstValue>;
};

// The Itanium runtime for certified Linux throws, keyed by normalized exception object type.
// A record payload is represented by the address of its staged object in L1.
export struct ThrowRuntime {
  EntityId allocate;
  EntityId throw_;
  EntityId free = EntityId::none;  // `__cxa_free_exception`
  std::map<QualType, EntityId> type_info{};
  // The complete-object destructor of each class built in place that has a nontrivial one.
  std::map<QualType, EntityId> class_destructor{};
};

export struct CatchAllRuntime {
  EntityId begin;
  EntityId end;
  EntityId resume;
  // `void __cxa_rethrow()` (Itanium C++ ABI §2.5.4), for `throw;` in a function with landing
  // pads (`LowerConfig::unwind_cleanups`); none for a hosted handler.
  EntityId rethrow = EntityId::none;
  // The `type_info` of each supported handler type, keyed by the unqualified object type.
  std::map<QualType, EntityId> type_info{};
  // `void std::terminate() noexcept` for the frame's terminate pads ([except.terminate]).
  EntityId terminate = EntityId::none;
  EntityId object = EntityId::none;  // `__cxa_get_exception_ptr`, for copy-initialized class parameters
};

// Target and function facts `lower` reads.
export struct LowerConfig {
  std::uint32_t min_result_bits = 32;  // narrower integer results are returned extended to this
  // A class trivially copyable for calls of at most this many bytes passes and returns in that
  // many 8-byte integer registers, rounded up; any other class by the address of an object
  // (AAPCS64 §6.8.2 rules B.3, C.10–C.12, §6.9; Itanium C++ ABI §3.1.2).
  std::uint32_t composite_in_registers = 16;
  // The integer argument registers. A class that needs more of them than are left goes whole on
  // the stack, and the registers left go unused (AAPCS64 C.11): `lower` fills them with words no
  // one reads.
  std::uint32_t int_arg_registers = 8;
  // The floating-point argument registers, likewise for a homogeneous floating-point aggregate,
  // which passes and returns one member per register (AAPCS64 C.2–C.3, §6.9).
  std::uint32_t float_arg_registers = 8;
  // Use the System V AMD64 integer aggregate classification and argument placement.
  bool sysv_amd64 = false;
  // The alignment a coroutine frame's storage has: `operator new(std::size_t)` gives
  // `__STDCPP_DEFAULT_NEW_ALIGNMENT__` ([dcl.fct.def.coroutine]/10, [basic.stc.dynamic.allocation]).
  std::uint64_t coroutine_frame_alignment = 16;
  // Whether native atomics access naturally aligned 1-, 2-, 4- and 8-byte integers.
  bool atomic8 = false;
  bool atomic16 = false;
  bool atomic32 = false;
  bool atomic64 = false;
  // An empty one-byte class argument takes an integer register as any one-byte class does, as
  // GCC passes it (on arm64 Darwin, and on AArch64 Linux); Apple's Darwin convention omits it.
  bool passes_empty_argument = false;
  // AAPCS64 as Linux has it passes an empty class of any size as the composite of its bytes,
  // as Clang 23 does: two subobjects of one empty base take a register (#641).
  bool passes_empty_records = false;
  // AAPCS64 as Linux has it, without Apple's deviations: a 16-byte-aligned argument starts at an
  // even-numbered register (C.8), and each stack argument takes an 8-byte slot (C.16).
  bool aapcs64_even_registers = false;
  bool eight_byte_stack_slots = false;
  // Homebrew GCC 16.2 on Apple arm64 leaves a four-byte record tail
  // available to the following packed stack argument (#5033).
  bool darwin_gcc_record_tail = false;
  // `va_arg` reads AAPCS64's `va_list` record (§B.4), which `va_start` fills from the register
  // save area code generation keeps for a variadic definition.
  bool aapcs64_va_list = false;
  // A binary128 floating type (AArch64 Linux's `long double`) is an `f128`, passed in a floating
  // register as AAPCS64 has it, with its arithmetic left to the runtime (`legalize`).
  bool binary128 = false;
  // A 128-bit integer passes and returns as two 64-bit integer words, low first: in registers
  // when two are left, else whole in 16-byte-aligned stack (AMD64 psABI §3.2.3; AAPCS64 C.9,
  // and C.8's even-numbered register where `aapcs64_even_registers` asks for it, not on Apple's
  // convention). Unset for a calling
  // convention with 128-bit registers, which takes the `i128` itself.
  bool int128_in_words = true;
  // The Itanium C++ ABI runtime of a hosted Linux target's `throw` and handlers (x86-64, AArch64).
  const ThrowRuntime* throw_runtime = nullptr;
  std::optional<CatchAllRuntime> catch_all{};
  EntityId cleanup_resume = EntityId::none;
  // Lower every `invoke` and `resume` as a protected call (`l2::Op::unwind_br`) and a call to
  // `cleanup_resume` (Itanium C++ ABI §2.5.3), for local cleanups on a hosted Itanium target.
  bool unwind_cleanups = false;
  // For an immediate function whose native body cannot execute, use this L1 origin
  // for a single unreachable terminator after classifying its entry ABI.
  std::optional<NodeId> unreachable_body{};
  // Width of `l2::Type::ptr` in bytes (4 on wasm32, 8 on 64-bit targets).
  std::uint8_t pointer_bytes = 8;
  // Use the WebAssembly Basic C ABI.
  bool wasm_abi = false;
  // Whether the function being lowered is variadic (Wasm appends a trailing varargs buffer ptr).
  bool variadic = false;
  // Whether the function returns `this` (Wasm C1/C2/D1/D2 constructors and destructors).
  bool returns_this = false;
  // Whether the function returns a bare 128-bit scalar (`i128`/`f128`) via prepended sret on Wasm.
  bool wasm_indirect_scalar_return = false;
  // Expected direct Wasm return type for non-void functions whose body has no reachable `Op::ret`.
  std::optional<l2::Type> wasm_direct_result{};
};

export enum class Amd64ArgumentKind : std::uint8_t { integer, sse, stack };

export struct Amd64ArgumentLocation {
  Amd64ArgumentKind kind;
  std::uint32_t index;
};

// AMD64 psABI §3.2.3. Register classes advance independently. A group of INTEGER
// eightbytes that does not fit uses consecutive stack slots and leaves the GPRs available.
// A MEMORY argument requests zero register words. An x87 value (class X87 and X87UP) always
// passes in memory, in two 16-byte-aligned stack words.
export class Amd64ArgumentPlan {
 public:
  static constexpr std::uint32_t integer_registers = 6;
  static constexpr std::uint32_t sse_registers = 8;

  Amd64ArgumentLocation place(l2::Type type, std::uint32_t register_words = 1,
                              std::uint32_t stack_words = 1, std::uint32_t stack_align_words = 1) {
    if (type == l2::Type::f80) register_words = 0, stack_words = 2, stack_align_words = 2;
    const bool sse = l2::is_float(type);
    auto& used = sse ? sse_used_ : integer_used_;
    const auto limit = sse ? sse_registers : integer_registers;
    if (register_words != 0 && used + register_words <= limit) {
      const auto first = used;
      used += register_words;
      return {sse ? Amd64ArgumentKind::sse : Amd64ArgumentKind::integer, first};
    }
    stack_used_ = (stack_used_ + stack_align_words - 1) / stack_align_words * stack_align_words;
    const auto first = stack_used_;
    stack_used_ += stack_words;
    return {Amd64ArgumentKind::stack, first};
  }

  // Take `integer` GPRs and `sse` XMM registers together, if both classes have enough left.
  bool reserve(std::uint32_t integer, std::uint32_t sse) {
    if (integer_used_ + integer > integer_registers || sse_used_ + sse > sse_registers) return false;
    integer_used_ += integer;
    sse_used_ += sse;
    return true;
  }

  std::uint32_t stack_slots() const { return stack_used_; }
  std::uint32_t used_integer_registers() const { return integer_used_; }
  std::uint32_t used_sse_registers() const { return sse_used_; }

 private:
  std::uint32_t integer_used_ = 0;
  std::uint32_t sse_used_ = 0;
  std::uint32_t stack_used_ = 0;
};

export struct LowerError {
  NodeId node{};
  std::string message;
};

export template <layout_source L>
std::expected<l2::Function, LowerError> lower(const Function& f, EntityId name, const L& layout,
                                              const LowerConfig& config = {});

// A coroutine's unsplit body (it has a `coro.start`) lowers to three functions sharing one frame
// (docs/design/coroutines.md): the ramp, which is the coroutine's own entity, and the resume and
// destroy functions, `void(void*)` of the frame, which the frame's first two words address. The
// entities of those two are `pieces`.
export bool is_coroutine(const Function& f);
export struct CoroutinePieces {
  l2::Function ramp, resume, destroy;
};
export template <layout_source L>
std::expected<CoroutinePieces, LowerError> lower_coroutine(const Function& f, EntityId name,
                                                           std::array<EntityId, 2> pieces, const L& layout,
                                                           const LowerConfig& config = {});

}  // namespace ycxx::ir

namespace ycxx::ir {

namespace detail {

struct WasmVarArg {
  ValueId value{none};
  l2::Type type = l2::Type::i32;
  std::uint64_t size = 0;
  std::uint32_t align = 1;
};

ValueId wasm_align_ptr(l2::Builder& b, ValueId ptr, std::uint32_t align, std::uint8_t ptr_bytes,
                       std::span<const Origin> origin);
std::pair<ValueId, ValueId> wasm_emit_va_arg(l2::Builder& b, ValueId state, ValueId cursor, l2::Type fetch,
                                             std::uint64_t size, std::uint32_t align, std::uint8_t ptr_bytes,
                                             std::span<const Origin> origin);
std::pair<ValueId, ValueId> wasm_emit_va_arg_addr(l2::Builder& b, ValueId state, ValueId cursor,
                                                  std::uint64_t size, std::uint32_t align, std::uint8_t ptr_bytes,
                                                  std::span<const Origin> origin);
ValueId wasm_emit_varargs_buffer(l2::Builder& b, ValueId& state, std::span<const WasmVarArg> args,
                                 std::uint8_t ptr_bytes, std::uint32_t& frame_objects,
                                 std::span<const Origin> origin);

}  // namespace detail

// Encode grouped INTEGER arguments in the flat L2 list. Prefix the spills with the
// register arguments of each class, filling unused GPR slots to keep spills on the stack.
// An SSE spill implies all XMM argument registers are already used.
class Amd64ArgumentOrder {
 public:
  Amd64ArgumentLocation add(std::uint32_t first, l2::Type type, std::uint32_t register_words = 1,
                            std::uint32_t stack_words = 1, std::uint32_t stack_align_words = 1) {
    const auto location = plan_.place(type, register_words, stack_words, stack_align_words);
    if (location.kind == Amd64ArgumentKind::stack) {
      stack_.insert(stack_.end(), location.index - stack_end_, none);  // the words that align it
      // An f80 is one value in two words; a class's words are values of one word each.
      const std::uint32_t values = type == l2::Type::f80 ? 1 : stack_words;
      for (std::uint32_t w = 0; w < values; ++w) stack_.push_back(first + w);
      stack_end_ = location.index + (type == l2::Type::f80 ? 2 : stack_words);
    } else {
      auto& registers = location.kind == Amd64ArgumentKind::sse ? sse_ : integer_;
      for (std::uint32_t w = 0; w < register_words; ++w) registers.push_back(first + w);
    }
    return location;
  }

  // A record's `pieces` eightbytes, the SSE ones marked in `sse` by piece: all in registers when
  // both classes have enough left, else its `stack_words` words whole on the stack, leaving the
  // registers for later arguments (psABI §3.2.3).
  bool add_class(std::uint32_t first, std::uint32_t pieces, std::uint8_t sse, std::uint32_t stack_words,
                 std::uint32_t stack_align_words) {
    const auto sse_words = std::uint32_t(std::popcount(sse));
    if (plan_.reserve(pieces - sse_words, sse_words)) {
      for (std::uint32_t w = 0; w < pieces; ++w) ((sse >> w) & 1 ? sse_ : integer_).push_back(first + w);
      return true;
    }
    add(first, l2::Type::i64, 0, stack_words, stack_align_words);
    return false;
  }

  std::vector<std::uint32_t> order() && {
    if (!stack_.empty()) integer_.resize(Amd64ArgumentPlan::integer_registers, none);
    integer_.insert(integer_.end(), sse_.begin(), sse_.end());
    integer_.insert(integer_.end(), stack_.begin(), stack_.end());
    return std::move(integer_);
  }

 private:
  Amd64ArgumentPlan plan_;
  std::vector<std::uint32_t> integer_, sse_, stack_;
  std::uint32_t stack_end_ = 0;  // the stack words `stack_` covers
};

bool is_coroutine(const Function& f) {
  return std::ranges::contains(f.nodes, Op::coro__start, &Node::op);
}

// Which of a coroutine's three functions a lowering makes.
enum class Piece : std::uint8_t { ramp, resume, destroy };

// How a coroutine's unsplit body splits, and its frame (docs/design/coroutines.md, D3–D5): computed
// once, so the three functions agree on it by construction.
//   - The ramp is what the entry reaches without entering the body at `coro.start`; the body is
//     what `coro.start`'s first successor reaches. They share no block.
//   - Resume starts at the body or at a suspend point's resume successor, destroy at a suspend
//     point's destroy successor, each by the index `coro.save` stored. Each is what its starts
//     reach by ordinary edges: a suspend point returns, or tail-calls, instead of branching.
//   - The frame holds the resume and destroy functions' addresses, the promise at the offset the
//     ABI fixes, the suspend index, then, largest alignment first: each `alloc` of the body
//     outside a save window, each of the ramp the body uses, and a slot for each value a block
//     other than its own uses. A body block reloads such a value at its start; one defined in the
//     body is stored where it is defined, one defined in the ramp just before `coro.start`.
struct CoroutinePlan {
  struct Target {
    std::uint32_t index;
    BlockId block;  // L1
  };
  std::array<EntityId, 2> pieces{EntityId::none, EntityId::none};
  NodeId start{}, begin{};
  ValueId memory{}, promise{};
  std::vector<std::uint8_t> ramp, body;            // per L1 block
  std::vector<std::int64_t> object;                // per L1 node: a frame object's offset, or -1
  std::vector<std::int64_t> slot;                  // per L1 value: its slot's offset, or -1
  std::vector<l2::Type> slot_type;                 // per L1 value with a slot
  std::vector<std::uint8_t> store_at_definition;   // per L1 value: a body value with a slot
  std::vector<ValueId> at_start;                   // ramp values stored before `coro.start`
  std::vector<std::vector<ValueId>> reload;        // per L1 block: values reloaded at its start
  std::vector<Target> resume_targets, destroy_targets;  // by index
  std::uint64_t index_offset = 0, size = 0;
};

template <layout_source L>
class Lowering {
 public:
  Lowering(const Function& f, EntityId name, const L& layout, const LowerConfig& config)
      : f_(f), name_(name), layout_(layout), config_(config), map_(f.values.size(), ValueId(none)) {
    b_.set_pointer_bytes(config_.pointer_bytes);
  }

  void set_piece(Piece piece, const CoroutinePlan& plan) {
    piece_ = piece;
    plan_ = &plan;
  }

  std::expected<l2::Function, LowerError> run() {
    reachable();
    for (BlockId b : f_.block_ids())
      if (block_map_[raw(b)] != none)
        for (NodeId n : f_.nodes_of(b))
          if (f_.node(n).op == Op::eh__match && !(f_.node(n).flags & bit(Flag::catch_all))) selector_slot_ = ValueId(none);
    if (plan_ && piece_ != Piece::ramp) {
      if (auto e = dispatch(); !e) return std::unexpected(e.error());
    }
    for (BlockId b : f_.block_ids()) {
      if (block_map_[raw(b)] == none) continue;
      if (auto e = block(b); !e) return std::unexpected(e.error());
    }
    const std::uint32_t actual_landing_base = std::uint32_t(b_.peek().blocks.size());
    const std::uint32_t delta = actual_landing_base - landing_base_;
    if (delta != 0) {
      landing_base_ = actual_landing_base;
      if (catch_edges_) {
        if (catch_edges_->cleanup) {
          catch_edges_->landing = l1_actual_block_[raw(catch_edges_->handler)];
        } else {
          catch_edges_->landing = BlockId(raw(catch_edges_->landing) + delta);
          catch_edges_->resume = BlockId(raw(catch_edges_->resume) + delta);
        }
      }
      for (auto& landing : landings_) landing.block = BlockId(raw(landing.block) + delta);
      for (const std::uint32_t si : landing_succ_patches_)
        b_.set_target(si, BlockId(raw(b_.peek().succs[si].target) + delta));
      for (const auto& [si, l1_target] : l1_succ_patches_) b_.set_target(si, l1_actual_block_[raw(l1_target)]);
    }
    if (catch_edges_ && !catch_edges_->cleanup) emit_catch_dispatch();
    emit_landing_pads();
    std::vector<l2::Type> final_results = results_.value_or(std::vector<l2::Type>{});
    if (!results_) {
      if (config_.wasm_direct_result) final_results = {*config_.wasm_direct_result};
      else if (config_.returns_this) final_results = {T::ptr};
    }
    l2::Function out = b_.finish(std::move(final_results));
    out.indirect_result = indirect_result_;
    out.handler_chains = std::move(handler_chains_);
    out.type_table = std::move(type_table_);
    out.pointer_bytes = config_.pointer_bytes;
    if (!function_symbols_.empty()) {
      std::ranges::sort(function_symbols_);
      const auto dup = std::ranges::unique(function_symbols_);
      function_symbols_.erase(dup.begin(), dup.end());
      out.function_symbols = std::move(function_symbols_);
    }
    return out;
  }

 private:
  using T = l2::Type;
  using Op2 = l2::Op;
  static constexpr const char* alignment_error = "the requested class alignment has no usable object layout";

  struct ClassPieces {
    std::uint32_t words = 0;
    T type = T::i64;
    std::uint64_t size = 0;
    std::uint8_t sysv_chunks = 0;
    std::uint8_t sysv_sse = 0;  // of `sysv_chunks`, the SSE eightbytes
    std::uint8_t pointer_bytes = 8;
    bool narrow_tail = false;  // keep the eight-byte stride of preceding words

    // A single INTEGER or SSE eightbyte can follow an initial NO_CLASS eightbyte.
    std::uint32_t chunk(std::uint32_t word) const { return word + (sysv_chunks == 2 ? 1 : 0); }
    std::uint64_t offset(std::uint32_t word) const { return chunk(word) * l2::bytes(type, pointer_bytes); }
    std::uint64_t width(std::uint32_t word) const {
      return std::min<std::uint64_t>(l2::bytes(type, pointer_bytes), size - offset(word));
    }
    // The L2 type of piece `word`. An SSE eightbyte is a double, or a float when only 4 of its
    // bytes are the object's; a double carries two floats' bits.
    T type_at(std::uint32_t word) const {
      if (narrow_tail && word + 1 == words) return T::i32;
      if (!((sysv_sse >> chunk(word)) & 1)) return type;
      return width(word) == 4 ? T::f32 : T::f64;
    }
  };

  const Function& f_;
  EntityId name_;
  const L& layout_;
  LowerConfig config_;
  l2::Builder b_;
  std::vector<ValueId> map_;  // L1 value → L2 value
  std::vector<std::uint32_t> block_map_;
  std::vector<BlockId> l1_actual_block_;
  std::vector<std::pair<std::uint32_t, BlockId>> l1_succ_patches_;
  std::vector<std::uint32_t> landing_succ_patches_;
  struct CatchEdges {
    NodeId invoke;
    BlockId normal, handler;  // L1 blocks
    BlockId landing, resume;  // additional L2 blocks
    bool cleanup = false;
  };
  std::optional<CatchEdges> catch_edges_;
  // `unwind_cleanups`: each invoke's or throw's landing pad, an L2 block after those of L1's
  // blocks. A throw's call does not return, so its `unwind_br` continues at an L2 block of its own
  // that is unreachable, the next one.
  struct Landing {
    BlockId block;   // L2
    BlockId target;  // the L1 unwind destination
    NodeId invoke;
    BlockId normal;  // the L1 normal destination; none for a throw
  };
  std::vector<Landing> landings_;
  // The handler chains and type table of the function's unwinding calls (`l2::Function`), and
  // each L1 unwind destination's chain: its `unwind_br` action.
  std::vector<std::vector<std::int32_t>> handler_chains_;
  std::vector<EntityId> type_table_;
  std::map<std::uint32_t, std::uint32_t> chain_of_;
  // The frame's `i32` selector slot, which each landing stores and each class handler's `eh.match`
  // reads (#2454): present once lowering of the entry block made it, `none` before.
  std::optional<ValueId> selector_slot_;
  std::uint32_t landing_base_ = 0;
  std::uint32_t landing_blocks_ = 0;  // the L2 blocks `landings_` takes
  std::optional<std::vector<T>> results_;
  NodeId at_{};                   // the L1 node being lowered
  // The class result: returned in registers from this frame object, or passed indirectly.
  std::optional<ValueId> result_object_;
  std::uint32_t indirect_result_ = 0;
  ClassPieces result_pieces_;
  std::uint32_t frame_objects_ = 0;  // the ABI's own frame objects, numbered apart from L1's allocs
  // Wasm: prepended sret pointer for bare 128-bit scalar returns, trailing varargs buffer pointer,
  // and entities referenced as function addresses.
  std::optional<ValueId> scalar_result_ptr_;
  std::optional<ValueId> wasm_va_buf_;
  std::vector<EntityId> function_symbols_;
  // A coroutine's piece: its plan, the frame parameter of resume and destroy, and the L1 state
  // a frame slot's store follows.
  Piece piece_ = Piece::ramp;
  const CoroutinePlan* plan_ = nullptr;
  ValueId frame_ = ValueId(none);
  ValueId state_ = ValueId(none);

  // Blocks reachable from the entry, `consteval_br` taking only its runtime edge. A coroutine's
  // piece takes its own blocks (`CoroutinePlan`), after the blocks that dispatch on the index.
  void reachable() {
    block_map_.assign(f_.blocks.size(), none);
    l1_actual_block_.assign(f_.blocks.size(), BlockId(none));
    if (config_.unreachable_body) {
      block_map_[0] = 0;
      landing_base_ = 1;
      return;
    }
    std::vector<std::uint8_t> seen(f_.blocks.size());
    std::vector<std::uint32_t> work;
    std::uint32_t next = 0;
    if (!plan_ || piece_ == Piece::ramp) {
      work.push_back(0);
    } else {
      const auto& targets = piece_ == Piece::resume ? plan_->resume_targets : plan_->destroy_targets;
      for (const auto& t : targets) work.push_back(raw(t.block));
      next = targets.size() > 1 ? std::uint32_t(targets.size()) - 1 : 1;  // `dispatch`'s blocks
    }
    for (std::uint32_t b : work) seen[b] = 1;
    while (!work.empty()) {
      std::uint32_t b = work.back();
      work.pop_back();
      NodeId t = f_.terminator(BlockId(b));
      auto succs = f_.succs_of(t);
      const Op op = f_.node(t).op;
      // A suspend point returns or tail-calls; `coro.start` calls the body.
      if (plan_ && (op == Op::coro__suspend || op == Op::coro__transfer)) continue;
      for (std::uint32_t i = 0; i < succs.size(); ++i) {
        if (op == Op::consteval_br && i == 0) continue;
        if (op == Op::coro__start && i == 0) continue;
        std::uint32_t s = raw(succs[i].target);
        if (!seen[s]) {
          seen[s] = 1;
          work.push_back(s);
        }
      }
    }
    for (std::uint32_t b = 0; b < f_.blocks.size(); ++b)
      if (seen[b]) block_map_[b] = next++;
    landing_base_ = next;
  }

  std::unexpected<LowerError> fail(std::string why) const { return std::unexpected(LowerError{at_, std::move(why)}); }

  TypeLayout layout(QualType t) const { return layout_.type(t); }

  std::expected<T, std::string> type_of(QualType t) const {
    TypeLayout l = layout(t);
    switch (l.kind) {
      case TypeKind::boolean: return T::i1;
      case TypeKind::pointer: return T::ptr;
      case TypeKind::member_pointer: return std::unexpected("pointer-to-member values are not supported yet");
      case TypeKind::complex: return std::unexpected("complex values are passed indirectly");
      case TypeKind::integer:
        if (auto i = l2::int_of_bits(l.size * 8); i && *i != T::i1) return *i;
        return std::unexpected(std::format("T{}: no integer type of {} bytes", raw(t), l.size));
      case TypeKind::floating:
        // By format: x86-64's `__float128` is binary128 in 16 bytes too, which its back end does not
        // lower yet.
        if (l.format == ast::FloatFormat::binary32) return T::f32;
        if (l.format == ast::FloatFormat::binary128 && config_.binary128) return T::f128;
        if (l.format == ast::FloatFormat::binary64) return T::f64;
        if (l.format == ast::FloatFormat::x87_extended && config_.sysv_amd64) return T::f80;
        return std::unexpected(std::format("T{}: no code generation for a floating type of {} bytes in this format",
                                           raw(t), l.size));
      default: return std::unexpected(std::format("T{}: not a scalar type (not in the α subset)", raw(t)));
    }
  }
  // The type of a value in memory: `bool` is a byte.
  static T memory_type(T t) { return t == T::i1 ? T::i8 : t; }

  QualType cxx(ValueId v) const { return f_.value(v).type.type; }
  bool is_signed(ValueId v) const { return layout(cxx(v)).is_signed; }

  std::array<Origin, 1> origin() const { return {Origin{name_, at_}}; }

  ValueId emit1(Op2 op, T t, std::initializer_list<ValueId> ops, std::initializer_list<std::uint64_t> imms = {},
                Flags flags = 0) {
    auto o = origin();
    return b_.value(op, t, ops, imms, flags, o);
  }
  ValueId constant(T t, std::int64_t v) { return emit1(Op2::const_, t, {}, {std::uint64_t(normalize(t, v))}); }

  T ptr_int() const { return l2::ptr_int(config_.pointer_bytes); }

  // Sign-extends `v` from the width of `t`, so equal constants have equal immediates.
  std::int64_t normalize(T t, std::int64_t v) const {
    std::uint32_t n = l2::bits(t, config_.pointer_bytes);
    if (n == 0 || n >= 64) return v;
    if (n == 1) return v & 1;
    std::uint64_t m = (std::uint64_t(1) << n) - 1;
    std::uint64_t u = std::uint64_t(v) & m;
    if (u >> (n - 1)) u |= ~m;
    return std::int64_t(u);
  }

  bool in_words(T t) const { return t == T::i128 && config_.int128_in_words; }
  bool param_in_words(T t) const { return in_words(t) || (t == T::f128 && config_.wasm_abi); }
  bool return_in_words(T t) const { return !config_.wasm_abi && in_words(t); }
  // The words a 128-bit value passes in, and the value they make.
  std::array<ValueId, 2> words(ValueId v) {
    return {emit1(Op2::trunc, T::i64, {v}), emit1(Op2::high, T::i64, {v})};
  }
  ValueId pair(ValueId low, ValueId high, T t = T::i128) { return emit1(Op2::pair, t, {low, high}); }
  // An x87 value from its encoding: the significand and the sign and exponent.
  ValueId f80(std::int64_t significand, std::int64_t sign_exponent) {
    return pair(constant(T::i64, significand), constant(T::i64, sign_exponent & 0xffff), T::f80);
  }

  // Integer `v` of type `from` to type `to`: extended by `sign`, or truncated.
  ValueId resize(ValueId v, T to, bool sign) {
    T from = b_.peek().type(v);
    if (from == to) return v;
    if (to == T::i1) return emit1(Op2::icmp, T::i1, {v, constant(from, 0)}, {std::to_underlying(Pred::ne)});
    if (l2::bits(from, config_.pointer_bytes) < l2::bits(to, config_.pointer_bytes))
      return emit1(from == T::i1 || !sign ? Op2::zext : Op2::sext, to, {v});
    return emit1(Op2::trunc, to, {v});
  }

  // The ABI form of a result: integers narrower than `min_result_bits` extended to it.
  std::optional<T> abi_type(T t) const {
    if (l2::is_int(t) && l2::bits(t, config_.pointer_bytes) < config_.min_result_bits)
      return l2::int_of_bits(config_.min_result_bits);
    return std::nullopt;
  }

  // The byte offset of `path` inside an object of type `t`.
  std::uint64_t offset(QualType t, std::span<const std::uint64_t> path) const {
    std::uint64_t off = 0;
    for (std::uint64_t w : path) {
      SubObject s = layout_.step(t, decode_step(w));
      off += s.offset;
      t = s.type;
    }
    return off;
  }
  ValueId add_offset(ValueId p, std::uint64_t off) {
    if (off == 0) return p;
    return emit1(Op2::ptradd, T::ptr, {p, constant(ptr_int(), std::int64_t(off))});
  }

  // Load only the bytes intersecting the field. The enclosing allocation unit can also contain
  // a separate ordinary member, which is a distinct memory location ([intro.memory]).
  ValueId load_field(ValueId state, ValueId base, const SubObject& field) {
    const ast::BitField bits = field.bit_field;
    const auto field_type = layout(field.type);
    const T storage = field_type.size == 8 ? T::i64 : T::i32;
    ValueId packed = constant(storage, 0);
    for (std::uint32_t i = 0; i < bits.bytes(); ++i) {
      ValueId p = add_offset(base, field.offset + i);
      ValueId byte = emit1(Op2::load, T::i8, {state, p}, {0});
      ValueId v = resize(byte, storage, false);
      if (i != 0) v = emit1(Op2::shl, storage, {v, constant(storage, 8 * i)});
      packed = emit1(Op2::or_, storage, {packed, v});
    }
    if (bits.shift != 0) packed = emit1(Op2::lshr, storage, {packed, constant(storage, bits.shift)});
    const auto storage_width = storage == T::i64 ? 64u : 32u;
    if (bits.width < storage_width) {
      if (field_type.is_signed) {
        const ValueId shift = constant(storage, storage_width - bits.width);
        const ValueId high = emit1(Op2::shl, storage, {packed, shift});
        packed = emit1(Op2::ashr, storage, {high, shift});
      } else {
        packed = emit1(Op2::and_, storage, {packed, constant(storage, std::int64_t(bits.mask() >> bits.shift))});
      }
    }
    if (field_type.kind == TypeKind::boolean) return resize(packed, T::i1, false);
    const T result = field_type.size == 1 ? T::i8 : field_type.size == 2 ? T::i16 : storage;
    return resize(packed, result, false);
  }

  ValueId store_field(ValueId state, ValueId base, const SubObject& field, ValueId value) {
    const ast::BitField bits = field.bit_field;
    const T storage = layout(field.type).size == 8 ? T::i64 : T::i32;
    value = resize(value, storage, false);
    if (bits.shift != 0) value = emit1(Op2::shl, storage, {value, constant(storage, bits.shift)});
    for (std::uint32_t i = 0; i < bits.bytes(); ++i) {
      std::uint8_t mask = std::uint8_t(bits.mask() >> (8 * i));
      ValueId p = add_offset(base, field.offset + i);
      ValueId v = i == 0 ? value : emit1(Op2::lshr, storage, {value, constant(storage, 8 * i)});
      ValueId byte = resize(v, T::i8, false);
      if (mask != 0xff) {
        ValueId previous = emit1(Op2::load, T::i8, {state, p}, {0});
        previous = emit1(Op2::and_, T::i8, {previous, constant(T::i8, std::uint8_t(~mask))});
        byte = emit1(Op2::and_, T::i8, {byte, constant(T::i8, mask)});
        byte = emit1(Op2::or_, T::i8, {previous, byte});
      }
      auto o = origin();
      T result[] = {T::state};
      ValueId operands[] = {state, p, byte};
      std::uint64_t alias[] = {0};  // character-sized access to the object representation
      state = b_.peek().result(b_.emit(Op2::store, result, operands, alias, 0, {}, o));
    }
    return state;
  }
  // The path immediate starting at word `i` of `imms`: its length, then its steps.
  static std::span<const std::uint64_t> path_at(std::span<const std::uint64_t> imms, std::size_t i) {
    return imms.subspan(i + 1, imms[i]);
  }

  std::expected<void, LowerError> block(BlockId b) {
    bool entry = raw(b) == 0;
    bool place_amd64 = entry && config_.sysv_amd64 && (f_.byval_params || has_words(b));
    std::vector<T> params;
    // Words that fill a by-value parameter, or a local destination for a class result.
    struct ClassObject {
      ValueId l1;
      std::uint32_t first;
      bool result;
      ClassPieces pieces;
    };
    std::vector<ClassObject> objects;
    struct JoinedParam {
      ValueId l1;
      std::uint32_t first;
      T type;
    };
    std::vector<JoinedParam> joined;  // 128-bit parameters and their first words
    Amd64ArgumentOrder amd64_args;
    std::vector<std::int64_t> l2_of;  // per L1 parameter: its L2 parameter, or -1
    std::uint32_t j = 0;              // the value parameter's index
    // System V AMD64 & WebAssembly: a memory result takes the first argument after `!state`,
    // ahead of `this` and every declared parameter (psABI §3.2.3; Itanium C++ ABI §3.1.3; Wasm BasicCABI).
    std::optional<ValueId> prepended_result;
    if (entry && (config_.sysv_amd64 || config_.wasm_abi) && f_.result_param) {
      std::uint32_t k = 0;
      for (ValueId p : f_.params_of(b))
        if (f_.value(p).type.kind == TyKind::cxx && ++k == f_.result_param) {
          const QualType pc = layout(cxx(p)).pointee;
          if ((config_.sysv_amd64 && sysv_memory_result(pc)) || (config_.wasm_abi && wasm_memory_result(pc)))
            prepended_result = p;
          break;
        }
    }
    // WebAssembly: a bare 128-bit scalar (`i128` or `f128`) return also uses a prepended sret `ptr`.
    bool wasm_scalar_sret = false;
    if (entry && config_.wasm_abi && !f_.result_param) {
      wasm_scalar_sret = config_.wasm_indirect_scalar_return;
      if (!wasm_scalar_sret) {
        for (BlockId rb : f_.block_ids()) {
          if (block_map_[raw(rb)] == none) continue;
          const NodeId term = f_.terminator(rb);
          if (f_.node(term).op == Op::ret && f_.node(term).nopnd > 1) {
            if (auto rt = type_of(cxx(f_.operands_of(term)[1])); rt && (*rt == T::i128 || *rt == T::f128))
              wasm_scalar_sret = true;
            break;
          }
        }
      }
    }
    bool is_wasm_variadic = false;
    if (entry && config_.wasm_abi) {
      is_wasm_variadic = config_.variadic;
      if (!is_wasm_variadic) {
        for (BlockId rb : f_.block_ids()) {
          if (block_map_[raw(rb)] == none) continue;
          for (NodeId rn : f_.nodes_of(rb))
            if (f_.node(rn).op == Op::va_start) is_wasm_variadic = true;
        }
      }
    }
    for (ValueId p : f_.params_of(b)) {
      if (f_.value(p).type.kind == TyKind::state) {
        l2_of.push_back(std::int64_t(params.size()));
        params.push_back(T::state);
        if ((prepended_result || wasm_scalar_sret) && params.size() == 1) {
          indirect_result_ = std::uint32_t(params.size());  // 1 + its index past `!state`
          if (place_amd64) amd64_args.add(std::uint32_t(params.size()), T::ptr);
          params.push_back(T::ptr);
        }
        continue;
      }
      if (prepended_result && p == *prepended_result) {
        ++j;
        l2_of.push_back(std::int64_t(indirect_result_));
        continue;
      }
      if (f_.value(p).type.kind == TyKind::exn &&
          (config_.unwind_cleanups || (catch_edges_ && b == catch_edges_->handler))) {
        l2_of.push_back(std::int64_t(params.size()));
        params.push_back(T::ptr);
        continue;
      }
      if (f_.value(p).type.kind != TyKind::cxx) return fail("exception and coroutine values are not in the α subset");
      bool result = entry && f_.result_param == j + 1, byval = entry && j < 32 && ((f_.byval_params >> j) & 1);
      ++j;
      if (result || byval) {
        QualType pc = layout(cxx(p)).pointee;
        const TypeLayout object = layout(pc);
        if (object.unusable_class_alignment) return fail(alignment_error);
        if (object.copy_abi_unknown) return fail("defaulted copy ABI classification is unavailable");
        if (config_.wasm_abi && object.layout_uncertain)
          return fail(result ? "unsupported aggregate result layout" : "unsupported aggregate parameter layout");
        if (!config_.sysv_amd64 && !config_.wasm_abi && object.contains_explicit_alignment)
          return fail("AAPCS64: explicitly aligned classes by value are not supported yet");
        if (omits_class_transport(object, result)) {  // the parameter or result still has an object in this frame
          objects.push_back({p, 0, result, {}});
          l2_of.push_back(-1);
          continue;
        }
        ClassPieces pieces = class_pieces(pc, byval ? &amd64_args : nullptr, std::uint32_t(params.size()), byval);
        // A class that is not trivial for calls passes by the address of its object, as on
        // AArch64 (Itanium C++ ABI §3.1.2.3).
        if (config_.sysv_amd64 && !pieces.words && !(byval && !object.trivial_calls))
          return fail("unsupported System V AMD64 aggregate");
        if (result && pieces.words) {
          objects.push_back({p, 0, true, pieces});
          l2_of.push_back(-1);
          continue;
        }
        if (byval && pieces.words) {
          if (!config_.sysv_amd64 && !config_.wasm_abi)
            place_record(params, 1, indirect_result_, pieces, object.align, [](T t) { return t; });
          objects.push_back({p, std::uint32_t(params.size()), false, pieces});
          l2_of.push_back(-1);
          for (std::uint32_t w = 0; w < pieces.words; ++w) params.push_back(pieces.type_at(w));
          continue;
        }
        if (result) indirect_result_ = std::uint32_t(params.size());  // 1 + its index past `!state`
      }
      auto t = type_of(cxx(p));
      if (!t) return fail(t.error());
      if (entry && param_in_words(*t)) {
        if (place_amd64)
          amd64_args.add(std::uint32_t(params.size()), T::i64, 2, 2, 2);
        else if (!config_.wasm_abi)
          align_words(params, 1, indirect_result_, 2, 16, [] { return T::i64; });
        joined.push_back({p, std::uint32_t(params.size()), *t});
        l2_of.push_back(-1);
        params.insert(params.end(), 2, T::i64);
        continue;
      }
      if (place_amd64) amd64_args.add(std::uint32_t(params.size()), *t);
      l2_of.push_back(std::int64_t(params.size()));
      params.push_back(*t);
    }
    std::optional<std::uint32_t> wasm_va_param;
    if (is_wasm_variadic) {
      wasm_va_param = std::uint32_t(params.size());
      params.push_back(T::ptr);
    }
    std::vector<std::uint32_t> index;
    if (place_amd64) {
      index.resize(params.size());
      std::vector<T> ordered{T::state};
      for (std::uint32_t i : std::move(amd64_args).order()) {
        if (i != none) index[i] = std::uint32_t(ordered.size());
        ordered.push_back(i == none ? T::i64 : params[i]);
      }
      params = std::move(ordered);
    }
    // An unwinding invoke's normal block takes the call's state from its edge (`unwind_call`).
    const auto unwinding_normal = std::ranges::find(landings_, b, &Landing::normal);
    if (unwinding_normal != landings_.end()) {
      if (!params.empty()) return fail("an invoke's normal block must be parameterless in L1");
      params = {T::state};
    }
    const bool normal_invoke = catch_edges_ && b == catch_edges_->normal;
    if (normal_invoke) {
      if (!params.empty()) return fail("hosted invoke normal block must be parameterless in L1");
      params = {T::state};
      if (!catch_edges_->cleanup) params.push_back(T::i32);
    }
    if (catch_edges_ && catch_edges_->cleanup && b == catch_edges_->handler) params.push_back(T::i64);
    BlockId nb = b_.begin_block(params);
    l1_actual_block_[raw(b)] = nb;
    if (config_.unreachable_body) {
      at_ = *config_.unreachable_body;
      emit_unreachable();
      return {};
    }
    auto param = [&](std::uint32_t i) { return b_.param(nb, index.empty() ? i : index[i]); };
    if (wasm_scalar_sret) scalar_result_ptr_ = param(1);
    if (wasm_va_param) wasm_va_buf_ = param(*wasm_va_param);
    if (unwinding_normal != landings_.end()) out(unwinding_normal->invoke, 0, param(0));
    if (normal_invoke) {
      out(catch_edges_->invoke, 0, param(0));
      if (!catch_edges_->cleanup) out(catch_edges_->invoke, 1, param(1));
    }
    std::uint32_t i = 0;
    for (ValueId p : f_.params_of(b)) {
      if (l2_of[i] >= 0) map_[raw(p)] = param(std::uint32_t(l2_of[i]));
      ++i;
    }
    for (const JoinedParam& jp : joined) map_[raw(jp.l1)] = pair(param(jp.first), param(jp.first + 1), jp.type);
    if (!objects.empty()) {
      // The objects the words fill, or the class result's object, in this frame.
      ValueId state = map_[raw(*f_.params_of(b).begin())];
      for (const ClassObject& r : objects) {
        TypeLayout l = layout(layout(cxx(r.l1)).pointee);
        ValueId obj = frame_object(l);
        if (r.result) {
          result_object_ = obj;
          result_pieces_ = r.pieces;
        } else {
          for (std::uint32_t w = 0; w < r.pieces.words; ++w)
            state = store_class_piece(state, obj, r.pieces, w, param(r.first + w),
                                      config_.sysv_amd64 || config_.wasm_abi);
        }
        map_[raw(r.l1)] = obj;
      }
      map_[raw(*f_.params_of(b).begin())] = state;
    }
    if (entry && selector_slot_) selector_slot_ = emit1(Op2::alloca, T::ptr, {}, {4, 4, 0x80000000u + frame_objects_++});
    const bool piece = plan_ && piece_ != Piece::ramp;
    if (piece) {
      state_ = ValueId(none);
      for (ValueId p : f_.params_of(b))
        if (f_.value(p).type.kind == TyKind::state) state_ = p;
      if (auto e = reload(b); !e) return e;
      for (ValueId p : f_.params_of(b))
        if (auto e = spill(p); !e) return e;
    }
    for (NodeId n : f_.nodes_of(b)) {
      at_ = n;
      if (auto e = node(n); !e) return e;
      if (!piece) continue;
      for (ValueId r : f_.results_of(n))
        if (f_.value(r).type.kind == TyKind::state) state_ = r;
      for (ValueId r : f_.results_of(n))
        if (auto e = spill(r); !e) return e;
    }
    return {};
  }

  // --- Coroutines (`CoroutinePlan`) -----------------------------------------------------------

 public:
  std::expected<CoroutinePlan, LowerError> plan(std::array<EntityId, 2> pieces);

 private:
  // The frame's address: the resume or destroy function's parameter, or in the ramp, the memory
  // `coro.begin` binds.
  std::expected<ValueId, LowerError> frame() {
    if (piece_ != Piece::ramp) return frame_;
    const ValueId memory = map_[raw(plan_->memory)];
    if (memory == ValueId(none)) return fail("a frame object before the frame's memory is allocated");
    return memory;
  }
  ValueId store_at(ValueId state, ValueId base, std::uint64_t off, ValueId v) {
    if (b_.peek().type(v) == T::i1) v = emit1(Op2::zext, T::i8, {v});
    auto o = origin();
    const T result[] = {T::state};
    const ValueId operands[] = {state, add_offset(base, off), v};
    const std::uint64_t alias[] = {0};
    return b_.peek().result(b_.emit(Op2::store, result, operands, alias, 0, {}, o));
  }
  ValueId load_at(ValueId state, ValueId base, std::uint64_t off, T t) {
    ValueId v = emit1(Op2::load, memory_type(t), {state, add_offset(base, off)}, {0});
    return t == T::i1 ? emit1(Op2::trunc, T::i1, {v}) : v;
  }
  // A value the frame holds whose definition is not in this block: a frame object's address, the
  // frame's own, its size, or a slot's contents.
  std::expected<void, LowerError> reload(BlockId b) {
    for (ValueId v : plan_->reload[raw(b)]) {
      const Value& value = f_.value(v);
      if (!value.param) {
        const NodeId def{value.def};
        const Op op = f_.node(def).op;
        if (op == Op::alloc && plan_->object[raw(def)] >= 0) {
          map_[raw(v)] = add_offset(frame_, std::uint64_t(plan_->object[raw(def)]));
          continue;
        }
        if (op == Op::coro__frame) {
          map_[raw(v)] = frame_;
          continue;
        }
        if (op == Op::coro__size) {
          map_[raw(v)] = constant(T::i64, std::int64_t(plan_->size));
          continue;
        }
      }
      if (plan_->slot[raw(v)] < 0) return fail(std::format("%{} is used in a block of the body without a frame slot", raw(v)));
      if (state_ == ValueId(none)) return fail("a block of the body without a state");
      map_[raw(v)] = load_at(map_[raw(state_)], frame_, std::uint64_t(plan_->slot[raw(v)]), plan_->slot_type[raw(v)]);
    }
    return {};
  }
  // Stores a body value another block uses in its slot, where it is defined.
  std::expected<void, LowerError> spill(ValueId v) {
    if (!plan_->store_at_definition[raw(v)]) return {};
    if (state_ == ValueId(none) || map_[raw(state_)] == ValueId(none)) return fail("a frame slot is stored without a state");
    map_[raw(state_)] = store_at(map_[raw(state_)], frame_, std::uint64_t(plan_->slot[raw(v)]), map_[raw(v)]);
    return {};
  }
  std::expected<void, LowerError> piece_return(ValueId state) {
    if (results_ && !results_->empty()) return fail("a coroutine piece returns nothing");
    results_ = std::vector<T>{};
    const ValueId ops[] = {state};
    b_.emit(Op2::ret, {}, ops, {}, 0, {}, origin());
    return {};
  }
  // The entry of the resume or destroy function: `(!state, ptr frame)`, then a balanced tree of
  // comparisons of the frame's index that branches to the block of each target.
  std::expected<void, LowerError> dispatch() {
    const auto& targets = piece_ == Piece::resume ? plan_->resume_targets : plan_->destroy_targets;
    if (targets.empty()) return fail("a coroutine piece without a start");
    const T params[] = {T::state, T::ptr};
    const BlockId entry = b_.begin_block(params);
    frame_ = b_.param(entry, 1);
    const ValueId state = b_.param(entry, 0);
    const ValueId index = load_at(state, frame_, plan_->index_offset, T::i32);
    using Target = CoroutinePlan::Target;
    // Every block takes the state first, as the back ends require.
    auto edge = [&](const Target& t, ValueId s) -> l2::Builder::SuccArgs {
      return {BlockId(block_map_[raw(t.block)]), {s}};
    };
    auto tree = [&](this auto& self, std::span<const Target> ts, std::uint32_t at, ValueId s) -> std::expected<void, LowerError> {
      if (ts.size() == 1) {
        const l2::Builder::SuccArgs to[] = {edge(ts[0], s)};
        b_.emit(Op2::br, {}, {}, {}, 0, to, origin());
        return {};
      }
      const auto left = ts.first(ts.size() / 2), right = ts.subspan(ts.size() / 2);
      const std::uint32_t left_at = at + 1, right_at = left_at + (left.size() > 1 ? std::uint32_t(left.size()) - 1 : 0);
      const ValueId below = emit1(Op2::icmp, T::i1, {index, constant(T::i32, right[0].index)}, {std::to_underlying(Pred::ult)});
      const l2::Builder::SuccArgs to[] = {left.size() == 1 ? edge(left[0], s) : l2::Builder::SuccArgs{BlockId(left_at), {s}},
                                          right.size() == 1 ? edge(right[0], s) : l2::Builder::SuccArgs{BlockId(right_at), {s}}};
      const ValueId condition[] = {below};
      b_.emit(Op2::cond_br, {}, condition, {}, 0, to, origin());
      for (auto [part, part_at] : {std::pair{left, left_at}, std::pair{right, right_at}}) {
        if (part.size() == 1) continue;
        const T inner[] = {T::state};
        const BlockId block = b_.begin_block(inner);
        if (auto e = self(part, part_at, b_.param(block, 0)); !e) return e;
      }
      return {};
    };
    return tree(std::span(targets), 0, state);
  }
  // `alloc` of a frame object and the coroutine ops; nothing for any other node.
  std::optional<std::expected<void, LowerError>> coroutine_node(NodeId n) {
    const Node& nd = f_.node(n);
    auto imms = f_.imms_of(n);
    const std::expected<void, LowerError> done{};
    switch (nd.op) {
      case Op::alloc: {
        if (plan_->object[raw(n)] < 0) return std::nullopt;
        const auto base = frame();
        if (!base) return std::unexpected(base.error());
        const QualType access{std::uint32_t(imms[0])};
        const TypeLayout l = layout(access);
        if (l.unusable_class_alignment) return fail(alignment_error);
        const ValueId p = add_offset(*base, std::uint64_t(plan_->object[raw(n)]));
        ValueId s = in(n, 0);
        if (Init(imms[2]) != Init::indeterminate) s = zero(s, p, l, l2::typed_alias(access));
        out(n, 0, s);
        out(n, 1, p);
        return done;
      }
      case Op::coro__size:
        out(n, 0, constant(T::i64, std::int64_t(plan_->size)));
        return done;
      case Op::coro__frame: {
        const auto base = frame();
        if (!base) return std::unexpected(base.error());
        out(n, 0, *base);
        return done;
      }
      case Op::coro__begin: {
        if (piece_ != Piece::ramp) return fail("`coro.begin` outside the ramp");
        const auto base = frame();
        if (!base) return std::unexpected(base.error());
        // The header both GCC and Clang lay out: resume, then destroy (docs/design/coroutines.md).
        ValueId s = in(n, 0);
        s = store_at(s, *base, 0, emit1(Op2::symbol, T::ptr, {}, {raw(plan_->pieces[0])}));
        s = store_at(s, *base, 8, emit1(Op2::symbol, T::ptr, {}, {raw(plan_->pieces[1])}));
        s = store_at(s, *base, plan_->index_offset, constant(T::i32, 0));
        out(n, 0, s);
        return done;
      }
      case Op::coro__save: {
        if (piece_ == Piece::ramp) return fail("`coro.save` in the ramp");
        ValueId s = store_at(in(n, 0), frame_, plan_->index_offset, constant(T::i32, std::int64_t(imms[0])));
        // At the final suspend point the resume function's address is null: `done()`.
        if (imms[1]) s = store_at(s, frame_, 0, constant(T::ptr, 0));
        out(n, 0, s);
        return done;
      }
      case Op::coro__start: {
        if (piece_ != Piece::ramp) return fail("`coro.start` outside the ramp");
        const auto base = frame();
        if (!base) return std::unexpected(base.error());
        ValueId s = in(n, 0);
        for (ValueId v : plan_->at_start) {
          if (map_[raw(v)] == ValueId(none)) return fail(std::format("%{}, which the body uses, is not defined before `coro.start`", raw(v)));
          s = store_at(s, *base, std::uint64_t(plan_->slot[raw(v)]), map_[raw(v)]);
        }
        // The body runs in the resume function, from index 0, until it first suspends or ends.
        const T result[] = {T::state};
        const ValueId args[] = {s, *base};
        const std::uint64_t target[] = {raw(plan_->pieces[0]), 0, 0, 0};
        s = b_.peek().result(b_.emit(Op2::call, result, args, target, 0, {}, origin()));
        const auto edge = f_.succs_of(n)[1];
        const l2::Builder::SuccArgs to[] = {{BlockId(block_map_[raw(edge.target)]), {s}}};
        b_.emit(Op2::br, {}, {}, {}, 0, to, origin());
        return done;
      }
      case Op::coro__suspend:
      case Op::coro__end:
        if (piece_ == Piece::ramp) return fail(std::format("`{}` in the ramp", info(nd.op).name));
        return piece_return(in(n, 0));
      case Op::coro__transfer: {
        if (piece_ == Piece::ramp) return fail("`coro.transfer` in the ramp");
        // Resume the other coroutine in this one's place: its resume function, tail-called.
        const ValueId address = in(n, 1);
        const ValueId resume = emit1(Op2::load, T::ptr, {in(n, 0), address}, {0});
        const ValueId ops[] = {in(n, 0), resume, address};
        b_.emit(Op2::tail_call_ind, {}, ops, {}, 0, {}, origin());
        if (results_ && !results_->empty()) return fail("a coroutine piece returns nothing");
        results_ = std::vector<T>{};
        return done;
      }
      default: return std::nullopt;
    }
  }

 private:

  ValueId in(NodeId n, std::size_t i) const { return map_[raw(f_.operands_of(n)[i])]; }
  void out(NodeId n, std::size_t i, ValueId v) { map_[f_.node(n).res0 + i] = v; }
  ValueId l1_result(NodeId n, std::size_t i = 0) const { return ValueId(f_.node(n).res0 + i); }

  void emit_unreachable() {
    auto o = origin();
    b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
  }

  // The selector belongs to the machine landing edge. L1 presents only a selected handler
  // and its exception; neither ABI register becomes an ordinary L1 value.
  void emit_catch_dispatch() {
    const auto& edges = *catch_edges_;
    at_ = edges.invoke;
    const auto o = origin();
    const T landing_params[] = {T::state, T::ptr, T::i64};
    const auto landing = b_.begin_block(landing_params);
    const auto state = b_.param(landing, 0), header = b_.param(landing, 1), selector = b_.param(landing, 2);
    const auto matches = emit1(Op2::icmp, T::i1, {selector, constant(T::i64, 1)}, {std::to_underlying(Pred::eq)});
    const l2::Builder::SuccArgs paths[] = {
      {l1_actual_block_[raw(edges.handler)], {state, header}},
      {edges.resume, {state, header}},
    };
    b_.emit(Op2::cond_br, {}, std::span(&matches, 1), {}, 0, paths, o);
    const T resume_params[] = {T::state, T::ptr};
    const auto resume = b_.begin_block(resume_params);
    const ValueId args[] = {b_.param(resume, 0), b_.param(resume, 1)};
    const std::uint64_t target[] = {raw(config_.catch_all->resume), 0, 0, 0};
    const T result[] = {T::state};
    b_.emit(Op2::call, result, args, target, 0, {}, o);
    b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
  }

  // A call, or an invoke's call (`unwind_call`). Its L2 arguments and results follow the target's
  // calling convention; a class result in registers is stored to its object after the call.
  std::expected<void, LowerError> call(NodeId n) {
    const Node& nd = f_.node(n);
    auto imms = f_.imms_of(n);
    const bool ind = nd.op == Op::call_ind || nd.op == Op::invoke_ind;
    const bool variadic = nd.flags & bit(Flag::variadic);
    std::vector<ValueId> ops{in(n, 0)};
    auto l1ops = f_.operands_of(n);
    if (ind) ops.push_back(in(n, 1));
    Amd64ArgumentOrder amd64_args;
    // The L1 by-value mask counts source arguments. AAPCS64 §6.8
    // can expand each into several positions in the L2 sign mask.
    // Keep the existing SysV scalar path and its separate register limit.
    const auto sign_slots = config_.sysv_amd64 ? 32u : 64u;
    std::uint64_t sext = 0;
    std::uint64_t byval = imms[ind ? 1 : 2], result_arg = imms[ind ? 2 : 3];
    bool place_amd64 = config_.sysv_amd64 && byval;
    for (std::size_t i = ind ? 2 : 1; i < l1ops.size(); ++i)
      if (in_words(b_.peek().type(map_[raw(l1ops[i])]))) place_amd64 |= config_.sysv_amd64;
    // L1's last arguments, which the callee's ellipsis matches.
    const std::size_t named = l1ops.size() - std::size_t(imms[ind ? 0 : 1]);
    const bool wasm_variadic_call = config_.wasm_abi && (nd.flags & bit(Flag::variadic));
    std::vector<detail::WasmVarArg> wasm_va_args;
    std::size_t omitted_ellipsis = 0;     // arguments the ellipsis matches that L2 omits
    std::uint32_t indirect = 0;           // L2's: 1 + the index of the indirect result's address
    std::optional<ValueId> result_dst;    // a class result in registers: where it goes
    ClassPieces result_pieces;
    ValueId state = in(n, 0);
    // WebAssembly: a bare 128-bit scalar (`i128` or `f128`) return uses a prepended sret `ptr`.
    std::optional<T> wasm_scalar_sret_type;
    std::optional<ValueId> wasm_scalar_sret_slot;
    if (config_.wasm_abi && nd.nres == 2 && !result_arg) {
      auto rt = type_of(cxx(l1_result(n, 1)));
      if (!rt) return fail(rt.error());
      if (*rt == T::i128 || *rt == T::f128) {
        wasm_scalar_sret_type = *rt;
        wasm_scalar_sret_slot = emit1(Op2::alloca, T::ptr, {}, {16, 16, 0x80000000u + frame_objects_++});
        ops.push_back(*wasm_scalar_sret_slot);
        indirect = 1;
      }
    }
    // System V AMD64 & WebAssembly: a memory result goes first, as in `block`.
    std::optional<std::size_t> prepended_result;
    if ((config_.sysv_amd64 || config_.wasm_abi) && result_arg) {
      const std::size_t i = (ind ? 2 : 1) + result_arg - 1;
      if (i < l1ops.size()) {
        const QualType pc = layout(cxx(l1ops[i])).pointee;
        if ((config_.sysv_amd64 && sysv_memory_result(pc)) || (config_.wasm_abi && wasm_memory_result(pc))) {
          prepended_result = result_arg - 1;
          if (place_amd64) amd64_args.add(std::uint32_t(ops.size()), T::ptr);
          ops.push_back(map_[raw(l1ops[i])]);
          indirect = 1;
        }
      }
    }
    for (std::size_t i = ind ? 2 : 1, k = 0; i < l1ops.size(); ++i, ++k) {
      if (prepended_result && k == *prepended_result) continue;
      ValueId v = map_[raw(l1ops[i])];
      if (k >= 32) return fail("more than 32 arguments are not in the α subset");
      std::size_t at = ops.size() - (ind ? 2 : 1);  // the argument's L2 index
      const bool class_arg = (byval >> k) & 1, class_result = k + 1 == result_arg;
      if (wasm_variadic_call && i >= named) {
        if (class_arg) {
          const QualType c = layout(cxx(l1ops[i])).pointee;
          const TypeLayout object = layout(c);
          if (object.unusable_class_alignment) return fail(alignment_error);
          if (object.copy_abi_unknown) return fail("defaulted copy ABI classification is unavailable");
          if (object.layout_uncertain) return fail("unsupported aggregate parameter layout");
          if (omits_class_transport(object, false, false)) continue;
          if (object.kind == TypeKind::record && object.wasm_singleton != T::state) {
            const T st = object.wasm_singleton;
            ValueId loaded = emit1(Op2::load, st, {state, v}, {0});
            if (auto abi = abi_type(st)) {
              // Small-integer singletons (i1/i8/i16) occupy a 4-byte, 4-byte-aligned zero-extended i32 slot.
              loaded = resize(loaded, *abi, false);
              wasm_va_args.push_back({loaded, *abi, 4, 4});
            } else {
              wasm_va_args.push_back({loaded, st, object.size, object.align});
            }
          } else {
            // Indirect aggregate in Wasm varargs: caller passes pointer `P` inside the varargs buffer.
            wasm_va_args.push_back({v, T::ptr, config_.pointer_bytes, config_.pointer_bytes});
          }
        } else {
          const TypeLayout al = layout(cxx(l1ops[i]));
          const T vt = b_.peek().type(v);
          if (auto abi = abi_type(vt)) {
            // Narrow scalars (e.g., scoped enums with 1B/2B underlying type) occupy a 4-byte,
            // 4-byte-aligned i32 slot extended according to signedness (`bool` zero-extended).
            const ValueId ext = resize(v, *abi, vt != T::i1 && al.is_signed);
            wasm_va_args.push_back({ext, *abi, 4, 4});
          } else {
            wasm_va_args.push_back({v, vt, al.size, al.align});
          }
        }
        continue;
      }
      QualType c{};
      if (class_arg || class_result) {
        c = layout(cxx(l1ops[i])).pointee;
        const TypeLayout object = layout(c);
        if (object.unusable_class_alignment) return fail(alignment_error);
        if (object.copy_abi_unknown) return fail("defaulted copy ABI classification is unavailable");
        if (config_.wasm_abi && object.layout_uncertain)
          return fail(class_result ? "unsupported aggregate result layout" : "unsupported aggregate parameter layout");
        if (!config_.sysv_amd64 && !config_.wasm_abi && object.contains_explicit_alignment)
          return fail("AAPCS64: explicitly aligned classes by value are not supported yet");
        // AAPCS64 places an argument the ellipsis matches as a named one, a class that holds no
        // data in general registers, as Clang does (#641). Other classes and Apple's stack
        // slots remain (#196); System V AMD64's are checked before lowering.
        if (class_arg && i >= named && !config_.sysv_amd64 &&
            !(config_.passes_empty_records && object.no_data_record && object.size <= 16))
          return fail("a class argument through an ellipsis is not supported yet");
        // L1 already has an object for the argument or result. Omit only its transport.
        if (omits_class_transport(object, class_result, variadic)) {
          omitted_ellipsis += i >= named;
          continue;
        }
      }
      if (class_result) {
        result_pieces = class_pieces(c, nullptr, 0, false);
        if (result_pieces.words) {
          result_dst = v;
          continue;
        }
        if (config_.sysv_amd64) return fail("unsupported System V AMD64 aggregate result");
        indirect = std::uint32_t(at + 1);
      } else if (class_arg) {
        // A class argument represented by pieces of its caller-owned object.
        ClassPieces pieces = class_pieces(c, &amd64_args, std::uint32_t(ops.size()), true);
        if (config_.sysv_amd64 && !pieces.words && !layout(c).trivial_calls) {
          // By the address of the caller's object (Itanium C++ ABI §3.1.2.3), below.
        } else if (pieces.words) {
          if (!config_.sysv_amd64 && !config_.wasm_abi)
            place_record(ops, ind ? 2 : 1, indirect, pieces, layout(c).align, [&](T t) { return constant(t, 0); });
          for (std::uint32_t w = 0; w < pieces.words; ++w)
            ops.push_back(load_class_piece(state, v, pieces, w));
          continue;
        }
        else if (config_.sysv_amd64) return fail("unsupported System V AMD64 aggregate argument");
      }
      if (param_in_words(b_.peek().type(v))) {
        if (i >= named) return fail("128-bit variable arguments are not supported yet");  // #1172
        if (place_amd64)
          amd64_args.add(std::uint32_t(ops.size()), T::i64, 2, 2, 2);
        else if (!config_.wasm_abi)
          align_words(ops, ind ? 2 : 1, indirect, 2, 16, [&] { return constant(T::i64, 0); });
        ops.append_range(words(v));
        continue;
      }
      bool signed_arg = b_.peek().type(v) != T::i1 && b_.peek().type(v) != T::ptr && is_signed(l1ops[i]);
      if (place_amd64) {
        auto location = amd64_args.add(std::uint32_t(ops.size()), b_.peek().type(v));
        if (location.kind == Amd64ArgumentKind::integer && signed_arg)
          sext |= std::uint64_t{1} << location.index;
      } else if (at < sign_slots && signed_arg) {
        sext |= std::uint64_t{1} << at;
      }
      ops.push_back(v);
    }
    auto o = origin();
    if (wasm_variadic_call) {
      const ValueId buf = detail::wasm_emit_varargs_buffer(b_, state, wasm_va_args, config_.pointer_bytes, frame_objects_, o);
      ops[0] = state;
      ops.push_back(buf);
    }
    if (place_amd64) {
      std::vector<ValueId> ordered(ops.begin(), ops.begin() + (ind ? 2 : 1));
      for (std::uint32_t i : std::move(amd64_args).order())
        ordered.push_back(i == none ? constant(T::i64, 0) : ops[i]);
      ops = std::move(ordered);
    } else if (!config_.wasm_abi && ops.size() - (ind ? 2 : 1) > sign_slots) {
      return fail(std::format("more than {} argument registers are not in the α subset", sign_slots));
    }
    std::vector<T> res{T::state};
    for (std::uint32_t w = 0; w < result_pieces.words; ++w) {
      T rt = result_pieces.type_at(w);
      if (config_.wasm_abi)
        if (auto abi = abi_type(rt)) rt = *abi;
      res.push_back(rt);
    }
    std::vector<std::optional<T>> narrow;
    if (!wasm_scalar_sret_slot) {
      for (std::uint32_t i = 1; i < nd.nres; ++i) {
        auto t = type_of(cxx(l1_result(n, i)));
        if (!t) return fail(t.error());
        if (return_in_words(*t)) {  // a single result, in two words
          res.insert(res.end(), 2, T::i64);
          narrow.push_back(std::nullopt);
          continue;
        }
        auto abi = abi_type(*t);
        res.push_back(abi.value_or(*t));
        narrow.push_back(abi ? std::optional(*t) : std::nullopt);
      }
    }
    std::vector<std::uint64_t> im;
    if (!ind) im.push_back(imms[0]);
    im.push_back(sext);
    im.push_back(wasm_variadic_call ? 0 : imms[ind ? 0 : 1] - omitted_ellipsis);  // the L2 arguments the ellipsis matches
    im.push_back(indirect);
    Flags flags = nd.flags & bit(Flag::variadic);
    NodeId c = b_.emit(ind ? Op2::call_ind : Op2::call, res, ops, im, flags, {}, o);
    ValueId after = b_.peek().result(c);
    if (wasm_scalar_sret_slot) {
      const ValueId loaded = emit1(Op2::load, *wasm_scalar_sret_type, {after, *wasm_scalar_sret_slot}, {0});
      out(n, 0, after);
      out(n, 1, loaded);
      return {};
    }
    if (result_dst) {
      for (std::uint32_t w = 0; w < result_pieces.words; ++w) {
        ValueId piece = b_.peek().result(c, 1 + w);
        if (config_.wasm_abi && b_.peek().type(piece) != result_pieces.type_at(w))
          piece = emit1(Op2::trunc, result_pieces.type_at(w), {piece});
        after = store_class_piece(after, *result_dst, result_pieces, w, piece, true);
      }
      out(n, 0, after);
      return {};
    }
    out(n, 0, after);
    for (std::uint32_t i = 1; i < nd.nres; ++i) {
      ValueId v = b_.peek().result(c, i);
      if (res.size() == nd.nres + 1) v = pair(v, b_.peek().result(c, i + 1));
      // Only the result's own bits are read: a bool is bit 0, whatever the callee left above it.
      if (narrow[i - 1]) v = emit1(Op2::trunc, *narrow[i - 1], {v});
      out(n, i, v);
    }
    return {};
  }

  // An invoke: its call, then `unwind_br` to the normal block and to a landing pad of its own. The
  // pad receives the machine's unwind header and selector and passes the header to the L1 unwind
  // block, which other invokes and cleanups can share (`emit_landing_pads`).
  std::expected<void, LowerError> unwind_call(NodeId n) {
    const auto edges = f_.succs_of(n);
    if (edges.size() != 2 || edges[0].nargs || edges[1].nargs) return fail("unsupported invoke successor");
    const auto action = handler_chain(edges[1].target);
    if (!action) return std::unexpected(action.error());
    if (auto lowered = call(n); !lowered) return lowered;
    const BlockId landing{landing_base_ + landing_blocks_++};
    landings_.push_back({landing, edges[1].target, n, edges[0].target});
    const l2::Builder::SuccArgs paths[] = {{BlockId(block_map_[raw(edges[0].target)]), {map_[raw(l1_result(n))]}},
                                           {landing, {}}};
    const std::uint64_t imms[] = {*action};
    const std::uint32_t succ0 = std::uint32_t(b_.peek().succs.size());
    b_.emit(Op2::unwind_br, {}, {}, imms, 0, paths, origin());
    l1_succ_patches_.emplace_back(succ0, edges[0].target);
    landing_succ_patches_.push_back(succ0 + 1);
    return {};
  }

  // The handler chain an exception that lands for L1 unwind destination `target` meets (#2454):
  // the filters of the try blocks' dispatches on its way (`eh.match`), the nearest first
  // ([except.throw]/2), ending at catch (...) or else, when the way does other work (a pad's
  // destructor or catch.end, a noexcept frame's terminate pad), with a cleanup, so that the
  // personality lands for it even when no handler matches. The result is `unwind_br`'s action.
  // The selector slot holds one landing's selector. A call that throws during cleanup can
  // replace the selector only if that second landing terminates before dispatch can resume.
  std::expected<std::uint32_t, LowerError> handler_chain(BlockId target) {
    if (auto known = chain_of_.find(raw(target)); known != chain_of_.end()) return known->second;
    std::vector<std::int32_t> chain;
    bool all = false, work = false;
    std::vector<std::uint8_t> seen(f_.blocks.size());
    std::vector<BlockId> way{target};
    while (!way.empty() && !all) {
      const BlockId b = way.back();
      way.pop_back();
      if (seen[raw(b)]) continue;
      seen[raw(b)] = 1;
      for (NodeId n : f_.nodes_of(b)) {
        const Node& nd = f_.node(n);
        if (nd.op == Op::eh__match) {
          const auto filter = handler_filter(n);
          if (!filter) return std::unexpected(filter.error());
          chain.push_back(*filter);
          if (nd.flags & bit(Flag::catch_all)) {
            all = true;
            break;
          }
          // Its block branches on it; only the no-match edge goes on.
          const NodeId end = f_.terminator(b);
          if (f_.node(end).op != Op::cond_br || f_.operands_of(end)[0] != l1_result(n, 1))
            return fail("a handler's match must decide its dispatch's branch");
          way.push_back(f_.succs_of(end)[1].target);
          break;
        }
        if ((nd.op == Op::invoke || nd.op == Op::invoke_ind || nd.op == Op::throw_ || nd.op == Op::rethrow) && nd.nsucc) {
          const auto succs = f_.succs_of(n);
          if ((nd.op != Op::invoke && nd.op != Op::invoke_ind) || !terminates_on_landing(succs[1].target))
            return fail("an unwinding call between a landing pad and its try block's dispatch");
          way.push_back(succs[0].target);
        }
        if (nd.op == Op::br || nd.op == Op::cond_br) {
          const auto succs = f_.succs_of(n);
          for (std::size_t i = succs.size(); i-- > 0;) way.push_back(succs[i].target);
        } else if (nd.op != Op::resume) {
          work = true;
        }
      }
    }
    if (!all && work) chain.push_back(0);
    std::uint32_t action = 0;
    if (!chain.empty() && chain != std::vector<std::int32_t>{0}) {
      auto found = std::ranges::find(handler_chains_, chain);
      if (found == handler_chains_.end()) found = handler_chains_.insert(handler_chains_.end(), std::move(chain));
      action = std::uint32_t(found - handler_chains_.begin()) + 1;
    }
    chain_of_.emplace(raw(target), action);
    return action;
  }
  // A match-all edge to std::terminate never resumes the original cleanup or its handler.
  bool terminates_on_landing(BlockId target) const {
    if (!config_.catch_all || config_.catch_all->terminate == EntityId::none) return false;
    const auto nodes = f_.nodes_of(target);
    if (nodes.size() != 4) return false;
    auto it = nodes.begin();
    const Node& match = f_.node(*it++);
    if (match.op != Op::eh__match || !(match.flags & bit(Flag::catch_all))) return false;
    if (f_.node(*it++).op != Op::catch__begin) return false;
    const NodeId call = *it++;
    return f_.node(call).op == Op::call && f_.imms_of(call)[0] == std::to_underlying(config_.catch_all->terminate) &&
           f_.node(*it).op == Op::unreachable;
  }
  // The type filter of an `eh.match`: its `type_info`, or catch (...)'s null entry, as the
  // 1-based index of its entry in the function's type table (Itanium C++ ABI §2.5.3).
  std::expected<std::int32_t, LowerError> handler_filter(NodeId n) {
    EntityId type_info = EntityId::none;
    if (!(f_.node(n).flags & bit(Flag::catch_all))) {
      if (!config_.catch_all) return fail("a handler without the handler runtime");
      const auto& known = config_.catch_all->type_info;
      const auto found = known.find(QualType(std::uint32_t(f_.imms_of(n)[0])));
      if (found == known.end()) return fail("a handler whose type information the unit cannot name");
      type_info = found->second;
    }
    auto entry = std::ranges::find(type_table_, type_info);
    if (entry == type_table_.end()) entry = type_table_.insert(type_table_.end(), type_info);
    return std::int32_t(entry - type_table_.begin()) + 1;
  }

  // A throw's `__cxa_throw` call unwinds to its landing pad like an invoke's call, when the
  // L1 throw has an unwind successor ([except.ctor]/2).
  // The layout of a class exception object the runtime's storage can hold: a known, nonempty
  // record aligned within the 16 bytes `__cxa_allocate_exception` gives (Itanium C++ ABI §2.4.2,
  // #2185).
  std::optional<TypeLayout> exception_layout(QualType type) {
    const TypeLayout record = layout(type);
    if (record.kind != TypeKind::record || record.size == 0 || record.layout_uncertain ||
        record.contains_explicit_alignment || record.align > 16)
      return std::nullopt;
    return record;
  }

  std::expected<void, LowerError> unwind_throw(NodeId n, ValueId state) {
    const auto action = handler_chain(f_.succs_of(n)[0].target);
    if (!action) return std::unexpected(action.error());
    const BlockId landing{landing_base_ + landing_blocks_};
    landing_blocks_ += 2;
    landings_.push_back({landing, f_.succs_of(n)[0].target, n, BlockId(none)});
    const l2::Builder::SuccArgs paths[] = {{BlockId(raw(landing) + 1), {state}}, {landing, {}}};
    const std::uint64_t imms[] = {*action};
    const std::uint32_t succ0 = std::uint32_t(b_.peek().succs.size());
    b_.emit(Op2::unwind_br, {}, {}, imms, 0, paths, origin());
    landing_succ_patches_.push_back(succ0);
    landing_succ_patches_.push_back(succ0 + 1);
    return {};
  }

  void emit_landing_pads() {
    for (const auto& [landing, target, invoke, normal] : landings_) {
      at_ = invoke;
      const T params[] = {T::state, T::ptr, T::i64};
      const auto block = b_.begin_block(params);
      contract_assert(block == landing);
      // The personality's switch value is an `int` (Itanium C++ ABI §2.5.3): keep its low bits.
      ValueId state = b_.param(block, 0);
      if (selector_slot_)
        state = emit1(Op2::store, T::state, {state, *selector_slot_, emit1(Op2::trunc, T::i32, {b_.param(block, 2)})}, {0});
      const l2::Builder::SuccArgs to[] = {{l1_actual_block_[raw(target)], {state, b_.param(block, 1)}}};
      b_.emit(Op2::br, {}, {}, {}, 0, to, origin());
      if (normal == BlockId(none)) {
        const T state[] = {T::state};
        const auto thrown = b_.begin_block(state);
        contract_assert(raw(thrown) == raw(landing) + 1);
        emit_unreachable();
      }
    }
  }

  std::expected<void, LowerError> node(NodeId n) {
    if (plan_)
      if (auto handled = coroutine_node(n)) return *handled;
    const Node& nd = f_.node(n);
    auto imms = f_.imms_of(n);
    auto result_type = [&]() { return type_of(cxx(l1_result(n))); };
    auto arith = [&](Op2 op) -> std::expected<void, LowerError> {
      auto t = result_type();
      if (!t) return fail(t.error());
      out(n, 0, emit1(op, *t, {in(n, 0), in(n, 1)}, {}, nd.flags));
      return {};
    };
    switch (nd.op) {
      case Op::const_: {
        auto t = result_type();
        if (!t) return fail(t.error());
        ConstValue c = layout_.constant(ConstId(std::uint32_t(imms[0])));
        if (c.base) {  // the address of an object or function
          if (*t != T::ptr) return fail("an address constant must have a pointer type");
          if (config_.wasm_abi && c.is_function) function_symbols_.push_back(*c.base);
          out(n, 0, add_offset(emit1(Op2::symbol, T::ptr, {}, {raw(*c.base)}), std::uint64_t(c.bits)));
          return {};
        }
        if (*t == T::i128 && c.high != (c.bits < 0 ? -1 : 0))
          out(n, 0, pair(constant(T::i64, c.bits), constant(T::i64, c.high)));
        else if (*t == T::f80)
          out(n, 0, f80(c.bits, c.high));
        else if (*t == T::f128)
          out(n, 0, pair(constant(T::i64, c.bits), constant(T::i64, c.high), T::f128));
        else
          out(n, 0, constant(*t, c.bits));
        return {};
      }
      case Op::global: out(n, 0, emit1(Op2::symbol, T::ptr, {}, {imms[0]})); return {};
      case Op::func_addr:
        if (config_.wasm_abi) function_symbols_.push_back(EntityId(std::uint32_t(imms[0])));
        out(n, 0, emit1(Op2::symbol, T::ptr, {}, {imms[0]}));
        return {};
      case Op::is_const_eval: out(n, 0, constant(T::i1, 0)); return {};

      case Op::add: return arith(Op2::add);
      case Op::sub: return arith(Op2::sub);
      case Op::mul: return arith(Op2::mul);
      case Op::sdiv: return arith(Op2::sdiv);
      case Op::udiv: return arith(Op2::udiv);
      case Op::srem: return arith(Op2::srem);
      case Op::urem: return arith(Op2::urem);
      case Op::and_: return arith(Op2::and_);
      case Op::or_: return arith(Op2::or_);
      case Op::xor_: return arith(Op2::xor_);
      case Op::shl:
      case Op::lshr:
      case Op::ashr: {
        auto t = result_type();
        if (!t) return fail(t.error());
        const auto lhs = in(n, 0);
        const auto written_amount = in(n, 1);
        const auto amount_type = b_.peek().type(written_amount);
        const auto width = l2::bits(*t);
        const auto nonnegative_flag = bit(Flag::nonnegative_lhs);
        ValueId amount = resize(written_amount, *t, false);
        std::optional<ValueId> valid;
        // L2 uses the left operand's width for the count. Don't let narrowing
        // turn a wide invalid count into a valid one.
        if (l2::bits(amount_type) > width) {
          const auto limit = constant(amount_type, width);
          valid = emit1(Op2::icmp, T::i1, {written_amount, limit}, {std::to_underlying(Pred::ult)});
        }
        if (nd.flags & nonnegative_flag) {
          const auto nonnegative = emit1(Op2::icmp, T::i1, {lhs, constant(*t, 0)}, {std::to_underlying(Pred::sge)});
          valid = valid ? emit1(Op2::and_, T::i1, {*valid, nonnegative}) : nonnegative;
        }
        // A shift by the type's width carries the precondition into L2 as poison.
        if (valid) amount = emit1(Op2::select, *t, {*valid, amount, constant(*t, width)});
        const auto op = nd.op == Op::shl ? Op2::shl : nd.op == Op::lshr ? Op2::lshr : Op2::ashr;
        out(n, 0, emit1(op, *t, {lhs, amount}, {}, nd.flags & ~nonnegative_flag));
        return {};
      }
      case Op::neg: {
        auto t = result_type();
        if (!t) return fail(t.error());
        out(n, 0, emit1(Op2::neg, *t, {in(n, 0)}, {}, nd.flags));
        return {};
      }
      case Op::ctz:
      case Op::clz: {
        auto t = result_type();
        if (!t) return fail(t.error());
        // GCC's zero result is a constant-evaluation extension. Runtime zero is undefined.
        const auto operand = in(n, 0);
        const auto op = nd.op == Op::clz ? Op2::clz : Op2::ctz;
        const auto count = emit1(op, b_.peek().type(operand), {operand});
        out(n, 0, resize(count, *t, false));
        return {};
      }
      case Op::icmp: out(n, 0, emit1(Op2::icmp, T::i1, {in(n, 0), in(n, 1)}, {imms[0]})); return {};

      case Op::fadd: return arith(Op2::fadd);
      case Op::fsub: return arith(Op2::fsub);
      case Op::fmul: return arith(Op2::fmul);
      case Op::fdiv: return arith(Op2::fdiv);
      case Op::fneg:
      case Op::fabs: {
        auto t = result_type();
        if (!t) return fail(t.error());
        out(n, 0, emit1(nd.op == Op::fneg ? Op2::fneg : Op2::fabs, *t, {in(n, 0)}));
        return {};
      }
      case Op::fcmp: out(n, 0, emit1(Op2::fcmp, T::i1, {in(n, 0), in(n, 1)}, {imms[0]})); return {};
      case Op::bit_cast: {
        // The scalar slice: a floating value and the integer of its width; an x87 value's 16
        // bytes are a 128-bit integer's, the 6 past its encoding zero.
        auto t = result_type();
        if (!t) return fail(t.error());
        const ValueId v = in(n, 0);
        const T from = b_.peek().type(v);
        if (from == T::f80 && *t == T::i128) {
          out(n, 0, pair(emit1(Op2::trunc, T::i64, {v}), emit1(Op2::high, T::i64, {v})));
          return {};
        }
        if (from == T::i128 && *t == T::f80) {
          out(n, 0, pair(emit1(Op2::trunc, T::i64, {v}), emit1(Op2::high, T::i64, {v}), T::f80));
          return {};
        }
        // A binary128 value's 16 bytes are a 128-bit integer's.
        if ((from == T::f128 && *t == T::i128) || (from == T::i128 && *t == T::f128)) {
          out(n, 0, pair(emit1(Op2::trunc, T::i64, {v}), emit1(Op2::high, T::i64, {v}), *t));
          return {};
        }
        if (l2::is_float(from) == l2::is_float(*t) || from == T::f80 || *t == T::f80 || from == T::f128 ||
            *t == T::f128 || l2::bits(from) != l2::bits(*t))
          return fail("bit_cast other than between a floating value and an integer of its width");
        out(n, 0, emit1(Op2::bitcast, *t, {v}));
        return {};
      }
      case Op::fconv: {
        auto t = result_type();
        if (!t) return fail(t.error());
        ValueId v = in(n, 0);
        T from = b_.peek().type(v);
        if (from != *t) v = emit1(l2::bits(from) < l2::bits(*t) ? Op2::fpext : Op2::fptrunc, *t, {v});
        out(n, 0, v);
        return {};
      }
      case Op::f2i: {
        // [conv.fpint]: truncated in 32, 64 or 128 bits, then to the type's width; a value the type
        // cannot hold is undefined, so the bits dropped do not matter.
        auto t = result_type();
        if (!t) return fail(t.error());
        if (*t == T::i1) return fail("a floating value converts to bool by `tobool`");
        T wide = l2::bits(*t) <= 32 ? T::i32 : *t;
        ValueId v = emit1(is_signed(l1_result(n)) ? Op2::fptosi : Op2::fptoui, wide, {in(n, 0)});
        out(n, 0, resize(v, *t, false));
        return {};
      }
      case Op::i2f: {
        // A narrow integer is first extended to 32 bits by its signedness.
        auto t = result_type();
        if (!t) return fail(t.error());
        ValueId v = in(n, 0);
        bool sign = b_.peek().type(v) != T::i1 && is_signed(f_.operands_of(n)[0]);
        if (l2::bits(b_.peek().type(v)) < 32) v = resize(v, T::i32, sign);
        out(n, 0, emit1(sign ? Op2::sitofp : Op2::uitofp, *t, {v}));
        return {};
      }
      case Op::ptr_cmp: {
        // Pointers compare as addresses, unsigned ([expr.rel]: only related pointers are ordered).
        Pred p = Pred(imms[0]);
        switch (p) {
          case Pred::lt: case Pred::slt: p = Pred::ult; break;
          case Pred::le: case Pred::sle: p = Pred::ule; break;
          case Pred::gt: case Pred::sgt: p = Pred::ugt; break;
          case Pred::ge: case Pred::sge: p = Pred::uge; break;
          default: break;
        }
        out(n, 0, emit1(Op2::icmp, T::i1, {in(n, 0), in(n, 1)}, {std::to_underlying(p)}));
        return {};
      }
      case Op::select: {
        auto t = result_type();
        if (!t) return fail(t.error());
        out(n, 0, emit1(Op2::select, *t, {in(n, 0), in(n, 1), in(n, 2)}));
        return {};
      }
      case Op::iconv:
      case Op::tobool: {
        auto t = result_type();
        if (!t) return fail(t.error());
        ValueId v = in(n, 0);
        if (l2::is_float(b_.peek().type(v))) {  // [conv.bool]: zero of either sign is false, a NaN true
          if (*t != T::i1) return fail("a floating value converts to an integer by `f2i`");
          T ft = b_.peek().type(v);
          const ValueId zero = ft == T::f80 ? f80(0, 0)
                               : ft == T::f128 ? pair(constant(T::i64, 0), constant(T::i64, 0), T::f128)
                                               : constant(ft, 0);
          out(n, 0, emit1(Op2::fcmp, T::i1, {v, zero}, {std::to_underlying(Pred::ne)}));
          return {};
        }
        if (b_.peek().type(v) == T::ptr) {
          if (*t != T::i1) return fail("a pointer converts only to bool here");
          out(n, 0, emit1(Op2::icmp, T::i1, {v, constant(T::ptr, 0)}, {std::to_underlying(Pred::ne)}));
          return {};
        }
        out(n, 0, resize(v, *t, is_signed(f_.operands_of(n)[0])));
        return {};
      }
      case Op::ptr_cast:
      case Op::ptr_reinterpret: out(n, 0, in(n, 0)); return {};
      case Op::ptr_to_int: {
        auto t = result_type();
        if (!t) return fail(t.error());
        out(n, 0, resize(emit1(Op2::ptr2int, ptr_int(), {in(n, 0)}), *t, false));
        return {};
      }
      case Op::int_to_ptr: {
        ValueId v = resize(in(n, 0), ptr_int(), is_signed(f_.operands_of(n)[0]));
        out(n, 0, emit1(Op2::int2ptr, T::ptr, {v}));
        return {};
      }
      case Op::ptr_add: {
        const TypeLayout element = layout(QualType(std::uint32_t(imms[0])));
        if (element.unusable_class_alignment) return fail(alignment_error);
        std::uint64_t size = element.size;
        const T pi = ptr_int();
        ValueId i = resize(in(n, 1), pi, is_signed(f_.operands_of(n)[1]));
        if (size != 1) i = emit1(Op2::mul, pi, {i, constant(pi, std::int64_t(size))}, {}, bit(Flag::nsw));
        out(n, 0, emit1(Op2::ptradd, T::ptr, {in(n, 0), i}));
        return {};
      }
      case Op::ptr_diff: {
        auto t = result_type();
        if (!t) return fail(t.error());
        const TypeLayout element = layout(QualType(std::uint32_t(imms[0])));
        if (element.unusable_class_alignment && element.size == 0) return fail(alignment_error);
        std::uint64_t size = element.size;
        const T pi = ptr_int();
        ValueId a = emit1(Op2::ptr2int, pi, {in(n, 0)});
        ValueId c = emit1(Op2::ptr2int, pi, {in(n, 1)});
        ValueId d = emit1(Op2::sub, pi, {a, c}, {}, bit(Flag::nsw));
        if (size > 1) d = emit1(Op2::sdiv, pi, {d, constant(pi, std::int64_t(size))}, {}, bit(Flag::exact));
        out(n, 0, resize(d, *t, true));
        return {};
      }
      case Op::ptr_member: {
        QualType base = layout(cxx(f_.operands_of(n)[0])).pointee;
        if (layout(base).unusable_class_alignment) return fail(alignment_error);
        out(n, 0, add_offset(in(n, 0), offset(base, path_at(imms, 1))));
        return {};
      }
      case Op::ptr_derived: {
        QualType derived{std::uint32_t(imms[0])};
        if (layout(derived).unusable_class_alignment) return fail(alignment_error);
        out(n, 0, add_offset(in(n, 0), -offset(derived, path_at(imms, 1))));
        return {};
      }
      case Op::rtti__typeid: {
        // Itanium C++ ABI §2.5.2: the word before the address point of the polymorphic object's
        // virtual table holds the type_info pointer of its most derived object.
        const ValueId state = in(n, 0), object = in(n, 1);
        const ValueId table = emit1(Op2::load, T::ptr, {state, object}, {0});
        const ValueId header = constant(ptr_int(), -std::int64_t(config_.pointer_bytes));
        const ValueId slot = emit1(Op2::ptradd, T::ptr, {table, header});
        out(n, 0, emit1(Op2::load, T::ptr, {state, slot}, {0}));
        return {};
      }
      case Op::rtti__most_derived_addr: {
        if (!config_.sysv_amd64 && !config_.wasm_abi)
          return fail("dynamic_cast to a void pointer requires the Linux x86-64 peer ABI");
        // Itanium C++ ABI §2.5.2: the address point's preceding two words are the signed
        // ptrdiff_t offset-to-top and the type-info pointer. Read only the offset-to-top.
        const T pi = ptr_int();
        const ValueId state = in(n, 0), object = in(n, 1);
        const ValueId table = emit1(Op2::load, T::ptr, {state, object}, {0});
        const ValueId header = constant(pi, -2 * std::int64_t(config_.pointer_bytes));
        const ValueId slot = emit1(Op2::ptradd, T::ptr, {table, header});
        const ValueId offset_to_top = emit1(Op2::load, pi, {state, slot}, {0});
        out(n, 0, emit1(Op2::ptradd, T::ptr, {object, offset_to_top}));
        return {};
      }

      case Op::alloc: {
        auto storage = Storage(imms[1]);
        if (storage != Storage::automatic && storage != Storage::temporary)
          return fail(std::format("{} storage is not in the α subset", ir::name_of(storage)));
        const QualType access{std::uint32_t(imms[0])};
        TypeLayout l = layout(access);
        if (l.unusable_class_alignment) return fail(alignment_error);
        const Init init_kind = Init(imms[2] & 0xffu);
        const std::uint64_t align_enc = (imms[2] >> 8) & 0x3fu;
        const std::uint64_t eff_align = align_enc ? std::max<std::uint64_t>(l.align, std::uint64_t{1} << (align_enc - 1u)) : l.align;
        if (init_kind != Init::indeterminate && l.contains_member_pointer && !config_.wasm_abi)
          return fail("zero-initializing a pointer-to-member object is not supported yet");
        ValueId p = emit1(Op2::alloca, T::ptr, {}, {l.size, eff_align, raw(n)});
        ValueId s = in(n, 0);
        if (init_kind != Init::indeterminate) {
          TypeLayout init_layout = l;
          init_layout.align = std::uint32_t(std::max<std::uint64_t>(l.align, std::min<std::uint64_t>(eff_align, 8)));
          s = zero(s, p, init_layout, l2::typed_alias(access));
        }
        out(n, 0, s);
        out(n, 1, p);
        return {};
      }
      case Op::alloc_peer_root: {
        const QualType type{std::uint32_t(imms[0])};
        if constexpr (requires { layout_.peer_root_allocation(type); }) {
          if (const auto storage = layout_.peer_root_allocation(type)) {
            const ValueId p = emit1(Op2::alloca, T::ptr, {}, {storage->size, storage->align, raw(n)});
            const ValueId state = zero(in(n, 0), p, *storage, l2::typed_alias(type));
            // Itanium ABI §2.5.2: offset-to-top and RTTI precede the root's address point.
            const ValueId table = emit1(Op2::symbol, T::ptr, {}, {imms[1]});
            const ValueId address_point = add_offset(table, std::uint64_t(2) * config_.pointer_bytes);
            out(n, 0, emit1(Op2::store, T::state, {state, p, address_point}, {0}));
            out(n, 1, p);
            return {};
          }
        }
        return fail("a peer virtual root needs a supported automatic-object layout");
      }
      case Op::dealloc:
      case Op::obj__begin:
      case Op::obj__end:
      case Op::obj__reuse:
      case Op::obj__check_receiver:
      case Op::union__activate:
      case Op::useq__begin:
      case Op::useq__next:
      case Op::useq__end:
        if (nd.op == Op::dealloc && Storage(imms[0]) != Storage::automatic && Storage(imms[0]) != Storage::temporary)
          return fail("only automatic deallocation is in the α subset");
        out(n, 0, in(n, 0));
        return {};
      case Op::copy: {
        // A trivial copy ([class.copy.ctor], [basic.types.general]): the object's bytes, in the
        // widest chunks its alignment allows.
        const QualType access{std::uint32_t(imms[0])};
        TypeLayout l = layout(access);
        if (l.unusable_class_alignment) return fail(alignment_error);
        if (l.kind == TypeKind::record) l.size = l.data;
        out(n, 0, copy_bytes(in(n, 0), in(n, 1), in(n, 2), l, l2::typed_alias(access)));
        return {};
      }
      case Op::nullptr_value:
        out(n, 0, constant(T::ptr, 0));
        return {};
      case Op::load: {
        QualType t = QualType(std::uint32_t(imms[0]));
        auto vt = type_of(t);
        if (!vt) return fail(vt.error());
        QualType base = layout(cxx(f_.operands_of(n)[1])).pointee;
        if (layout(base).unusable_class_alignment) return fail(alignment_error);
        ValueId p = add_offset(in(n, 1), offset(base, path_at(imms, 1)));
        ValueId v = emit1(Op2::load, memory_type(*vt), {in(n, 0), p}, {l2::typed_alias(t)}, nd.flags & bit(Flag::volatile_));
        if (*vt == T::i1) v = emit1(Op2::trunc, T::i1, {v});
        out(n, 0, v);
        return {};
      }
      case Op::store: {
        QualType t = QualType(std::uint32_t(imms[0]));
        auto vt = type_of(t);
        if (!vt) return fail(vt.error());
        QualType base = layout(cxx(f_.operands_of(n)[1])).pointee;
        if (layout(base).unusable_class_alignment) return fail(alignment_error);
        ValueId p = add_offset(in(n, 1), offset(base, path_at(imms, 1)));
        ValueId v = in(n, 2);
        if (*vt == T::i1) v = emit1(Op2::zext, T::i8, {v});
        auto o = origin();
        T st[] = {T::state};
        ValueId ops[] = {in(n, 0), p, v};
        std::uint64_t im[] = {l2::typed_alias(t)};
        out(n, 0, b_.peek().result(b_.emit(Op2::store, st, ops, im, nd.flags & bit(Flag::volatile_), {}, o)));
        return {};
      }
      case Op::atomic__load:
      case Op::atomic__store:
      case Op::atomic__rmw:
      case Op::atomic__cmpxchg:
      case Op::fence: {
        Op2 op = Op2::fence;
        switch (nd.op) {
          case Op::atomic__load: op = Op2::atomic_load; break;
          case Op::atomic__store: op = Op2::atomic_store; break;
          case Op::atomic__rmw: op = Op2::atomic_rmw; break;
          case Op::atomic__cmpxchg: op = Op2::atomic_cmpxchg; break;
          default: break;
        }
        T word = T::i32;
        bool is_ptr = false;
        if (op == Op2::fence) {
          if (!config_.atomic8 && !config_.atomic16 && !config_.atomic32 && !config_.atomic64)
            return fail("native atomics are not supported on this target");
        } else {
          const QualType access{std::uint32_t(imms[0])};
          auto value_type = type_of(access);
          is_ptr = value_type && *value_type == T::ptr;
          const std::optional<T> access_word =
              !value_type ? std::nullopt : std::optional<T>(is_ptr ? ptr_int() : *value_type);
          const bool native = access_word && ((*access_word == T::i8 && config_.atomic8) ||
                                              (*access_word == T::i16 && config_.atomic16) ||
                                              (*access_word == T::i32 && config_.atomic32) ||
                                              (*access_word == T::i64 && config_.atomic64));
          if (!native || layout(access).align < l2::bytes(*access_word))
            return fail("native atomics require a naturally aligned integer access of a width this target supports");
          word = *access_word;
        }
        if (op == Op2::atomic_rmw && imms[1] > std::to_underlying(Rmw::xor_))
          return fail("unsupported atomic read-modify-write operation");
        const T expected_types[]{T::state, is_ptr ? T::ptr : word, T::i1};
        const T result_types[]{T::state, word, T::i1};
        for (std::uint32_t i = 1; i < nd.nres; ++i) {
          auto actual = type_of(cxx(f_.results_of(n)[i]));
          if (!actual || *actual != expected_types[i]) return fail("atomic result has the wrong type");
        }
        std::array<ValueId, 4> args;
        for (std::uint32_t i = 0; i < nd.nopnd; ++i) {
          args[i] = in(n, i);
          if (is_ptr && i >= 2) args[i] = emit1(Op2::ptr2int, word, {args[i]});
        }
        auto lowered = b_.emit(op, std::span(result_types).first(nd.nres),
                              std::span(args).first(nd.nopnd),
                              op == Op2::fence ? imms : imms.subspan(1), nd.flags, {}, origin());
        for (std::uint32_t i = 0; i < nd.nres; ++i) {
          ValueId res = b_.peek().result(lowered, i);
          if (is_ptr && i == 1) res = emit1(Op2::int2ptr, T::ptr, {res});
          out(n, i, res);
        }
        return {};
      }
      case Op::va_start:
      case Op::va_arg: {
        auto o = origin();
        if (config_.wasm_abi) {
          if (nd.op == Op::va_start) {
            if (!wasm_va_buf_) return fail("va_start outside a variadic WebAssembly function");
            const T st[] = {T::state};
            const ValueId store_ops[] = {in(n, 0), in(n, 1), *wasm_va_buf_};
            const std::uint64_t alias[] = {0};
            out(n, 0, b_.peek().result(b_.emit(Op2::store, st, store_ops, alias, 0, {}, o)));
            return {};
          }
          if (nd.flags & bit(Flag::in_place)) {
            const QualType fetch_cxx = layout(cxx(f_.results_of(n)[1])).pointee;
            const TypeLayout object = layout(fetch_cxx);
            if (object.unusable_class_alignment) return fail(alignment_error);
            if (object.copy_abi_unknown) return fail("defaulted copy ABI classification is unavailable");
            if (object.layout_uncertain) return fail("unsupported aggregate parameter layout");
            if (omits_class_transport(object, false, false)) {
              out(n, 0, in(n, 0));
              out(n, 1, frame_object(object));
              return {};
            }
            if (object.kind == TypeKind::record && object.wasm_singleton != T::state) {
              const T st = object.wasm_singleton;
              const std::uint64_t step = abi_type(st) ? 4 : object.size;
              const std::uint32_t align = abi_type(st) ? 4 : object.align;
              auto [after, ptr] =
                  detail::wasm_emit_va_arg_addr(b_, in(n, 0), in(n, 1), step, align, config_.pointer_bytes, o);
              out(n, 0, after);
              out(n, 1, ptr);
              return {};
            }
            // Indirect aggregate or _Complex in Wasm varargs: buffer holds a pointer `P` to the caller's copy.
            auto [after, ptr] = detail::wasm_emit_va_arg(b_, in(n, 0), in(n, 1), T::ptr,
                                                         config_.pointer_bytes, config_.pointer_bytes,
                                                         config_.pointer_bytes, o);
            out(n, 0, after);
            out(n, 1, ptr);
            return {};
          }
          const QualType fetch_cxx = cxx(f_.results_of(n)[1]);
          auto fetch = type_of(fetch_cxx);
          if (!fetch) return fail(fetch.error());
          const TypeLayout fl = layout(fetch_cxx);
          const std::uint64_t step = abi_type(*fetch) ? 4 : fl.size;
          const std::uint32_t align = abi_type(*fetch) ? 4 : fl.align;
          auto [after, val] =
              detail::wasm_emit_va_arg(b_, in(n, 0), in(n, 1), *fetch, step, align, config_.pointer_bytes, o);
          out(n, 0, after);
          out(n, 1, val);
          return {};
        }
        if (nd.op == Op::va_arg) {
          auto fetch = type_of(cxx(f_.results_of(n)[1]));
          if (!fetch) return fail(fetch.error());
          if (*fetch == T::i128) return fail("128-bit variable arguments are not supported yet");  // #1172
        }
        if (config_.aapcs64_va_list && nd.op == Op::va_arg) {
          // AAPCS64 §B.4: `va_list` is {__stack, __gr_top, __vr_top, __gr_offs, __vr_offs}. A value
          // of a general register's class is at __gr_top + __gr_offs while that offset is
          // negative (it counts up by 8 to zero), a floating one at __vr_top + __vr_offs (by 16);
          // after the registers, at __stack, in an 8-byte slot. Both are read in their low bytes
          // (little-endian), and the stack pointer only moves for a value read from it. A binary128
          // value takes a whole floating register's 16 bytes, or a 16-byte-aligned stack slot.
          auto fetch = type_of(cxx(f_.results_of(n)[1]));
          if (!fetch) return fail(fetch.error());
          if (l2::bytes(*fetch) > 8 && *fetch != T::f128)
            return fail("AAPCS64: variable arguments wider than 8 bytes are not supported yet");
          const bool floating = l2::is_float(*fetch);
          const std::uint64_t top_field = floating ? 16 : 8, offset_field = floating ? 28 : 24;
          ValueId state = in(n, 0), list = in(n, 1);
          ValueId offset = emit1(Op2::load, T::i32, {state, add_offset(list, offset_field)}, {0});
          const ValueId original = emit1(Op2::load, T::ptr, {state, list}, {0});
          ValueId stack = original;
          if (*fetch == T::f128) {
            const ValueId address = emit1(Op2::ptr2int, T::i64, {stack});
            const ValueId aligned = emit1(Op2::and_, T::i64, {emit1(Op2::add, T::i64, {address, constant(T::i64, 15)}),
                                                             constant(T::i64, -16)});
            stack = emit1(Op2::int2ptr, T::ptr, {aligned});
          }
          ValueId top = emit1(Op2::load, T::ptr, {state, add_offset(list, top_field)}, {0});
          ValueId in_registers =
              emit1(Op2::icmp, T::i1, {offset, constant(T::i32, 0)}, {std::to_underlying(Pred::slt)});
          ValueId saved = emit1(Op2::ptradd, T::ptr, {top, emit1(Op2::sext, T::i64, {offset})});
          ValueId at = emit1(Op2::select, T::ptr, {in_registers, saved, stack});
          ValueId value = emit1(Op2::load, *fetch, {state, at}, {0});
          ValueId next_offset = emit1(Op2::select, T::i32, {in_registers,
                                      emit1(Op2::add, T::i32, {offset, constant(T::i32, floating ? 16 : 8)}), offset});
          ValueId next_stack =
              emit1(Op2::select, T::ptr, {in_registers, original, add_offset(stack, l2::bytes(*fetch) > 8 ? 16 : 8)});
          state = emit1(Op2::store, T::state, {state, add_offset(list, offset_field), next_offset}, {0});
          state = emit1(Op2::store, T::state, {state, list, next_stack}, {0});
          out(n, 0, state);
          out(n, 1, value);
          return {};
        }
        if (!config_.sysv_amd64 && nd.op == Op::va_arg) {
          // Apple arm64: the cursor holds the address of the next argument, each in an 8-byte
          // slot of its own, the value in its low bytes (little-endian).
          auto fetch = type_of(cxx(f_.results_of(n)[1]));
          if (!fetch) return fail(fetch.error());
          ValueId state = in(n, 0), cursor = in(n, 1);
          ValueId at = emit1(Op2::load, T::ptr, {state, cursor}, {0});
          ValueId value = emit1(Op2::load, *fetch, {state, at}, {0});
          T st[] = {T::state};
          ValueId ops[] = {state, cursor, add_offset(at, 8)};
          std::uint64_t im[] = {0};
          out(n, 0, b_.peek().result(b_.emit(Op2::store, st, ops, im, 0, {}, o)));
          out(n, 1, value);
          return {};
        }
        ValueId ops[] = {in(n, 0), in(n, 1)};
        if (nd.op == Op::va_start) {
          T result[] = {T::state};
          out(n, 0, b_.peek().result(b_.emit(Op2::va_start, result, ops, {}, 0, {}, o)));
        } else {
          auto fetch = type_of(cxx(f_.results_of(n)[1]));
          if (!fetch) return fail(fetch.error());
          T results[] = {T::state, *fetch};
          auto m = b_.emit(Op2::va_arg, results, ops, {}, 0, {}, o);
          out(n, 0, b_.peek().result(m));
          out(n, 1, b_.peek().result(m, 1));
        }
        return {};
      }
      case Op::va_copy: {
        QualType cursor = layout(cxx(f_.operands_of(n)[1])).pointee;
        out(n, 0, copy_bytes(in(n, 0), in(n, 1), in(n, 2), layout(cursor), 0));
        return {};
      }
      case Op::va_end:
        // The operand has been evaluated. The ABI requires no cleanup of the cursor.
        out(n, 0, in(n, 0));
        return {};
      case Op::bit_field_load:
      case Op::bit_field_store: {
        QualType owner = layout(cxx(f_.operands_of(n)[1])).pointee;
        SubObject field = layout_.step(owner, {Step::field, std::uint32_t(imms[0])});
        if (!field.bit_field) return fail("no bit-field layout for the projected member");
        if (nd.op == Op::bit_field_load) out(n, 0, load_field(in(n, 0), in(n, 1), field));
        else out(n, 0, store_field(in(n, 0), in(n, 1), field, in(n, 2)));
        return {};
      }
      case Op::call_virtual:
        return fail(imms[1] == std::to_underlying(VirtualCallKind::ordinary)
                        ? "a constant-evaluated virtual call reached native lowering"
                        : "an immediate virtual call reached native lowering");
      case Op::call:
      case Op::call_ind:
        return call(n);

      case Op::br:
      case Op::cond_br:
      case Op::consteval_br: {
        std::vector<l2::Builder::SuccArgs> succs;
        std::vector<BlockId> l1_targets;
        auto l1succs = f_.succs_of(n);
        for (std::uint32_t i = 0; i < l1succs.size(); ++i) {
          if (nd.op == Op::consteval_br && i == 0) continue;
          auto& s = succs.emplace_back(BlockId(block_map_[raw(l1succs[i].target)]));
          l1_targets.push_back(l1succs[i].target);
          for (ValueId a : f_.args_of(l1succs[i])) s.args.push_back(map_[raw(a)]);
        }
        auto o = origin();
        std::vector<ValueId> ops;
        if (nd.op == Op::cond_br) ops.push_back(in(n, 0));
        const std::uint32_t succ0 = std::uint32_t(b_.peek().succs.size());
        b_.emit(nd.op == Op::cond_br ? Op2::cond_br : Op2::br, {}, ops, {}, 0, succs, o);
        for (std::uint32_t k = 0; k < l1_targets.size(); ++k) l1_succ_patches_.emplace_back(succ0 + k, l1_targets[k]);
        return {};
      }
      case Op::invoke:
      case Op::invoke_ind: {
        if (config_.unwind_cleanups) return unwind_call(n);
        if (nd.op == Op::invoke_ind) return fail("unsupported hosted invoke");
        if (config_.cleanup_resume != EntityId::none && !catch_edges_ &&
            nd.nopnd == 1 && nd.nres == 1 && imms[1] == 0) {
          const auto edges = f_.succs_of(n);
          if (edges.size() != 2 || edges[0].nargs || edges[1].nargs) return fail("unsupported hosted cleanup successor");
          const BlockId landing{block_map_[raw(edges[1].target)]};
          catch_edges_ = CatchEdges{n, edges[0].target, edges[1].target, landing, {}, true};
          const l2::Builder::SuccArgs paths[] = {{BlockId(block_map_[raw(edges[0].target)]), {}}, {landing, {}}};
          const ValueId args[] = {in(n, 0)};
          const std::uint64_t target[] = {imms[0], 0, 0, 0};
          const std::uint32_t succ0 = std::uint32_t(b_.peek().succs.size());
          b_.emit(Op2::invoke_cleanup, {}, args, target, 0, paths, origin());
          l1_succ_patches_.emplace_back(succ0, edges[0].target);
          l1_succ_patches_.emplace_back(succ0 + 1, edges[1].target);
          return {};
        }
        if (!config_.catch_all || catch_edges_ || nd.nopnd != 2 || nd.nres != 2 ||
            imms[1] != 0 || b_.peek().type(in(n, 1)) != T::i32)
          return fail("unsupported hosted invoke");
        const auto edges = f_.succs_of(n);
        // The invoke's first result is state. Its second must be the fixed int result.
        const auto type = type_of(cxx(l1_result(n, 1)));
        if (!type || *type != T::i32 || edges.size() != 2 || edges[0].nargs || edges[1].nargs)
          return fail("unsupported hosted invoke result or successor");
        const auto next = static_cast<std::uint32_t>(std::ranges::count_if(block_map_, [](auto b) { return b != none; }));
        catch_edges_ = CatchEdges{n, edges[0].target, edges[1].target, BlockId(next), BlockId(next + 1)};
        const l2::Builder::SuccArgs paths[] = {
          {BlockId(block_map_[raw(edges[0].target)]), {}}, {catch_edges_->landing, {}},
        };
        const ValueId args[] = {in(n, 0), in(n, 1)};
        const std::uint64_t target[] = {imms[0], 1, 0, 0};
        const std::uint32_t succ0 = std::uint32_t(b_.peek().succs.size());
        b_.emit(Op2::invoke, {}, args, target, 0, paths, origin());
        l1_succ_patches_.emplace_back(succ0, edges[0].target);
        landing_succ_patches_.push_back(succ0 + 1);
        return {};
      }
      case Op::resume: {
        if (config_.unwind_cleanups && config_.cleanup_resume != EntityId::none) {
          // Itanium C++ ABI §2.5.3: a cleanup continues unwinding with the original header.
          const ValueId args[] = {in(n, 0), in(n, 1)};
          const std::uint64_t target[] = {raw(config_.cleanup_resume), 0, 0, 0};
          const T result[] = {T::state};
          const auto o = origin();
          b_.emit(Op2::call, result, args, target, 0, {}, o);
          b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
          return {};
        }
        if (!catch_edges_ || !catch_edges_->cleanup || nd.block != raw(catch_edges_->handler))
          return fail("unsupported hosted resume");
        const ValueId args[] = {in(n, 0), in(n, 1)};
        const std::uint64_t target[] = {raw(config_.cleanup_resume), 0, 0, 0};
        const T result[] = {T::state};
        const auto o = origin();
        b_.emit(Op2::call, result, args, target, 0, {}, o);
        b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
        return {};
      }
      case Op::eh__match: {
        // The personality's selector for this frame names the matching handler's filter. catch
        // (...) matches unconditionally: a forced unwind lands at it with selector 0 (#2454).
        out(n, 0, in(n, 0));
        if (nd.flags & bit(Flag::catch_all)) {
          out(n, 1, constant(T::i1, 1));
          return {};
        }
        const auto filter = handler_filter(n);
        if (!filter) return std::unexpected(filter.error());
        if (!selector_slot_ || raw(*selector_slot_) == none) return fail("a handler's match without the selector slot");
        const ValueId selector = emit1(Op2::load, T::i32, {in(n, 0), *selector_slot_}, {0});
        out(n, 1, emit1(Op2::icmp, T::i1, {selector, constant(T::i32, *filter)}, {std::to_underlying(Pred::eq)}));
        return {};
      }
      case Op::catch__object:
      case Op::catch__begin:
      case Op::catch__end: {
        // Landing pads support written handlers and the synthetic catch before std::terminate.
        // A hosted invoke still enters and ends its catch in its fixed handler block.
        const bool handler_ops = config_.unwind_cleanups && config_.catch_all;
        if (!handler_ops && (!catch_edges_ || nd.block != raw(catch_edges_->handler)))
          return fail("unsupported hosted catch operation");
        const bool object = nd.op == Op::catch__object;
        if (object && (!handler_ops || config_.catch_all->object == EntityId::none))
          return fail("a class handler parameter without the adjusted exception object runtime");
        EntityId callee = config_.catch_all->begin;
        if (object) callee = config_.catch_all->object;
        if (nd.op == Op::catch__end) callee = config_.catch_all->end;
        const T results[] = {T::state, T::ptr};
        const ValueId args[] = {in(n, 0), in(n, 1)};
        const std::uint64_t target[] = {raw(callee), 0, 0, 0};
        const std::size_t count = nd.op == Op::catch__end ? 1 : 2;
        const auto call = b_.emit(Op2::call, std::span(results).first(count), std::span(args).first(count),
                                  target, 0, {}, origin());
        for (std::uint32_t i = 0; i < count; ++i) out(n, i, b_.peek().result(call, i));
        return {};
      }
      case Op::ret: {
        std::vector<ValueId> ops{in(n, 0)};
        std::vector<T> types;
        auto l1ops = f_.operands_of(n);
        if (scalar_result_ptr_ && l1ops.size() > 1) {
          const ValueId v = map_[raw(l1ops[1])];
          const T st_res[] = {T::state};
          const ValueId store_ops[] = {in(n, 0), *scalar_result_ptr_, v};
          const std::uint64_t alias[] = {0};
          ops[0] = b_.peek().result(b_.emit(Op2::store, st_res, store_ops, alias, 0, {}, origin()));
        } else {
          // A class result in registers: its object's words or HFA members.
          for (std::uint32_t w = 0; w < result_pieces_.words; ++w) {
            ValueId v = load_class_piece(in(n, 0), *result_object_, result_pieces_, w);
            T t = result_pieces_.type_at(w);
            if (config_.wasm_abi) {
              if (auto abi = abi_type(t)) {
                // Wasm small-integer singleton structs return zero-extended in i32.
                v = resize(v, *abi, false);
                t = *abi;
              }
            }
            ops.push_back(v);
            types.push_back(t);
          }
          for (std::size_t i = 1; i < l1ops.size(); ++i) {
            ValueId v = map_[raw(l1ops[i])];
            T t = b_.peek().type(v);
            if (return_in_words(t)) {
              for (ValueId w : words(v)) {
                ops.push_back(w);
                types.push_back(T::i64);
              }
              continue;
            }
            if (auto abi = abi_type(t)) v = resize(v, *abi, t != T::i1 && is_signed(l1ops[i]));
            ops.push_back(v);
            types.push_back(b_.peek().type(v));
          }
        }
        if (results_ && *results_ != types) return fail("returns differ in type");
        results_ = types;
        auto o = origin();
        b_.emit(Op2::ret, {}, ops, {}, 0, {}, o);
        return {};
      }
      case Op::exc__alloc: {
        // Itanium C++ ABI §2.4.2: `__cxa_allocate_exception` terminates rather than fail.
        const auto record = exception_layout(QualType(std::uint32_t(imms[0])));
        if (!config_.throw_runtime || !record) return fail("`throw` of this class exception object is not supported yet");
        const T results[] = {T::state, T::ptr};
        const ValueId args[] = {in(n, 0), constant(ptr_int(), record->size)};
        const std::uint64_t call[] = {raw(config_.throw_runtime->allocate), 0, 0, 0};
        const NodeId allocation = b_.emit(Op2::call, results, args, call, 0, {}, origin());
        out(n, 0, b_.peek().result(allocation));
        out(n, 1, b_.peek().result(allocation, 1));
        return {};
      }
      case Op::exc__free: {
        if (!config_.throw_runtime) return fail("`throw` of this class exception object is not supported yet");
        const T results[] = {T::state};
        const ValueId args[] = {in(n, 0), in(n, 1)};
        const std::uint64_t call[] = {raw(config_.throw_runtime->free), 0, 0, 0};
        out(n, 0, b_.peek().result(b_.emit(Op2::call, results, args, call, 0, {}, origin())));
        return {};
      }
      case Op::throw_: {
        if (!config_.throw_runtime || nd.nsucc > (config_.unwind_cleanups ? 1u : 0u))
          return fail("`throw` is not in the α subset");
        if (nd.nsucc && f_.succs_of(n)[0].nargs) return fail("unsupported throw successor");
        const auto& abi = *config_.throw_runtime;
        const auto type = QualType(std::uint32_t(imms[0]));
        const bool in_place = nd.flags & bit(Flag::in_place);
        const TypeLayout object = layout(type);
        const bool scalar = object.kind == TypeKind::integer || object.kind == TypeKind::pointer;
        const auto info = abi.type_info.find(type);
        if (info == abi.type_info.end())
          return fail(object.kind == TypeKind::record ? "`throw` of this class exception object is not supported yet"
                                                      : "`throw` is not in the α subset");
        const ValueId operand = in(n, 1);
        const T operand_type = object.kind == TypeKind::integer ? T::i32 : T::ptr;
        if (b_.peek().type(operand) != operand_type || (scalar && in_place))
          return fail("`throw` is not in the α subset");

        TypeLayout record;
        if (!scalar) {
          const auto layout_of = exception_layout(type);
          if (!layout_of) return fail("`throw` of this class exception object is not supported yet");
          record = *layout_of;
        }
        const auto o = origin();
        const T state_result[] = {T::state};
        ValueId state = in(n, 0);
        ValueId payload = operand;
        ValueId destroy = constant(T::ptr, 0);
        if (in_place) {
          // The object is complete in the storage exc.alloc gave it. The runtime destroys it with
          // its complete-object destructor (D1), which takes the object's address and returns
          // nothing, as `__cxa_throw`'s `void (*)(void*)` (Itanium C++ ABI §2.4.3).
          if (const auto d = abi.class_destructor.find(type); d != abi.class_destructor.end())
            destroy = emit1(Op2::symbol, T::ptr, {}, {raw(d->second)});
        } else {
          // The L1 operand has already been evaluated. Its call, if any, can unwind without
          // leaving an allocated exception object behind (Itanium EH ABI §2.4).
          const T allocation_results[] = {T::state, T::ptr};
          const auto size = scalar ? object.size : record.size;
          const ValueId allocation_args[] = {state, constant(ptr_int(), size)};
          const std::uint64_t allocation_call[] = {raw(abi.allocate), 0, 0, 0};
          const NodeId allocation = b_.emit(Op2::call, allocation_results, allocation_args, allocation_call, 0, {}, o);
          payload = b_.peek().result(allocation, 1);
          state = b_.peek().result(allocation);
          if (scalar) {
            const ValueId store_args[] = {state, payload, operand};
            const std::uint64_t alias[] = {l2::typed_alias(type)};
            state = b_.peek().result(b_.emit(Op2::store, state_result, store_args, alias, 0, {}, o));
          } else {
            state = copy_bytes(state, payload, operand, record, l2::typed_alias(type));
          }
        }
        const ValueId type_info = emit1(Op2::symbol, T::ptr, {}, {raw(info->second)});
        const ValueId throw_args[] = {state, payload, type_info, destroy};
        const std::uint64_t throw_call[] = {raw(abi.throw_), 0, 0, 0};
        const NodeId thrown = b_.emit(Op2::call, state_result, throw_args, throw_call, 0, {}, o);
        if (nd.nsucc) return unwind_throw(n, b_.peek().result(thrown));
        else b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
        return {};
      }
      case Op::rethrow: {
        // [expr.throw]/4: `__cxa_rethrow` (Itanium C++ ABI §2.5.4), unwinding to its pad as a
        // throw's call does.
        if (!config_.catch_all || config_.catch_all->rethrow == EntityId::none ||
            nd.nsucc > (config_.unwind_cleanups ? 1u : 0u))
          return fail("`throw;` is not supported yet");
        if (nd.nsucc && f_.succs_of(n)[0].nargs) return fail("unsupported rethrow successor");
        const T state_result[] = {T::state};
        const ValueId args[] = {in(n, 0)};
        const std::uint64_t call[] = {raw(config_.catch_all->rethrow), 0, 0, 0};
        const auto o = origin();
        const NodeId thrown = b_.emit(Op2::call, state_result, args, call, 0, {}, o);
        if (nd.nsucc) return unwind_throw(n, b_.peek().result(thrown));
        else b_.emit(Op2::unreachable, {}, {}, {}, 0, {}, o);
        return {};
      }
      case Op::compiler_memory_barrier:
        out(n, 0, emit1(Op2::compiler_memory_barrier, T::state, {in(n, 0)}));
        return {};
      case Op::wasm_memory_size: {
        const T res[] = {T::state, l2::ptr_int(config_.pointer_bytes)};
        const ValueId args[] = {in(n, 0)};
        const NodeId m = b_.emit(Op2::wasm_memory_size, res, args, {}, 0, {}, origin());
        out(n, 0, b_.peek().result(m, 0));
        out(n, 1, b_.peek().result(m, 1));
        return {};
      }
      case Op::wasm_memory_grow: {
        const T res[] = {T::state, l2::ptr_int(config_.pointer_bytes)};
        const ValueId args[] = {in(n, 0), in(n, 1)};
        const NodeId m = b_.emit(Op2::wasm_memory_grow, res, args, {}, 0, {}, origin());
        out(n, 0, b_.peek().result(m, 0));
        out(n, 1, b_.peek().result(m, 1));
        return {};
      }
      case Op::wasm_memory_copy:
        out(n, 0, emit1(Op2::wasm_memory_copy, T::state, {in(n, 0), in(n, 1), in(n, 2), in(n, 3)}));
        return {};
      case Op::wasm_memory_fill:
        out(n, 0, emit1(Op2::wasm_memory_fill, T::state, {in(n, 0), in(n, 1), in(n, 2), in(n, 3)}));
        return {};
      case Op::wasm_fp_unary: {
        auto rt = result_type();
        if (!rt) return fail(rt.error());
        out(n, 0, emit1(Op2::wasm_fp_unary, *rt, {in(n, 0)}, {imms[0]}));
        return {};
      }
      case Op::wasm_fp_copysign: {
        auto rt = result_type();
        if (!rt) return fail(rt.error());
        out(n, 0, emit1(Op2::wasm_fp_copysign, *rt, {in(n, 0), in(n, 1)}));
        return {};
      }
      case Op::frame_address:
        out(n, 0, emit1(Op2::frame_address, T::ptr, {in(n, 0)}, {imms[0]}));
        return {};
      case Op::return_address:
        out(n, 0, emit1(Op2::return_address, T::ptr, {in(n, 0)}, {imms[0]}));
        return {};
      case Op::asm_: {
        const ConstId text{std::uint32_t(imms[0])};
        if constexpr (requires { layout_.breakpoint_statement_asm(text); }) {
          if (nd.nopnd == 1 && nd.nres == 1) {
            if (const auto instruction = layout_.breakpoint_statement_asm(text)) {
              switch (*instruction) {
                case ast::BreakpointInstruction::x86_int3:
                  out(n, 0, emit1(Op2::int3, T::state, {in(n, 0)}));
                  return {};
              }
            }
          }
        }
        return fail("unsupported asm instruction");
      }
      case Op::unreachable: {
        emit_unreachable();
        return {};
      }
      case Op::builtin:
        if (BuiltinFn(imms[0]) == BuiltinFn::nansl) return fail("evaluating __builtin_nansl is not supported yet");
        [[fallthrough]];
      default: return fail(std::format("`{}` is not in the α subset", info(nd.op).name));
    }
  }

  // AAPCS64 C.3, C.16: an HFA the floating registers cannot hold is copied to the stack as its
  // memory image, rounded up to 8 bytes. In 8-byte slots (AAPCS64 as Linux has it) its `float`
  // members share them two by two, as System V's SSE eightbytes do: a double's bits carry two
  // floats, and a last lone float takes the low half of its slot. Apple's packed stack arguments
  // already lay out the members as in memory.
  ClassPieces stacked_hfa(const ClassPieces& p, std::size_t used) const {
    if (!config_.eight_byte_stack_slots || p.type != T::f32 || p.words < 2 ||
        used + p.words <= config_.float_arg_registers)
      return p;
    const auto words = std::uint32_t((p.size + 7) / 8);
    const auto mask = std::uint8_t((1u << words) - 1);
    return {words, T::f64, p.size, mask, mask};
  }
  // AAPCS64 C.3, C.11: when `n` registers of `piece`'s class are wanted after `used` and fewer are
  // left, those left are skipped, `add` filling each with a value no one reads.
  template <class Add>
  void pad_registers(std::size_t used, std::uint32_t n, T piece, Add&& add) const {
    std::uint32_t regs = l2::is_float(piece) ? config_.float_arg_registers : config_.int_arg_registers;
    if (used < regs && used + n > regs)
      for (std::size_t r = used; r < regs; ++r) add();
  }
  // How many of the values in `vals`, from index `first`, take a register of `piece`'s class: the
  // floating ones, or the others but the indirect result's address (`indirect`, 1 + its index).
  template <class Vals>
  std::size_t used(const Vals& vals, T piece, std::size_t first, std::uint32_t indirect) const {
    std::size_t n = 0;
    for (std::size_t i = first; i < vals.size(); ++i) {
      T t;
      if constexpr (std::same_as<std::ranges::range_value_t<Vals>, T>) t = vals[i];
      else t = b_.peek().type(vals[i]);
      if (t == T::state || i - first + 1 == indirect) continue;
      n += l2::is_float(t) == l2::is_float(piece);
    }
    return n;
  }
  // `n` integer words of a 16-byte-aligned value go to consecutive registers, from an even one
  // on AAPCS64 as Linux has it (C.8), or else on the stack at its alignment, which a `word` no
  // one reads, appended to `vals`, reaches. The words before, from index `first`, are packed by
  // their natural sizes (Apple), or take 8-byte slots.
  template <class V, class Word>
  void align_words(std::vector<V>& vals, std::size_t first, std::uint32_t indirect, std::uint32_t n, std::uint32_t align,
                   Word&& word) {
    if (const auto taken = used(vals, T::i64, first, indirect);
        config_.aapcs64_even_registers && align > 8 && taken % 2 != 0 && taken < config_.int_arg_registers)
      vals.push_back(word());
    pad_registers(used(vals, T::i64, first, indirect), n, T::i64, [&] { vals.push_back(word()); });
    if (align > 8) align_stack(vals, first, indirect, 8, align, word);
  }
  // Count only values actually spilled, including FP overflow but
  // excluding the result address in x8. Natural alignment of the
  // first piece may already provide the required object alignment.
  template <class V, class Word>
  void align_stack(std::vector<V>& vals, std::size_t first, std::uint32_t indirect, std::uint32_t slot,
                   std::uint32_t align, Word&& word) {
    std::uint32_t ints = 0, floats = 0, stack = 0;
    for (std::size_t i = first; i < vals.size(); ++i) {
      T t;
      if constexpr (std::same_as<V, T>) t = vals[i];
      else t = b_.peek().type(vals[i]);
      if (t == T::state || i - first + 1 == indirect) continue;
      if (l2::is_float(t) ? floats++ < config_.float_arg_registers : ints++ < config_.int_arg_registers) continue;
      const std::uint32_t size = config_.eight_byte_stack_slots ? 8 : l2::bytes(t, config_.pointer_bytes);
      stack = (stack + size - 1) / size * size + size;
    }
    if (ints >= config_.int_arg_registers && (stack + slot - 1) / slot * slot % align != 0)
      vals.push_back(word());
  }
  // AAPCS64 §6.8. Decide whether the whole argument fits before
  // selecting its stack representation. Share this choice between
  // entry parameters and call operands, including indirect calls.
  template <class V, class Pad>
  void place_record(std::vector<V>& vals, std::size_t first, std::uint32_t indirect,
                    ClassPieces& pieces, std::uint32_t align, Pad pad) {
    const T piece = pieces.type;
    const auto taken = used(vals, piece, first, indirect);
    pad_registers(taken, pieces.words, piece, [&] { vals.push_back(pad(piece)); });
    pieces = stacked_hfa(pieces, taken);
    if (piece != T::i64) return;
    align_words(vals, first, indirect, pieces.words, align, [&] { return pad(T::i64); });
    // #5033, native observations 18454970529. GCC keeps an
    // eight-byte start but consumes only the four remaining bytes
    // of a 4- or 12-byte record. A lone i32 needs explicit padding
    // after a ninth int. For two pieces the initial i64 aligns itself.
    if (!config_.darwin_gcc_record_tail || taken + pieces.words <= config_.int_arg_registers ||
        align != 4 || (pieces.size != 4 && pieces.size != 12)) return;
    if (pieces.words == 1)
      align_stack(vals, first, indirect, 4, 8, [&] { return pad(T::i32); });
    pieces.narrow_tail = true;
  }
  // Whether a parameter of the entry block passes in two words.
  bool has_words(BlockId b) const {
    return std::ranges::any_of(f_.params_of(b), [&](ValueId p) {
      if (f_.value(p).type.kind != TyKind::cxx) return false;
      const auto t = type_of(cxx(p));
      return t && in_words(*t);
    });
  }
  // An AMD64 record's INTEGER eightbytes, or its full stack representation. On AAPCS64
  // a small record uses integer words or, for an HFA, one floating register per member.
  // On WebAssembly, trivially copyable naturally-aligned singletons unwrap to their scalar.
  ClassPieces class_pieces(QualType c, Amd64ArgumentOrder* args = nullptr, std::uint32_t first = 0,
                           bool for_param = false) const {
    TypeLayout l = layout(c);
    if (config_.wasm_abi) {
      if (l.kind == TypeKind::member_pointer) {
        if (l.size == config_.pointer_bytes)
          return {1, l2::ptr_int(config_.pointer_bytes), l.size, 0, 0, config_.pointer_bytes};
        return {};
      }
      if (l.kind == TypeKind::complex) return {};
      if (l.kind != TypeKind::record || !l.trivial_calls || l.wasm_empty || l.wasm_singleton == T::state) return {};
      if (l.wasm_singleton == T::i128 || l.wasm_singleton == T::f128)
        return for_param ? ClassPieces{2, T::i64, 16, 0, 0, config_.pointer_bytes} : ClassPieces{};
      return {1, l.wasm_singleton, l.size, 0, 0, config_.pointer_bytes};
    }
    if (l.kind != TypeKind::record || !l.trivial_calls) return {};
    auto words = std::uint32_t((l.size + 7) / 8);
    if (config_.sysv_amd64) {
      if (l.sysv_stack_record || (l.sysv_x87_record && args)) {
        if (!args) return {};
        args->add(first, T::i64, 0, words, l.align > 8 ? 2 : 1);
        return {words, T::i64, l.size};
      }
      // A record of one x87 long double returns it in ST0 (psABI §3.2.3, X87 and X87UP).
      if (l.sysv_x87_record) return {1, T::f80, l.size};
      const std::uint8_t chunks = l.sysv_eightbytes, sse = l.sysv_sse_eightbytes;
      if (!chunks) return {};
      auto registers = std::uint32_t(std::popcount(chunks));
      if (!args) return {registers, T::i64, l.size, chunks, sse};
      // On the stack, the record's words are integer values in eightbyte slots.
      if (args->add_class(first, registers, chunks == 2 ? sse >> 1 : sse, words, l.align > 8 ? 2 : 1))
        return {registers, T::i64, l.size, chunks, sse};
      return {words, T::i64, l.size, std::uint8_t((1u << words) - 1)};
    }
    if (config_.passes_empty_argument && l.empty && l.size == 1)
      return {1, T::i8, 1};
    if (l.hfa) return {l.hfa, l.hfa_bytes == 4 ? T::f32 : l.hfa_bytes == 16 && config_.binary128 ? T::f128 : T::f64, l.size};
    if (l.size > config_.composite_in_registers) return {};
    return {words, T::i64, l.size};
  }
  // System V AMD64: a class result the caller provides memory for, whose address it passes
  // as the first INTEGER argument and the callee returns in RAX. A class not trivial for calls
  // (Itanium C++ ABI §3.1.3.1), empty or not, or one of more than two eightbytes (psABI §3.2.3,
  // MEMORY) unless it is NO_CLASS, as -fcompat=gcc keeps one of empty classes at any size.
  bool sysv_memory_result(QualType c) const {
    TypeLayout l = layout(c);
    return l.kind == TypeKind::record && !l.copy_abi_unknown && !l.layout_uncertain &&
           ((!l.trivial_calls && !l.calls_abi_uncertain) ||
            (!l.empty && !l.sysv_empty_record && (l.sysv_stack_record || l.size > 16)));
  }
  // WebAssembly BasicCABI: indirect records, 128-bit singletons, and member function pointers
  // return via a prepended sret pointer parameter and void Wasm result.
  bool wasm_memory_result(QualType c) const {
    TypeLayout l = layout(c);
    if (l.kind == TypeKind::member_pointer) return l.size > config_.pointer_bytes;
    if (l.kind == TypeKind::complex) return true;
    return l.kind == TypeKind::record && !l.wasm_empty && !l.copy_abi_unknown && !l.layout_uncertain &&
           (!l.trivial_calls || l.wasm_singleton == T::state || l.wasm_singleton == T::i128 ||
            l.wasm_singleton == T::f128);
  }
  // Apple's Darwin convention omits empty call-trivial arguments (#116). GCC transports the
  // one-byte empty argument. System V omits a NO_CLASS record in every call, through a pointer or
  // an ellipsis too; GCC and Clang agree on a variadic one only up to 16 bytes (#641).
  // WebAssembly omits Wasm-empty records in all direct and indirect calls.
  bool omits_class_transport(const TypeLayout& l, bool result, bool variadic = false) const {
    if (config_.wasm_abi) return l.kind == TypeKind::record && l.trivial_calls && l.wasm_empty;
    if (config_.sysv_amd64) return l.sysv_empty_record && (!variadic || l.size <= 16);
    return l.kind == TypeKind::record && l.trivial_calls && l.empty &&
           (result || !config_.passes_empty_argument || (l.size != 1 && !config_.passes_empty_records));
  }
  // An ABI-local class object. AAPCS64 rounds it up to permit full-word accesses.
  ValueId frame_object(const TypeLayout& l) {
    const bool exact = config_.sysv_amd64 || config_.wasm_abi;
    std::uint64_t size = exact ? l.size : (l.size + 7) / 8 * 8;
    std::uint32_t align = exact ? l.align : std::max<std::uint32_t>(l.align, 8);
    return emit1(Op2::alloca, T::ptr, {}, {size, align, 0x80000000u + frame_objects_++});
  }
  // AAPCS64 §6.8 and AMD64 psABI §3.2.3 allocate whole integer words,
  // but a caller's materialized object may end partway through the last
  // word. Pack only the bytes present in the object on both targets.
  ValueId load_class_piece(ValueId s, ValueId obj, const ClassPieces& pieces, std::uint32_t i) {
    const auto offset = pieces.offset(i);
    const T type = pieces.type_at(i);
    if (config_.wasm_abi || type != T::i64 || pieces.width(i) == 8)
      return emit1(Op2::load, type, {s, add_offset(obj, offset)}, {0});
    ValueId word{};
    const auto size = pieces.width(i);
    for (std::uint64_t done = 0; done < size;) {
      const auto width = std::bit_floor(size - done);
      T t = *l2::int_of_bits(width * 8);
      ValueId piece = emit1(Op2::load, t, {s, add_offset(obj, offset + done)}, {0});
      piece = resize(piece, T::i64, false);
      if (!done) word = piece;
      else {
        piece = emit1(Op2::shl, T::i64, {piece, constant(T::i64, 8 * done)});
        word = emit1(Op2::or_, T::i64, {word, piece});
      }
      done += width;
    }
    return word;
  }
  ValueId store_class_piece(ValueId s, ValueId obj, const ClassPieces& pieces, std::uint32_t i, ValueId v,
                            bool bounded) {
    const auto offset = pieces.offset(i);
    if (pieces.type_at(i) == T::i64) return store_piece(s, obj, offset, bounded ? pieces.width(i) : 8, v);
    auto o = origin();
    T st[] = {T::state};
    ValueId ops[] = {s, add_offset(obj, offset), v};
    std::uint64_t im[] = {0};
    return b_.peek().result(b_.emit(Op2::store, st, ops, im, 0, {}, o));
  }
  // Stores the low `size` bytes of the 64-bit word `v` at `p + off`, little-endian, in pieces
  // that do not write past them.
  ValueId store_piece(ValueId s, ValueId p, std::uint64_t off, std::uint64_t size, ValueId v) {
    std::uint64_t done = 0;
    while (done < size) {
      std::uint64_t w = 8;
      while (w > size - done) w /= 2;
      ValueId piece = done ? emit1(Op2::lshr, T::i64, {v, constant(T::i64, std::int64_t(8 * done))}) : v;
      T t = *l2::int_of_bits(w * 8);
      if (t != T::i64) piece = emit1(Op2::trunc, t, {piece});
      auto o = origin();
      T st[] = {T::state};
      ValueId ops[] = {s, add_offset(p, off + done), piece};
      std::uint64_t im[] = {0};
      s = b_.peek().result(b_.emit(Op2::store, st, ops, im, 0, {}, o));
      done += w;
    }
    return s;
  }

  static constexpr std::uint64_t bulk_max_unroll_chunks = 16;
  static constexpr std::uint64_t bulk_max_unroll_bytes = 64;

  static constexpr std::uint64_t bulk_step(std::uint32_t align) {
    std::uint64_t w = 8;
    while (w > 1 && w > align) w /= 2;
    return w;
  }

  static constexpr bool should_use_bulk(std::uint64_t size, std::uint32_t align) {
    const std::uint64_t step = bulk_step(align);
    return size > bulk_max_unroll_bytes || size > bulk_max_unroll_chunks * step;
  }

  // Copies the object at `src` to `dst`, chunk by chunk, using bulk memory ops on WebAssembly
  // or a compact counted loop on native targets for large objects.
  ValueId copy_bytes(ValueId s, ValueId dst, ValueId src, const TypeLayout& l, std::uint64_t alias) {
    if (l.size == 0) return s;
    std::uint64_t off = 0;
    if (should_use_bulk(l.size, l.align)) {
      if (config_.wasm_abi) {
        return emit1(Op2::wasm_memory_copy, T::state, {s, dst, src, constant(ptr_int(), std::int64_t(l.size))});
      }
      const std::uint64_t step = bulk_step(l.align);
      const std::uint64_t bulk_bytes = (l.size / step) * step;
      const T t = *l2::int_of_bits(step * 8);
      const T pi = ptr_int();
      const auto o = origin();
      const ValueId zero_off = constant(pi, 0);
      const ValueId step_v = constant(pi, std::int64_t(step));
      const ValueId limit_v = constant(pi, std::int64_t(bulk_bytes));
      const BlockId hdr_id{std::uint32_t(b_.peek().blocks.size())};
      const BlockId cont_id{raw(hdr_id) + 1};
      const l2::Builder::SuccArgs enter[] = {{hdr_id, {s, zero_off}}};
      b_.emit(Op2::br, {}, {}, {}, 0, enter, o);
      const T hdr_params[] = {T::state, pi};
      const BlockId hdr = b_.begin_block(hdr_params);
      const ValueId cur_s = b_.param(hdr, 0);
      const ValueId cur_off = b_.param(hdr, 1);
      const ValueId src_at = emit1(Op2::ptradd, T::ptr, {src, cur_off});
      const ValueId dst_at = emit1(Op2::ptradd, T::ptr, {dst, cur_off});
      const ValueId v = b_.value(Op2::load, t, {cur_s, src_at}, {alias}, 0, o);
      const T st[] = {T::state};
      const ValueId store_ops[] = {cur_s, dst_at, v};
      const std::uint64_t im[] = {alias};
      const ValueId next_s = b_.peek().result(b_.emit(Op2::store, st, store_ops, im, 0, {}, o));
      const ValueId next_off = emit1(Op2::add, pi, {cur_off, step_v});
      const ValueId more = emit1(Op2::icmp, T::i1, {next_off, limit_v}, {std::to_underlying(Pred::ult)});
      const l2::Builder::SuccArgs loop_edges[] = {{hdr, {next_s, next_off}}, {cont_id, {next_s}}};
      b_.emit(Op2::cond_br, {}, std::span(&more, 1), {}, 0, loop_edges, o);
      const T cont_params[] = {T::state};
      const BlockId after = b_.begin_block(cont_params);
      s = b_.param(after, 0);
      off = bulk_bytes;
    }
    while (off < l.size) {
      std::uint64_t w = 8;
      while (w > 1 && (w > l.size - off || off % w || w > l.align)) w /= 2;
      T t = *l2::int_of_bits(w * 8);
      auto o = origin();
      ValueId v = b_.value(Op2::load, t, {s, add_offset(src, off)}, {alias}, 0, o);
      T st[] = {T::state};
      ValueId ops[] = {s, add_offset(dst, off), v};
      std::uint64_t im[] = {alias};
      s = b_.peek().result(b_.emit(Op2::store, st, ops, im, 0, {}, o));
      off += w;
    }
    return s;
  }

  // Stores zero over the object at `p` (the erroneous value is zero on every target, and `zero`
  // initialization is zero), using bulk memory ops on WebAssembly or a compact counted loop on
  // native targets for large objects.
  ValueId zero(ValueId s, ValueId p, const TypeLayout& l, std::uint64_t alias) {
    if (l.size == 0) return s;
    // Large objects use a bounded zero-fill operation. Expanding every word creates
    // enough temporary values to exhaust frame space before storing into the object itself.
    if (!config_.wasm_abi && l.size > 64)
      return emit1(Op2::zero_region, T::state, {s, p}, {l.size, std::min<std::uint64_t>(8, l.align), alias});
    std::uint64_t off = 0;
    if (should_use_bulk(l.size, l.align)) {
      if (config_.wasm_abi) {
        return emit1(Op2::wasm_memory_fill, T::state,
                     {s, p, constant(T::i32, 0), constant(ptr_int(), std::int64_t(l.size))});
      }
      const std::uint64_t step = bulk_step(l.align);
      const std::uint64_t bulk_bytes = (l.size / step) * step;
      const T t = *l2::int_of_bits(step * 8);
      const T pi = ptr_int();
      const auto o = origin();
      const ValueId zero_off = constant(pi, 0);
      const ValueId step_v = constant(pi, std::int64_t(step));
      const ValueId limit_v = constant(pi, std::int64_t(bulk_bytes));
      const ValueId zero_val = constant(t, 0);
      const BlockId hdr_id{std::uint32_t(b_.peek().blocks.size())};
      const BlockId cont_id{raw(hdr_id) + 1};
      const l2::Builder::SuccArgs enter[] = {{hdr_id, {s, zero_off}}};
      b_.emit(Op2::br, {}, {}, {}, 0, enter, o);
      const T hdr_params[] = {T::state, pi};
      const BlockId hdr = b_.begin_block(hdr_params);
      const ValueId cur_s = b_.param(hdr, 0);
      const ValueId cur_off = b_.param(hdr, 1);
      const ValueId at = emit1(Op2::ptradd, T::ptr, {p, cur_off});
      const T st[] = {T::state};
      const ValueId store_ops[] = {cur_s, at, zero_val};
      const std::uint64_t im[] = {alias};
      const ValueId next_s = b_.peek().result(b_.emit(Op2::store, st, store_ops, im, 0, {}, o));
      const ValueId next_off = emit1(Op2::add, pi, {cur_off, step_v});
      const ValueId more = emit1(Op2::icmp, T::i1, {next_off, limit_v}, {std::to_underlying(Pred::ult)});
      const l2::Builder::SuccArgs loop_edges[] = {{hdr, {next_s, next_off}}, {cont_id, {next_s}}};
      b_.emit(Op2::cond_br, {}, std::span(&more, 1), {}, 0, loop_edges, o);
      const T cont_params[] = {T::state};
      const BlockId after = b_.begin_block(cont_params);
      s = b_.param(after, 0);
      off = bulk_bytes;
    }
    while (off < l.size) {
      std::uint64_t w = 8;
      while (w > 1 && (w > l.size - off || off % w || w > l.align)) w /= 2;
      T t = *l2::int_of_bits(w * 8);
      ValueId at = add_offset(p, off);
      auto o = origin();
      T st[] = {T::state};
      ValueId ops[] = {s, at, constant(t, 0)};
      std::uint64_t im[] = {alias};
      s = b_.peek().result(b_.emit(Op2::store, st, ops, im, 0, {}, o));
      off += w;
    }
    return s;
  }
};

template <layout_source L>
std::expected<l2::Function, LowerError> lower(const Function& f, EntityId name, const L& layout,
                                              const LowerConfig& config) {
  return Lowering<L>(f, name, layout, config).run();
}

template <layout_source L>
std::expected<CoroutinePlan, LowerError> Lowering<L>::plan(std::array<EntityId, 2> pieces) {
  CoroutinePlan p;
  p.pieces = pieces;
  const std::size_t nblocks = f_.blocks.size(), nvalues = f_.values.size(), nnodes = f_.nodes.size();
  std::optional<NodeId> start, begin;
  for (std::uint32_t i = 0; i < nnodes; ++i) {
    at_ = NodeId(i);
    const Op op = f_.nodes[i].op;
    if (op == Op::coro__start) {
      if (start) return fail("a coroutine starts once");
      start = at_;
    }
    if (op == Op::coro__begin) {
      if (begin) return fail("a coroutine's frame is bound once");
      begin = at_;
    }
  }
  at_ = NodeId(0);
  if (!start || !begin) return fail("a coroutine needs `coro.begin` and `coro.start`");
  p.start = *start;
  p.begin = *begin;
  p.memory = f_.operands_of(*begin)[1];
  p.promise = f_.operands_of(*begin)[2];
  auto block_of = [&](ValueId v) {
    const Value& value = f_.value(v);
    return value.param ? value.def : f_.node(NodeId(value.def)).block;
  };
  auto def_op = [&](ValueId v) -> std::optional<Op> {
    const Value& value = f_.value(v);
    if (value.param) return std::nullopt;
    return f_.node(NodeId(value.def)).op;
  };
  auto succ_targets = [&](NodeId t) {
    std::vector<std::uint32_t> out;
    for (const Succ& s : f_.succs_of(t)) out.push_back(raw(s.target));
    return out;
  };

  // The regions.
  auto walk = [&](std::uint32_t root, bool ramp) {
    std::vector<std::uint8_t> seen(nblocks);
    std::vector<std::uint32_t> work{root};
    seen[root] = 1;
    while (!work.empty()) {
      const std::uint32_t b = work.back();
      work.pop_back();
      const NodeId t = f_.terminator(BlockId(b));
      const auto targets = succ_targets(t);
      for (std::uint32_t i = 0; i < targets.size(); ++i) {
        if (ramp && t == p.start && i == 0) continue;
        if (f_.node(t).op == Op::consteval_br && i == 0) continue;
        if (!seen[targets[i]]) {
          seen[targets[i]] = 1;
          work.push_back(targets[i]);
        }
      }
    }
    return seen;
  };
  at_ = p.start;
  p.ramp = walk(0, true);
  p.body = walk(raw(f_.succs_of(p.start)[0].target), false);
  for (std::uint32_t b = 0; b < nblocks; ++b)
    if (p.ramp[b] && p.body[b]) return fail(std::format("block {} is in both the ramp and the body", b));
  if (!p.ramp[f_.node(p.start).block] || !p.ramp[f_.node(p.begin).block])
    return fail("`coro.begin` and `coro.start` belong to the ramp");
  for (const Succ& s : f_.succs_of(p.start))
    if (s.nargs) return fail("`coro.start`'s successors take no arguments");

  // The suspend points, and the index each starts the resume and destroy functions at.
  p.resume_targets.push_back({0, f_.succs_of(p.start)[0].target});
  std::vector<std::uint32_t> saved;
  for (std::uint32_t i = 0; i < nnodes; ++i) {
    const Node& nd = f_.nodes[i];
    at_ = NodeId(i);
    if (nd.op == Op::coro__save) saved.push_back(std::uint32_t(f_.imms_of(at_)[0]));
    if (nd.op != Op::coro__suspend && nd.op != Op::coro__transfer) continue;
    if (!p.body[nd.block]) return fail("a suspend point outside the body");
    const std::uint32_t index = std::uint32_t(f_.imms_of(at_)[0]);
    if (index == 0 || std::ranges::contains(p.destroy_targets, index, &CoroutinePlan::Target::index))
      return fail("each suspend point has its own index, from 1");
    for (const Succ& s : f_.succs_of(at_))
      if (s.nargs) return fail("a suspend point's successors take no arguments");
    p.resume_targets.push_back({index, f_.succs_of(at_)[0].target});
    p.destroy_targets.push_back({index, f_.succs_of(at_)[1].target});
  }
  for (std::uint32_t index : saved)
    if (!std::ranges::contains(p.destroy_targets, index, &CoroutinePlan::Target::index))
      return fail("`coro.save` names no suspend point");
  std::ranges::sort(p.resume_targets, {}, &CoroutinePlan::Target::index);
  std::ranges::sort(p.destroy_targets, {}, &CoroutinePlan::Target::index);

  // Uses by block, and the save windows: from `coro.save` to the end of its block.
  std::vector<std::vector<ValueId>> uses(nblocks);
  std::vector<std::uint8_t> used_in_body(nvalues), in_window(nnodes), after_call(nnodes);
  for (std::uint32_t b = 0; b < nblocks; ++b) {
    if (!p.ramp[b] && !p.body[b]) continue;
    bool window = false, called = false;
    auto use = [&](ValueId v) {
      if (!std::ranges::contains(uses[b], v)) uses[b].push_back(v);
      if (p.body[b]) used_in_body[raw(v)] = 1;
    };
    for (NodeId n : f_.nodes_of(BlockId(b))) {
      if (window) {
        in_window[raw(n)] = 1;
        after_call[raw(n)] = called;
      }
      const Op op = f_.node(n).op;
      if (op == Op::coro__save) window = true;
      if (window && (op == Op::call || op == Op::call_ind)) called = true;
      for (ValueId v : f_.operands_of(n)) use(v);
      for (const Succ& s : f_.succs_of(n))
        for (ValueId v : f_.args_of(s)) use(v);
    }
  }

  // Frame objects: the promise, the ramp's the body uses, and the body's outside a window.
  p.object.assign(nnodes, -1);
  struct Item {
    std::uint64_t size, align, order;
    bool object;
    std::uint32_t id;
  };
  std::vector<Item> items;
  const auto promise_def = def_op(p.promise);
  if (promise_def != Op::alloc || f_.value(p.promise).index != 1)
    return fail("the promise is an `alloc`");
  const NodeId promise_node{f_.value(p.promise).def};
  for (std::uint32_t i = 0; i < nnodes; ++i) {
    const Node& nd = f_.nodes[i];
    if (nd.op != Op::alloc || NodeId(i) == promise_node) continue;
    const ValueId address = l1_result(NodeId(i), 1);
    const bool frame = p.body[nd.block] ? !in_window[i] : p.ramp[nd.block] && used_in_body[raw(address)];
    if (!frame) continue;
    at_ = NodeId(i);
    const auto imms = f_.imms_of(at_);
    if (Storage(imms[1]) != Storage::automatic && Storage(imms[1]) != Storage::temporary)
      return fail(std::format("{} storage is not in the α subset", ir::name_of(Storage(imms[1]))));
    const TypeLayout l = layout(QualType(std::uint32_t(imms[0])));
    items.push_back({std::max<std::uint64_t>(l.size, 1), l.align, i, true, i});
  }
  auto frame_object = [&](ValueId v) {
    const auto op = def_op(v);
    if (op == Op::coro__frame || op == Op::coro__size) return true;
    if (op != Op::alloc || f_.value(v).index != 1) return false;
    const NodeId n{f_.value(v).def};
    return n == promise_node ||
           std::ranges::any_of(items, [&](const Item& item) { return item.object && item.id == raw(n); });
  };

  // Frame-derived addresses, for the save windows' rules (D5).
  std::vector<std::uint8_t> derived(nvalues);
  derived[raw(p.memory)] = 1;
  for (std::uint32_t v = 0; v < nvalues; ++v)
    if (frame_object(ValueId(v))) derived[v] = 1;
  for (bool changed = true; changed;) {
    changed = false;
    auto mark = [&](ValueId v) {
      if (!derived[raw(v)]) derived[raw(v)] = changed = true;
    };
    for (std::uint32_t i = 0; i < nnodes; ++i) {
      const Node& nd = f_.nodes[i];
      const auto ops = f_.operands_of(NodeId(i));
      switch (nd.op) {
        case Op::ptr_member: case Op::ptr_derived: case Op::ptr_add: case Op::ptr_cast: case Op::ptr_reinterpret:
          if (derived[raw(ops[0])]) mark(l1_result(NodeId(i)));
          break;
        default: break;
      }
      for (const Succ& s : f_.succs_of(NodeId(i))) {
        const auto args = f_.args_of(s);
        const auto params = f_.params_of(s.target);
        const std::size_t implicit = params.size() - args.size();
        for (std::size_t k = 0; k < args.size(); ++k)
          if (derived[raw(args[k])]) mark(ValueId(raw(*params.begin()) + std::uint32_t(implicit + k)));
      }
    }
  }
  // Reads and writes of memory, by the operand that addresses it.
  auto access = [&](NodeId n, bool& reads, bool& writes) {
    const auto ops = f_.operands_of(n);
    reads = writes = false;
    switch (f_.node(n).op) {
      case Op::load: case Op::bit_field_load: case Op::atomic__load: reads = derived[raw(ops[1])]; break;
      case Op::store: case Op::bit_field_store: case Op::atomic__store: writes = derived[raw(ops[1])]; break;
      case Op::atomic__rmw: case Op::atomic__cmpxchg: reads = writes = derived[raw(ops[1])]; break;
      case Op::copy:
        writes = derived[raw(ops[1])];
        reads = derived[raw(ops[2])];
        break;
      default: break;
    }
  };
  for (std::uint32_t i = 0; i < nnodes; ++i) {
    if (!in_window[i]) continue;
    at_ = NodeId(i);
    bool reads, writes;
    access(at_, reads, writes);
    if (writes) return fail("the frame is written after `coro.save`, which suspends the coroutine");
    if (reads && after_call[i]) return fail("the frame is read after the `await_suspend` call, when the coroutine may be gone");
    for (ValueId r : f_.results_of(at_))
      for (std::uint32_t b = 0; b < nblocks; ++b)
        if (b != f_.nodes[i].block && std::ranges::contains(uses[b], r))
          return fail("a value defined after `coro.save` is used after the suspend point");
  }
  // After `coro.start` the ramp does not touch the frame, which may be gone.
  {
    std::vector<std::uint8_t> after = walk(raw(f_.succs_of(p.start)[1].target), true);
    for (std::uint32_t b = 0; b < nblocks; ++b) {
      if (!after[b]) continue;
      if (!p.ramp[b]) return fail("the ramp's continuation reaches the body");
      for (NodeId n : f_.nodes_of(BlockId(b))) {
        at_ = n;
        bool reads, writes;
        access(n, reads, writes);
        if (reads || writes) return fail("the ramp touches the frame after `coro.start`");
      }
    }
  }

  // Slots for the values a block other than their own uses in the body.
  p.slot.assign(nvalues, -1);
  p.slot_type.assign(nvalues, T::i64);
  p.store_at_definition.assign(nvalues, 0);
  p.reload.assign(nblocks, {});
  std::vector<std::uint8_t> needs(nvalues);
  for (std::uint32_t b = 0; b < nblocks; ++b) {
    if (!p.body[b]) continue;
    for (ValueId v : uses[b]) {
      if (block_of(v) == b) continue;
      if (f_.value(v).type.kind != TyKind::cxx) return fail(std::format("block {} uses another block's state", b));
      p.reload[b].push_back(v);
      if (!frame_object(v)) needs[raw(v)] = 1;
    }
  }
  for (std::uint32_t v = 0; v < nvalues; ++v) {
    if (!needs[v]) continue;
    const std::uint32_t b = block_of(ValueId(v));
    if (!p.ramp[b] && !p.body[b]) return fail(std::format("%{} is defined in no block of the coroutine", v));
    auto t = type_of(cxx(ValueId(v)));
    if (!t) return fail(t.error());
    p.slot_type[v] = *t;
    const std::uint64_t size = l2::bytes(memory_type(*t));
    items.push_back({size, std::uint32_t(size), nnodes + v, false, v});
    if (p.body[b]) p.store_at_definition[v] = 1;
    else p.at_start.push_back(ValueId(v));
  }

  // The layout: the header, the promise at the offset the ABI fixes, the index, then the rest,
  // largest alignment first, then in order of definition.
  const TypeLayout promise = layout(QualType(std::uint32_t(f_.imms_of(promise_node)[0])));
  if (promise.unusable_class_alignment) return fail(alignment_error);
  const auto round = [](std::uint64_t x, std::uint64_t a) { return (x + a - 1) / a * a; };
  const std::uint64_t header = 2 * 8;  // two code pointers on both 64-bit targets
  const std::uint64_t promise_offset = round(header, promise.align);
  p.object[raw(promise_node)] = std::int64_t(promise_offset);
  p.index_offset = round(promise_offset + promise.size, 4);
  std::uint64_t end = p.index_offset + 4, align = std::max<std::uint64_t>(8, promise.align);
  std::ranges::stable_sort(items, [](const Item& a, const Item& b) {
    return a.align != b.align ? a.align > b.align : a.order < b.order;
  });
  for (const Item& item : items) {
    end = round(end, item.align);
    if (item.object) p.object[item.id] = std::int64_t(end);
    else p.slot[item.id] = std::int64_t(end);
    end += item.size;
    align = std::max(align, item.align);
  }
  // The frame's storage is aligned only as its allocation is; realigning it for a stricter
  // promise or object is not done yet (#3911).
  if (align > config_.coroutine_frame_alignment)
    return fail(std::format("a coroutine frame object aligned to {} bytes is not supported yet (the frame is aligned to {})",
                            align, config_.coroutine_frame_alignment));
  p.size = round(end, align);
  return p;
}

template <layout_source L>
std::expected<CoroutinePieces, LowerError> lower_coroutine(const Function& f, EntityId name,
                                                           std::array<EntityId, 2> pieces, const L& layout,
                                                           const LowerConfig& config) {
  auto plan = Lowering<L>(f, name, layout, config).plan(pieces);
  if (!plan) return std::unexpected(plan.error());
  CoroutinePieces out;
  for (auto [piece, result] : {std::pair{Piece::ramp, &out.ramp}, std::pair{Piece::resume, &out.resume},
                               std::pair{Piece::destroy, &out.destroy}}) {
    Lowering<L> lowering(f, name, layout, config);
    lowering.set_piece(piece, *plan);
    auto l = lowering.run();
    if (!l) return std::unexpected(l.error());
    *result = std::move(*l);
  }
  return out;
}

}  // namespace ycxx::ir
