// Module implementation unit for ycxx.ir.legalize.
// Kept out of legalize.cppm so routine edits do not regenerate BMIs across downstream modules.
module ycxx.ir.legalize;

import std;
import ycxx.ir;
import ycxx.ir.l2;

namespace ycxx::ir {
namespace {

using l2::Op;
using T = l2::Type;

class Legalize {
 public:
  Legalize(const l2::Function& f, const Int128Support& target, EntityId (*resolve)(const void*, Runtime),
           const void* resolve_ctx)
      : f_(f), target_(target), resolve_(resolve), resolve_ctx_(resolve_ctx), map_(f.values.size()) {
    b_.set_pointer_bytes(f.pointer_bytes);
  }

  std::expected<l2::Function, LegalizeError> run() {
    for (BlockId b : f_.block_ids()) block(b);
    if (error_) return std::unexpected(std::move(*error_));
    std::vector<T> results = f_.results;
    if (std::ranges::contains(results, T::i128) && !target_.values)
      return std::unexpected(LegalizeError{std::nullopt, "an i128 result"});
    if (std::ranges::contains(results, T::f128) && target_.split_f128)
      return std::unexpected(LegalizeError{std::nullopt, "an f128 result"});
    l2::Function out = b_.finish(std::move(results));
    out.indirect_result = f_.indirect_result;
    out.handler_chains = f_.handler_chains;
    out.type_table = f_.type_table;
    out.pointer_bytes = f_.pointer_bytes;
    out.function_symbols = f_.function_symbols;
    return out;
  }

 private:
  // A value of the input: itself in the output, or the halves of an i128 / split f128.
  struct Value {
    ValueId whole = ValueId(none);
    std::array<ValueId, 2> half{ValueId(none), ValueId(none)};
    std::optional<std::int64_t> constant;  // a `const`'s value, for shift amounts
  };
  using Halves = std::array<ValueId, 2>;

  const l2::Function& f_;
  const Int128Support& target_;
  EntityId (*resolve_)(const void*, Runtime);
  const void* resolve_ctx_;
  l2::Builder b_;
  std::vector<Value> map_;
  std::optional<LegalizeError> error_;
  NodeId at_ = NodeId(none);
  // The block's latest `!state` in the input: what a runtime call follows. The states a call in this
  // block replaced, to restore where the block does not dominate.
  ValueId state_ = ValueId(none);
  std::vector<std::pair<ValueId, ValueId>> replaced_;
  std::uint32_t sret_slots_ = 0;  // indirect sret alloca ordinals (0xc0000000+)

  bool wide(ValueId v) const { return f_.type(v) == T::i128; }
  bool quad(ValueId v) const { return f_.type(v) == T::f128; }
  bool split(ValueId v) const { return (wide(v) && !target_.values) || (quad(v) && target_.split_f128); }
  void fail(std::string why) {
    if (error_) return;
    std::optional<NodeId> l1;
    if (raw(at_) != none && !origin().empty()) l1 = origin().front().node;
    error_ = LegalizeError{l1, std::move(why)};
  }

  std::span<const Origin> origin() const { return f_.origins.size() ? f_.origins.of(at_) : std::span<const Origin>{}; }
  ValueId emit(Op op, T t, std::initializer_list<ValueId> ops, std::initializer_list<std::uint64_t> imms = {}, Flags flags = 0) {
    return b_.value(op, t, ops, imms, flags, origin());
  }
  ValueId i64(Op op, ValueId a, ValueId c) { return emit(op, T::i64, {a, c}); }
  ValueId constant(std::int64_t v) { return emit(Op::const_, T::i64, {}, {std::uint64_t(v)}); }
  ValueId icmp(Pred p, ValueId a, ValueId c) { return emit(Op::icmp, T::i1, {a, c}, {std::to_underlying(p)}); }
  ValueId select(ValueId c, ValueId a, ValueId d) { return emit(Op::select, T::i64, {c, a, d}); }

  Halves halves(ValueId v) {
    const Value& m = map_[raw(v)];
    if (raw(m.half[0]) != none) return m.half;
    // Taken apart at each use: a half made here need not dominate another block's use.
    return {emit(Op::trunc, T::i64, {m.whole}), emit(Op::high, T::i64, {m.whole})};
  }
  ValueId whole(ValueId v) const { return map_[raw(v)].whole; }
  void set(ValueId v, ValueId out) { map_[raw(v)].whole = out; }
  // The halves of `v`, joined when the target holds it whole.
  void set(ValueId v, Halves h) {
    if (wide(v) && target_.values) set(v, emit(Op::pair, T::i128, {h[0], h[1]}));
    else if (quad(v) && !target_.split_f128) set(v, emit(Op::pair, T::f128, {h[0], h[1]}));
    else map_[raw(v)].half = h;
  }
  // `v` in a value list: itself or its halves.
  void append(std::vector<ValueId>& out, ValueId v) const {
    if (split(v)) out.append_range(map_[raw(v)].half);
    else out.push_back(whole(v));
  }

  void block(BlockId b) {
    std::vector<T> params;
    for (ValueId p : f_.params_of(b)) {
      if (!split(p)) {
        params.push_back(f_.type(p));
      } else if (raw(b) == 0) {
        return fail(wide(p) ? "an i128 parameter" : "an f128 parameter");  // `lower` passes words
      } else {
        params.insert(params.end(), 2, T::i64);
      }
    }
    BlockId nb = b_.begin_block(params);
    std::uint32_t i = 0;
    state_ = ValueId(none);
    replaced_.clear();
    for (ValueId p : f_.params_of(b)) {
      if (split(p)) {
        map_[raw(p)].half = {b_.param(nb, i), b_.param(nb, i + 1)};
        i += 2;
        continue;
      }
      set(p, b_.param(nb, i++));
      if (f_.type(p) == T::state) state_ = p;
    }
    for (NodeId n : f_.nodes_of(b)) {
      at_ = n;
      if (error_) return;
      node(n);
      const l2::Node& nd = f_.node(n);
      if (raw(state_) == none)  // a block without a state parameter reads a dominating one
        for (ValueId v : f_.operands_of(n))
          if (f_.type(v) == T::state) state_ = v;
      for (std::uint32_t r = 0; r < nd.nres; ++r)
        if (f_.type(f_.result(n, r)) == T::state) state_ = f_.result(n, r);
    }
    for (auto [state, before] : replaced_ | std::views::reverse) set(state, before);
  }

  void node(NodeId n) {
    const l2::Node& nd = f_.node(n);
    const auto ops = f_.operands_of(n);
    bool any_wide = std::ranges::any_of(ops, [&](ValueId v) { return wide(v); });
    bool any_quad = std::ranges::any_of(ops, [&](ValueId v) { return quad(v); });
    for (std::uint32_t r = 0; r < nd.nres; ++r) {
      any_wide |= wide(f_.result(n, r));
      any_quad |= quad(f_.result(n, r));
    }
    for (const Succ& s : f_.succs_of(n))
      for (ValueId v : f_.args_of(s)) {
        any_wide |= wide(v);
        any_quad |= quad(v);
      }
    if (nd.op == Op::const_) map_[raw(f_.result(n))].constant = std::int64_t(f_.imms_of(n)[0]);
    if (binary128(n)) return;
    if ((!any_wide || target_.has(nd.op)) && (!any_quad || !target_.split_f128)) return keep(n);
    expand(n);
  }

  // The f128 operations the target's instructions lack, expanded; false for any other node.
  bool binary128(NodeId n) {
    const l2::Node& nd = f_.node(n);
    const auto ops = f_.operands_of(n);
    const auto imms = f_.imms_of(n);
    const ValueId result = nd.nres ? f_.result(n) : ValueId(none);
    const bool in = !ops.empty() && quad(ops[0]);
    const bool out = raw(result) != none && quad(result);
    auto one = [&](Runtime fn, std::initializer_list<ValueId> args, T type) {
      std::vector<ValueId> operands;
      for (ValueId v : args) {
        if (wide(v) || (quad(v) && target_.split_f128)) operands.append_range(halves(v));
        else operands.push_back(whole(v));
      }
      if (type == T::i128 || (type == T::f128 && target_.indirect_128_returns)) {
        if (auto h = call_128_result(fn, operands)) set(result, *h);
        return;
      }
      if (type == T::f128 && target_.split_f128) {
        const T words[] = {T::i64, T::i64};
        if (auto r = call(fn, operands, words); !r.empty()) set(result, Halves{r[0], r[1]});
        return;
      }
      const T types[] = {type};
      if (auto r = call(fn, operands, types); !r.empty()) set(result, r[0]);
    };
    switch (nd.op) {
      case Op::fadd: case Op::fsub: case Op::fmul: case Op::fdiv: {
        if (!out) return false;
        const Runtime fn = nd.op == Op::fadd ? Runtime::f128_add : nd.op == Op::fsub ? Runtime::f128_sub
                         : nd.op == Op::fmul ? Runtime::f128_mul : Runtime::f128_div;
        one(fn, {ops[0], ops[1]}, T::f128);
        return true;
      }
      case Op::fcmp: {
        if (!in) return false;
        // Each routine returns an int whose comparison with zero is the predicate's answer, and
        // false for unordered operands but for `ne`.
        Runtime fn = Runtime::f128_eq;
        Pred against = Pred::eq;
        switch (Pred(imms[0])) {
          case Pred::eq: fn = Runtime::f128_eq; against = Pred::eq; break;
          case Pred::ne: fn = Runtime::f128_ne; against = Pred::ne; break;
          case Pred::lt: fn = Runtime::f128_lt; against = Pred::slt; break;
          case Pred::le: fn = Runtime::f128_le; against = Pred::sle; break;
          case Pred::gt: fn = Runtime::f128_gt; against = Pred::sgt; break;
          case Pred::ge: fn = Runtime::f128_ge; against = Pred::sge; break;
          default: fail("an f128 comparison by an integer predicate"); return true;
        }
        std::vector<ValueId> args;
        if (target_.split_f128) {
          args.append_range(halves(ops[0]));
          args.append_range(halves(ops[1]));
        } else {
          args.push_back(whole(ops[0]));
          args.push_back(whole(ops[1]));
        }
        const T types[] = {T::i32};
        if (auto r = call(fn, args, types); !r.empty())
          set(result, emit(Op::icmp, T::i1, {r[0], emit(Op::const_, T::i32, {}, {0})}, {std::to_underlying(against)}));
        return true;
      }
      case Op::fpext:
        if (!out) return false;
        one(f_.type(ops[0]) == T::f32 ? Runtime::f32_to_f128 : Runtime::f64_to_f128, {ops[0]}, T::f128);
        return true;
      case Op::fptrunc:
        if (!in) return false;
        one(f_.type(result) == T::f32 ? Runtime::f128_to_f32 : Runtime::f128_to_f64, {ops[0]}, f_.type(result));
        return true;
      case Op::fptosi: case Op::fptoui: {
        if (!in) return false;
        const bool s = nd.op == Op::fptosi;
        const T to = f_.type(result);
        const Runtime fn = to == T::i32 ? (s ? Runtime::f128_to_s32 : Runtime::f128_to_u32)
                         : to == T::i64 ? (s ? Runtime::f128_to_s64 : Runtime::f128_to_u64)
                                        : (s ? Runtime::f128_to_s128 : Runtime::f128_to_u128);
        one(fn, {ops[0]}, to);
        return true;
      }
      case Op::sitofp: case Op::uitofp: {
        if (!out) return false;
        const bool s = nd.op == Op::sitofp;
        const T from = f_.type(ops[0]);
        const Runtime fn = from == T::i32 ? (s ? Runtime::s32_to_f128 : Runtime::u32_to_f128)
                         : from == T::i64 ? (s ? Runtime::s64_to_f128 : Runtime::u64_to_f128)
                                          : (s ? Runtime::s128_to_f128 : Runtime::u128_to_f128);
        one(fn, {ops[0]}, T::f128);
        return true;
      }
      case Op::fneg: case Op::fabs: {
        if (!out) return false;
        // The sign is the high word's top bit.
        const Halves v = halves(ops[0]);
        const ValueId sign = constant(std::numeric_limits<std::int64_t>::min());
        const ValueId top = nd.op == Op::fneg ? i64(Op::xor_, v[1], sign) : i64(Op::and_, v[1], constant(~sign_bit));
        set(result, Halves{v[0], top});
        return true;
      }
      case Op::select: {
        if (!out) return false;
        const ValueId if_ = whole(ops[0]);
        if (target_.split_f128) {
          const Halves a = halves(ops[1]), c = halves(ops[2]);
          set(result, Halves{select(if_, a[0], c[0]), select(if_, a[1], c[1])});
        } else {
          const ValueId a = whole(ops[1]), c = whole(ops[2]);
          const ValueId low = select(if_, emit(Op::trunc, T::i64, {a}), emit(Op::trunc, T::i64, {c}));
          const ValueId high = select(if_, emit(Op::high, T::i64, {a}), emit(Op::high, T::i64, {c}));
          set(result, emit(Op::pair, T::f128, {low, high}));
        }
        return true;
      }
      default: return false;
    }
  }
  static constexpr std::int64_t sign_bit = std::numeric_limits<std::int64_t>::min();

  // The node as it is, its operands mapped.
  void keep(NodeId n) {
    const l2::Node& nd = f_.node(n);
    std::vector<T> results;
    for (std::uint32_t r = 0; r < nd.nres; ++r) results.push_back(f_.type(f_.result(n, r)));
    std::vector<ValueId> operands;
    for (ValueId v : f_.operands_of(n)) operands.push_back(whole(v));
    terminator_or_node(n, results, operands);
  }
  void terminator_or_node(NodeId n, std::span<const T> results, std::span<const ValueId> operands) {
    const l2::Node& nd = f_.node(n);
    std::vector<l2::Builder::SuccArgs> succs;
    for (const Succ& s : f_.succs_of(n)) {
      auto& to = succs.emplace_back(s.target);
      for (ValueId v : f_.args_of(s)) append(to.args, v);
    }
    NodeId m = b_.emit(nd.op, results, operands, f_.imms_of(n), nd.flags, succs, origin());
    for (std::uint32_t r = 0; r < nd.nres; ++r) set(f_.result(n, r), b_.peek().result(m, r));
  }

  bool ensure_state() {
    if (raw(state_) != none) return true;
    // The operation comes before the block's first effect: its state is that effect's operand.
    const std::uint32_t block = f_.node(at_).block;
    for (NodeId n : f_.nodes_of(BlockId(block))) {
      for (ValueId v : f_.operands_of(n))
        if (raw(state_) == none && f_.type(v) == T::state) state_ = v;
      for (const Succ& s : f_.succs_of(n))
        for (ValueId v : f_.args_of(s))
          if (raw(state_) == none && f_.type(v) == T::state) state_ = v;
      if (raw(state_) != none) return true;
    }
    fail("a runtime call in a block without a state");
    return false;
  }

  // A runtime call where the operation stands: after the block's latest state, which later uses
  // of that state then follow.
  std::vector<ValueId> call(Runtime fn, std::span<const ValueId> args, std::span<const T> results) {
    if (!ensure_state()) return {};
    std::vector<ValueId> operands{whole(state_)};
    operands.append_range(args);
    std::vector<T> types{T::state};
    types.append_range(results);
    const std::uint64_t imms[] = {raw(resolve_(resolve_ctx_, fn)), 0, 0, 0};
    NodeId m = b_.emit(Op::call, types, operands, imms, 0, {}, origin());
    // A state another block defined is this one's again after it: the block need not dominate
    // its other uses.
    if (defining_block(state_) != f_.node(at_).block) replaced_.push_back({state_, whole(state_)});
    set(state_, b_.peek().result(m));
    std::vector<ValueId> out;
    for (std::uint32_t r = 0; r < results.size(); ++r) out.push_back(b_.peek().result(m, 1 + r));
    return out;
  }

  // A runtime call returning a 128-bit value (`i128` or `f128`): either directly in two `i64`
  // words or indirectly via a prepended 16-byte sret slot (`indirect = 1`, void return).
  std::optional<Halves> call_128_result(Runtime fn, std::span<const ValueId> args) {
    if (!target_.indirect_128_returns) {
      const T words[] = {T::i64, T::i64};
      auto r = call(fn, args, words);
      if (r.empty()) return std::nullopt;
      return Halves{r[0], r[1]};
    }
    if (!ensure_state()) return std::nullopt;
    const ValueId sret = emit(Op::alloca, T::ptr, {}, {16, 16, 0xc0000000u + sret_slots_++});
    std::vector<ValueId> operands{whole(state_), sret};
    operands.append_range(args);
    const T types[] = {T::state};
    const std::uint64_t imms[] = {raw(resolve_(resolve_ctx_, fn)), 0, 0, 1};
    const NodeId m = b_.emit(Op::call, types, operands, imms, 0, {}, origin());
    if (defining_block(state_) != f_.node(at_).block) replaced_.push_back({state_, whole(state_)});
    set(state_, b_.peek().result(m));
    const ValueId after = whole(state_);
    const ValueId lo = emit(Op::load, T::i64, {after, sret}, {0});
    const ValueId hi = emit(Op::load, T::i64, {after, upper(sret)}, {0});
    return Halves{lo, hi};
  }

  std::uint32_t defining_block(ValueId v) const {
    const l2::Value& d = f_.value(v);
    return d.param ? d.def : f_.node(NodeId(d.def)).block;
  }

  // Division and remainder: two 128-bit operands.
  void divide(NodeId n, Runtime fn) {
    Halves a = halves(f_.operands_of(n)[0]), c = halves(f_.operands_of(n)[1]);
    const ValueId args[] = {a[0], a[1], c[0], c[1]};
    if (auto h = call_128_result(fn, args)) set(f_.result(n), *h);
  }

  void expand(NodeId n) {
    const l2::Node& nd = f_.node(n);
    const auto ops = f_.operands_of(n);
    const auto imms = f_.imms_of(n);
    const ValueId result = nd.nres ? f_.result(n) : ValueId(none);
    auto two = [&] { return std::pair(halves(ops[0]), halves(ops[1])); };
    switch (nd.op) {
      case Op::const_: {
        const auto low = std::int64_t(imms[0]);
        return set(result, Halves{constant(low), constant(low < 0 ? -1 : 0)});
      }
      case Op::pair: return set(result, Halves{whole(ops[0]), whole(ops[1])});
      case Op::high: return set(result, halves(ops[0])[1]);
      case Op::add: {
        auto [a, c] = two();
        ValueId low = i64(Op::add, a[0], c[0]);
        ValueId carry = emit(Op::zext, T::i64, {icmp(Pred::ult, low, a[0])});
        return set(result, Halves{low, i64(Op::add, i64(Op::add, a[1], c[1]), carry)});
      }
      case Op::sub: {
        auto [a, c] = two();
        return set(result, subtract(a, c));
      }
      case Op::neg: {
        ValueId zero = constant(0);
        return set(result, subtract({zero, zero}, halves(ops[0])));
      }
      case Op::mul: {
        auto [a, c] = two();
        // Each node has its own statement, here and below: arguments evaluate in no fixed order.
        ValueId low = i64(Op::mul, a[0], c[0]);
        ValueId carry = i64(Op::umulh, a[0], c[0]);
        ValueId cross = i64(Op::mul, a[0], c[1]);
        ValueId cross2 = i64(Op::mul, a[1], c[0]);
        ValueId high = i64(Op::add, cross, cross2);
        return set(result, Halves{low, i64(Op::add, carry, high)});
      }
      case Op::and_: case Op::or_: case Op::xor_: {
        auto [a, c] = two();
        return set(result, Halves{i64(nd.op, a[0], c[0]), i64(nd.op, a[1], c[1])});
      }
      case Op::shl: case Op::lshr: case Op::ashr: return set(result, shift(nd.op, halves(ops[0]), ops[1]));
      case Op::icmp: {
        auto [a, c] = two();
        return set(result, compare(Pred(imms[0]), a, c));
      }
      case Op::select: {
        Halves a = halves(ops[1]), c = halves(ops[2]);
        ValueId if_ = whole(ops[0]);
        return set(result, Halves{select(if_, a[0], c[0]), select(if_, a[1], c[1])});
      }
      case Op::zext: {
        ValueId low = whole(ops[0]);
        if (f_.type(ops[0]) != T::i64) low = emit(Op::zext, T::i64, {low});
        return set(result, Halves{low, constant(0)});
      }
      case Op::sext: {
        ValueId low = whole(ops[0]);
        if (f_.type(ops[0]) != T::i64) low = emit(Op::sext, T::i64, {low});
        return set(result, Halves{low, i64(Op::ashr, low, constant(63))});
      }
      case Op::trunc: {
        ValueId low = halves(ops[0])[0];
        return set(result, f_.type(result) == T::i64 ? low : emit(Op::trunc, f_.type(result), {low}));
      }
      case Op::sdiv: return divide(n, Runtime::sdiv);
      case Op::udiv: return divide(n, Runtime::udiv);
      case Op::srem: return divide(n, Runtime::srem);
      case Op::urem: return divide(n, Runtime::urem);
      case Op::fptosi: case Op::fptoui: {
        const bool s = nd.op == Op::fptosi;
        const T from = f_.type(ops[0]);
        const ValueId args[] = {whole(ops[0])};
        const Runtime fn = from == T::f32   ? (s ? Runtime::f32_to_s128 : Runtime::f32_to_u128)
                         : from == T::f80   ? (s ? Runtime::f80_to_s128 : Runtime::f80_to_u128)
                                            : (s ? Runtime::f64_to_s128 : Runtime::f64_to_u128);
        if (auto h = call_128_result(fn, args)) set(result, *h);
        return;
      }
      case Op::sitofp: case Op::uitofp: {
        const bool s = nd.op == Op::sitofp;
        const T to = f_.type(result);
        Halves a = halves(ops[0]);
        const T types[] = {to};
        auto r = call(to == T::f32   ? (s ? Runtime::s128_to_f32 : Runtime::u128_to_f32)
                      : to == T::f80 ? (s ? Runtime::s128_to_f80 : Runtime::u128_to_f80)
                                     : (s ? Runtime::s128_to_f64 : Runtime::u128_to_f64),
                      a, types);
        if (!r.empty()) set(result, r[0]);
        return;
      }
      case Op::load: {
        ValueId p = whole(ops[1]), state = whole(ops[0]);
        ValueId low = emit(Op::load, T::i64, {state, p}, {imms[0]}, nd.flags);
        return set(result, Halves{low, emit(Op::load, T::i64, {state, upper(p)}, {imms[0]}, nd.flags)});
      }
      case Op::store: {
        ValueId p = whole(ops[1]);
        Halves v = halves(ops[2]);
        ValueId state = emit(Op::store, T::state, {whole(ops[0]), p, v[0]}, {imms[0]}, nd.flags);
        return set(result, emit(Op::store, T::state, {state, upper(p), v[1]}, {imms[0]}, nd.flags));
      }
      case Op::br: case Op::cond_br: case Op::unwind_br: {
        std::vector<ValueId> operands;
        for (ValueId v : ops) operands.push_back(whole(v));
        return terminator_or_node(n, {}, operands);
      }
      default: return fail(std::format("an i128 `{}`", l2::info(nd.op).name));
    }
  }

  ValueId upper(ValueId p) {
    return emit(Op::ptradd, T::ptr, {p, emit(Op::const_, l2::ptr_int(f_), {}, {8})});
  }

  Halves subtract(Halves a, Halves c) {
    ValueId borrow = emit(Op::zext, T::i64, {icmp(Pred::ult, a[0], c[0])});
    return {i64(Op::sub, a[0], c[0]), i64(Op::sub, i64(Op::sub, a[1], c[1]), borrow)};
  }

  ValueId compare(Pred p, Halves a, Halves c) {
    if (p == Pred::eq || p == Pred::ne) {
      ValueId x = i64(Op::xor_, a[0], c[0]);
      ValueId y = i64(Op::xor_, a[1], c[1]);
      ValueId differ = i64(Op::or_, x, y);
      return icmp(p, differ, constant(0));
    }
    Pred low = p;  // the low halves are unsigned
    switch (p) {
      case Pred::slt: low = Pred::ult; break;
      case Pred::sle: low = Pred::ule; break;
      case Pred::sgt: low = Pred::ugt; break;
      case Pred::sge: low = Pred::uge; break;
      default: break;
    }
    ValueId equal = icmp(Pred::eq, a[1], c[1]);
    ValueId by_low = icmp(low, a[0], c[0]);
    ValueId by_high = icmp(p, a[1], c[1]);
    return emit(Op::select, T::i1, {equal, by_low, by_high});
  }

  // A shift by `amount`, below 128 (more is poison). The bits that cross the halves are moved by
  // 1 and then by 63 less the amount's low six bits, so that a zero amount moves none.
  Halves shift(Op op, Halves v, ValueId amount) {
    const bool left = op == Op::shl;
    const ValueId near = left ? v[0] : v[1], far = left ? v[1] : v[0];  // bits move from `near` into `far`
    auto result = [&](ValueId n, ValueId f) { return left ? Halves{n, f} : Halves{f, n}; };
    const Op back = left ? Op::lshr : Op::shl;
    const Op into = left ? Op::shl : Op::lshr;
    // What fills the vacated half.
    auto fill = [&] { return op == Op::ashr ? i64(Op::ashr, near, constant(63)) : constant(0); };
    if (auto k = map_[raw(amount)].constant; k && *k >= 0 && *k < 128) {
      if (*k == 0) return v;
      if (*k == 64) return result(fill(), near);
      if (*k > 64) {
        ValueId vacated = fill();
        return result(vacated, i64(op, near, constant(*k - 64)));
      }
      ValueId moved = i64(op, near, constant(*k));
      ValueId kept = i64(into, far, constant(*k));
      ValueId across = i64(back, near, constant(64 - *k));
      return result(moved, i64(Op::or_, kept, across));
    }
    const ValueId low = halves(amount)[0];
    const ValueId k = i64(Op::and_, low, constant(63));
    const ValueId by_one = i64(back, near, constant(1));
    const ValueId rest = i64(Op::xor_, k, constant(63));
    const ValueId across = i64(back, by_one, rest);
    const ValueId moved = i64(op, near, k);
    const ValueId kept = i64(into, far, k);
    const ValueId joined = i64(Op::or_, kept, across);
    const ValueId bit = i64(Op::and_, low, constant(64));
    const ValueId big = icmp(Pred::ne, bit, constant(0));
    const ValueId vacated = fill();
    const ValueId n = select(big, vacated, moved);
    return result(n, select(big, moved, joined));
  }
};

}  // namespace

std::expected<l2::Function, LegalizeError> legalize_impl(l2::Function f, const Int128Support& target,
                                                         EntityId (*resolve)(const void*, Runtime), const void* ctx) {
  if (!std::ranges::contains(f.values, T::i128, &l2::Value::type) &&
      !std::ranges::contains(f.values, T::f128, &l2::Value::type) &&
      !std::ranges::contains(f.results, T::i128) &&
      !std::ranges::contains(f.results, T::f128))
    return f;
  return Legalize(f, target, resolve, ctx).run();
}

}  // namespace ycxx::ir
