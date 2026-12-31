// The interpreter's evaluator: one handler per L1 op, named after it, gathered into the dispatch
// table by `ir::eval_table` (ycxx.ir:ops) with `complete`, so a new op does not compile until it
// has a handler here. An op the α slice does not evaluate yet fails with `Reason::unsupported`.
module ycxx.interp;

import std;
import ycxx.ast;
import ycxx.fp;
import ycxx.ir;

namespace ycxx::interp {

using ir::Op;
using M = Machine;
using N = NodeId;

bool Machine::is_initialized_global_row_start(const Value& p) {
  if (p.kind != VKind::object || p.past || p.bits == 0) return false;
  const auto& element = paths_[u32(p.bits)];
  if (element.step != PathStep{ir::Step::elem, 0} || element.parent == 0) return false;
  const auto& row = paths_[element.parent];
  if (row.step.step != ir::Step::elem || row.parent != 0) return false;

  const auto& object = objects_[p.ref];
  if (object.origin != Origin::global || !object.usable) return false;
  const auto global = global_info_.find(std::to_underlying(object.entity));
  if (global == global_info_.end() || !global->second || !global->second->value) return false;
  const Shape array_type = shape(object.type);
  if (array_type.kind != Kind::array || row.step.index >= array_type.bound) return false;
  const Shape row_type = shape(array_type.inner);
  if (row_type.kind != Kind::array || row_type.bound == 0) return false;
  using enum ast::Builtin;
  const auto type = ast::builtin_of(*in_, row_type.inner);
  return type && (*type == char_ || *type == signed_char || *type == unsigned_char || *type == char8_t_);
}

// BOOTSTRAP: modules: GCC 16.2 cannot read the machine partition built against stock
// libstdc++ if this definition is in the interface.
// C's memcmp: both objects must hold the n bytes, which C's memcmp may read in any order. The
// result is the sign of the first difference.
Machine::Flow Machine::compare_bytes(const Value& a, const Value& b, u64 n, bool distinct_row_operands, Value& out) {
  out = Value::integer(0);
  const bool read_full_range = config_.compatibility == ast::Compatibility::gcc;
  // GCC checks the row bounds in a direct comparison of a written array decay with a loaded
  // pointer, even when resolving the pointers produces the same path. Identical operands still fold.
  if (n == 0 || (read_full_range && (a.kind == VKind::object || a.kind == VKind::null) && a == b &&
                 !(distinct_row_operands && is_initialized_global_row_start(a))))
    return Flow::next;
  Bytes left, right;
  if (Flow f = bytes_at(a, left, read_full_range); f != Flow::next) return f;
  if (Flow f = bytes_at(b, right, read_full_range); f != Flow::next) return f;
  if (read_full_range && a.ref == b.ref) {
    // A scalar array and its first element have the same GCC fold as two equal pointers.
    const auto array_and_first = [](const Bytes& array, const Bytes& first) {
      return array.strides.size() == 1 && first.strides.empty() && array.base == first.base &&
             first.index == 0 && first.start == 0;
    };
    if (array_and_first(left, right) || array_and_first(right, left)) return Flow::next;

    // A row's one-past position and the following row's first element compare through
    // the latter's readable range. A preceding element reached by going back from a row
    // start retains its out-of-bounds path and cannot use this rule.
    const auto next_row = [&](const Bytes& end, const Bytes& first) {
      if (end.single || first.single || !end.strides.empty() || !first.strides.empty() ||
          end.index != end.bound || first.index != 0 || first.start != 0 || !similar(end.type, first.type))
        return false;
      const u32 last = u32(end.base.bits), next = u32(first.base.bits);
      if (last == 0 || next == 0) return false;
      const auto& l = paths_[last];
      const auto& r = paths_[next];
      return l.parent == r.parent && l.step.step == ir::Step::elem && r.step.step == ir::Step::elem &&
             u64(l.step.index) + 1 == r.step.index;
    };
    if (next_row(left, right)) left = right;
    else if (next_row(right, left)) right = left;
  }
  if (config_.compatibility != ast::Compatibility::clang &&
      (n > left.remaining() || n > right.remaining()))
    return fail(Reason::past_end_access);
  for (u64 i = 0; i < n; ++i) {
    u8 x = 0, y = 0;
    if (Flow f = read_byte(left, i, x); f != Flow::next) return f;
    if (Flow f = read_byte(right, i, y); f != Flow::next) return f;
    if (out.bits == 0 && x != y) {
      out = Value::integer(x < y ? u64(-1) : 1);
      if (!read_full_range) return Flow::next;
    }
  }
  return Flow::next;
}

struct Ops {
  using Flow = M::Flow;
  using Frame = M::Frame;
  using Handler = Flow(M&, Frame&, N);

  // ---------------------------------------------------------------- helpers

  static std::span<const u64> imms(Frame& f, N n) { return f.fn->imms_of(n); }
  static QualType imm_type(Frame& f, N n, u32 i = 0) { return QualType(u32(imms(f, n)[i])); }
  // The access path immediate starting at word `at`: its steps.
  static std::span<const u64> imm_path(Frame& f, N n, u32 at) {
    auto w = imms(f, n);
    return w.subspan(at + 1, w[at]);
  }
  static bool has(Frame& f, N n, ir::Flag fl) { return f.fn->node(n).flags & ir::bit(fl); }
  static bool constant(M& m) { return m.config_.mode == Mode::constant; }

  // ---------------------------------------------------------------- constants and addresses

  static Flow const_(M& m, Frame& f, N n) {
    Value v;
    if (Flow fl = m.constant(ConstId(u32(imms(f, n)[0])), m.result_type(f, n), v); fl != Flow::next) return fl;
    return m.set(f, n, v);
  }

  static Flow global(M& m, Frame& f, N n) {
    u32 o = 0;
    if (Flow fl = m.global_object(EntityId(u32(imms(f, n)[0])), o); fl != Flow::next) return fl;
    return m.set(f, n, Value{VKind::object, false, o, 0});
  }

  static Flow func_addr(M& m, Frame& f, N n) { return m.set(f, n, Value::function(EntityId(u32(imms(f, n)[0])))); }
  static Flow vtable_addr(M& m, Frame&, N n) { return m.unsupported(n); }

  // ---------------------------------------------------------------- integers

  static Flow add(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow sub(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow mul(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow sadd_overflow(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow smul_overflow(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow neg(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow and_(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow or_(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow xor_(M& m, Frame& f, N n) { return m.arith(f, n); }
  static Flow sdiv(M& m, Frame& f, N n) { return m.divide(f, n); }
  static Flow udiv(M& m, Frame& f, N n) { return m.divide(f, n); }
  static Flow srem(M& m, Frame& f, N n) { return m.divide(f, n); }
  static Flow urem(M& m, Frame& f, N n) { return m.divide(f, n); }
  static Flow shl(M& m, Frame& f, N n) { return m.shift(f, n); }
  static Flow lshr(M& m, Frame& f, N n) { return m.shift(f, n); }
  static Flow ashr(M& m, Frame& f, N n) { return m.shift(f, n); }

  static Flow count_zeros(M& m, Frame& f, N n, bool leading) {
    const Value arg = m.operand(f, n, 0);
    if (arg.kind != VKind::integer) return m.fail(Reason::ill_formed);
    const ast::Bits128 bits{arg.bits, arg.hi};
    const bool zero = ast::wide::is_zero(bits);
    if (zero && (!constant(m) || m.config_.compatibility != ast::Compatibility::gcc ||
                 !has(f, n, ir::Flag::count_zero_gcc)))
      return m.fail(leading ? Reason::clz_zero : Reason::ctz_zero);
    if (!leading && !zero) return m.set(f, n, Value::integer(ast::wide::countr_zero(bits)));

    const M::Shape* type;
    if (Flow fl = m.int_shape(f, m.type_of(f, f.fn->operands_of(n)[0]), type); fl != Flow::next) return fl;
    return m.set(f, n, Value::integer(type->width - ast::wide::bit_width(bits)));
  }
  static Flow ctz(M& m, Frame& f, N n) { return count_zeros(m, f, n, false); }
  static Flow clz(M& m, Frame& f, N n) { return count_zeros(m, f, n, true); }

  static Flow icmp(M& m, Frame& f, N n) {
    Value a = m.operand(f, n, 0), b = m.operand(f, n, 1);
    if (a.kind != VKind::integer || b.kind != VKind::integer) return m.fail(Reason::ill_formed);
    if (const M::Shape& s = m.shape(m.type_of(f, f.fn->operands_of(n)[0])); s.kind == M::Kind::integer && s.width == 128)
      return icmp128(m, f, n, M::wide_of(a, s), M::wide_of(b, s));
    i64 sa = i64(a.bits), sb = i64(b.bits);
    u64 ua = a.bits, ub = b.bits;
    bool r;
    switch (ir::Pred(imms(f, n)[0])) {
      using enum ir::Pred;
    case eq: r = ua == ub; break;
    case ne: r = ua != ub; break;
    case slt: r = sa < sb; break;
    case sle: r = sa <= sb; break;
    case sgt: r = sa > sb; break;
    case sge: r = sa >= sb; break;
    case ult: r = ua < ub; break;
    case ule: r = ua <= ub; break;
    case ugt: r = ua > ub; break;
    case uge: r = ua >= ub; break;
    default: return m.fail(Reason::ill_formed);
    }
    return m.set(f, n, Value::integer(r));
  }

  static Flow icmp128(M& m, Frame& f, N n, ast::Bits128 a, ast::Bits128 b) {
    using ast::wide::slt, ast::wide::ult;
    bool r;
    switch (ir::Pred(imms(f, n)[0])) {
    case ir::Pred::eq: r = a == b; break;
    case ir::Pred::ne: r = a != b; break;
    case ir::Pred::slt: r = slt(a, b); break;
    case ir::Pred::sle: r = !slt(b, a); break;
    case ir::Pred::sgt: r = slt(b, a); break;
    case ir::Pred::sge: r = !slt(a, b); break;
    case ir::Pred::ult: r = ult(a, b); break;
    case ir::Pred::ule: r = !ult(b, a); break;
    case ir::Pred::ugt: r = ult(b, a); break;
    case ir::Pred::uge: r = !ult(a, b); break;
    default: return m.fail(Reason::ill_formed);
    }
    return m.set(f, n, Value::integer(r));
  }

  static Flow select(M& m, Frame& f, N n) {
    Value c = m.operand(f, n, 0);
    if (c.kind != VKind::integer) return m.fail(Reason::ill_formed);
    return m.set(f, n, m.operand(f, n, c.bits ? 1 : 2));
  }

  // ---------------------------------------------------------------- floating point

  static Flow fadd(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fsub(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fmul(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fdiv(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fneg(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fabs(M& m, Frame& f, N n) { return m.float_arith(f, n); }
  static Flow fcmp(M& m, Frame& f, N n) { return m.float_compare(f, n); }

  // ---------------------------------------------------------------- conversions

  // [conv.integral], [conv.prom]: the value modulo 2^N of the result type.
  static Flow iconv(M& m, Frame& f, N n) {
    Value a = m.operand(f, n, 0);
    const M::Shape* s;
    if (Flow fl = m.int_shape(f, m.result_type(f, n), s); fl != Flow::next) return fl;
    if (a.kind != VKind::integer) return m.fail(Reason::ill_formed);
    // A source the machine has no integer shape for is read as its low 64 bits.
    const M::Shape& from = m.shape(m.type_of(f, f.fn->operands_of(n)[0]));
    ast::Bits128 x = from.kind == M::Kind::integer ? M::wide_of(a, from) : ast::Bits128{a.bits, 0};
    // [expr.static.cast]/8 checks the original value when there is no fixed underlying type.
    if (s->enum_range && constant(m)) {
      if (from.kind != M::Kind::integer) return m.fail(Reason::ill_formed);
      auto [minimum, maximum] = *s->enum_range;
      const bool negative = from.is_signed && ast::is_negative(x);
      const bool outside = negative ? ast::wide::slt(x, minimum) : ast::wide::ult(maximum, x);
      if (outside) return m.fail(Reason::enum_range);
    }
    // To bool it is the boolean conversion ([conv.integral]/1 defers to [conv.bool]).
    if (s->integer_type == ast::Builtin::bool_) return m.set(f, n, Value::integer(!ast::wide::is_zero(x)));
    return m.set(f, n, M::of_wide(x, *s));
  }
  static Flow fconv(M& m, Frame& f, N n) { return m.float_convert(f, n); }
  static Flow f2i(M& m, Frame& f, N n) { return m.float_convert(f, n); }
  static Flow i2f(M& m, Frame& f, N n) { return m.float_convert(f, n); }
  // The bits of a floating value as the integer of its width, or the reverse: what
  // `__builtin_bit_cast` of scalars and the GNU classification builtins read. A NaN keeps its
  // payload and its quiet bit ([bit.cast]/2). An x87 or binary128 value is a 128-bit integer.
  static Flow bit_cast(M& m, Frame& f, N n) {
    const Value a = m.operand(f, n, 0);
    const M::Shape& from = m.shape(m.type_of(f, f.fn->operands_of(n)[0]));
    const M::Shape& to = m.shape(m.result_type(f, n));
    // An x87 value's 16 bytes are its significand, then its sign and exponent, then 6 zero bytes;
    // binary128's are its encoding.
    const auto encoding = [](const M::Shape& s) { return s.width == 128 ? ~u64{0} : (u64{1} << (s.width - 64)) - 1; };
    if (from.kind == M::Kind::floating && from.width > 64 && to.kind == M::Kind::integer && to.width == 128 &&
        a.kind == VKind::floating)
      return m.set(f, n, M::of_wide({a.bits, a.hi & encoding(from)}, to));
    if (from.kind == M::Kind::integer && from.width == 128 && to.kind == M::Kind::floating && to.width > 64 &&
        a.kind == VKind::integer)
      return m.set(f, n, Value::floating(a.bits, a.hi & encoding(to)));
    if (from.width != to.width || (from.width != 32 && from.width != 64)) return m.unsupported(n);
    const u64 mask = from.width == 32 ? 0xffff'ffffu : ~u64{0};
    if (a.kind == VKind::floating && to.kind == M::Kind::integer) return m.set(f, n, M::of_wide({a.bits & mask, 0}, to));
    if (a.kind == VKind::integer && to.kind == M::Kind::floating) return m.set(f, n, Value::floating(a.bits & mask));
    return m.unsupported(n);
  }

  // [conv.bool]: zero and the null pointer are false; a floating zero of either sign is, and a NaN
  // is not. A pointer to an object or a function is never null.
  static Flow tobool(M& m, Frame& f, N n) {
    Value a = m.operand(f, n, 0);
    switch (a.kind) {
    case VKind::integer: return m.set(f, n, Value::integer((a.bits | a.hi) != 0));
    case VKind::floating: {
      const fp::Format format = ast::fp_format(m.shape(m.type_of(f, f.fn->operands_of(n)[0])).format);
      return m.set(f, n, Value::integer(fp::classify(format, {a.bits, a.hi}) != fp::Class::zero));
    }
    case VKind::null: return m.set(f, n, Value::integer(0));
    case VKind::object:
    case VKind::function: return m.set(f, n, Value::integer(1));
    case VKind::none: break;
    }
    return m.fail(Reason::ill_formed);
  }

  // ---------------------------------------------------------------- pointers

  // [expr.add]/4: the result must point into the array, or one past its end; null plus zero is
  // null.
  static Flow ptr_add(M& m, Frame& f, N n) {
    Value p = m.operand(f, n, 0), i = m.operand(f, n, 1);
    const M::Shape* is;
    if (Flow fl = m.int_shape(f, m.type_of(f, f.fn->operands_of(n)[1]), is); fl != Flow::next) return fl;
    if (i.kind != VKind::integer) return m.fail(Reason::ill_formed);
    ast::Bits128 x = M::wide_of(i, *is);
    bool negative = is->is_signed && ast::is_negative(x);
    // The offset is within an array only if it fits 64 bits.
    if (negative ? x.hi != ~u64{0} || i64(x.lo) >= 0 : x.hi != 0 || x.lo > u64(std::numeric_limits<i64>::max()))
      return m.fail(Reason::pointer_bounds);
    i64 by = i64(x.lo);
    if (p.kind == VKind::null) {
      if (by != 0) return m.fail(Reason::pointer_bounds);
      return m.set(f, n, p);
    }
    u32 base = 0;
    i64 index = 0;
    u64 bound = 0;
    bool single = false;
    if (Flow fl = m.pointer_index(p, imm_type(f, n), base, index, bound, single); fl != Flow::next) return fl;
    using ast::bits_of;
    const auto at = M::signed_offset(ast::wide::add(bits_of(index), bits_of(by)));
    if (!at || !std::in_range<i64>(bound)) return m.fail(Reason::pointer_bounds);
    const i64 limit = i64(bound);
    if (p.gcc_nested_end && *at < limit) return m.fail(Reason::pointer_bounds);
    const bool displaced = *at < 0 || *at > limit;
    if (displaced && (!constant(m) || m.config_.compatibility != ast::Compatibility::gcc))
      return m.fail(Reason::pointer_bounds);
    // In GCC mode an out-of-bounds address retains its array. Access still requires a
    // valid element, so store the displacement separately from the path to that array.
    const i64 anchor = single && displaced ? 0 : std::clamp(*at, i64{0}, limit);
    Value r{VKind::object, false, p.ref, 0};
    r.gcc_nested_end = p.gcc_nested_end;
    if (single) {
      r.bits = base;
      r.past = anchor == 1;
    } else {
      r.bits = m.child(base, {ir::Step::elem, u32(anchor)});
    }
    if (displaced) {
      const u64 size = m.storage_extent(imm_type(f, n), m.objects_[p.ref].array_record).bytes;
      if (size == 0 || !std::in_range<i64>(size)) return m.fail(Reason::pointer_bounds);
      const auto relative = ast::wide::mul(bits_of(*at - anchor), bits_of(size));
      const auto delta = M::signed_offset(relative);
      if (!delta || !M::signed_offset(ast::wide::add(bits_of(m.offset_of(r)), relative)))
        return m.fail(Reason::pointer_bounds);
      r.hi = u64(*delta);
    }
    return m.set(f, n, r);
  }

  // [expr.add]/5: both pointers into the same array (or one past it); null minus null is zero.
  static Flow ptr_diff(M& m, Frame& f, N n) {
    Value a = m.operand(f, n, 0), b = m.operand(f, n, 1);
    const M::Shape* s;
    if (Flow fl = m.int_shape(f, m.result_type(f, n), s); fl != Flow::next) return fl;
    if (a.kind == VKind::null && b.kind == VKind::null) return m.set(f, n, Value::integer(0));
    if (a.kind != VKind::object || b.kind != VKind::object || a.ref != b.ref) return m.fail(Reason::pointer_difference);
    u32 ba = 0, bb = 0;
    i64 ia = 0, ib = 0;
    u64 na = 0, nb = 0;
    bool sa = false, sb = false;
    if (Flow fl = m.pointer_index(a, imm_type(f, n), ba, ia, na, sa); fl != Flow::next) return fl;
    if (Flow fl = m.pointer_index(b, imm_type(f, n), bb, ib, nb, sb); fl != Flow::next) return fl;
    if (ba != bb || sa != sb) return m.fail(Reason::pointer_difference);
    const auto d = M::signed_offset(ast::wide::sub(ast::bits_of(ia), ast::bits_of(ib)));
    if (!d || !M::fits(*d, s->width)) return m.fail(Reason::signed_overflow);
    return m.set(f, n, Value::integer(u64(*d)));
  }

  static Flow ptr_cmp(M& m, Frame& f, N n) {
    return m.compare_pointers(f, n, ir::Pred(imms(f, n)[0]), m.operand(f, n, 0), m.operand(f, n, 1));
  }

  // A pointer to a subobject: the path is appended. Forming it needs a pointer to an object
  // (not null, not past its end); the object need not be within its lifetime.
  static Flow ptr_member(M& m, Frame& f, N n) {
    Value p = m.operand(f, n, 0);
    if (p.kind == VKind::null) return m.fail(Reason::null_access);
    if (p.kind != VKind::object) return m.fail(Reason::ill_formed);
    if (p.past) return m.fail(Reason::past_end_access);
    auto path = imm_path(f, n, 1);
    bool past = false;
    // [basic.life] Taking the address of an inactive variant does
    // not read it. Descending into its members requires a live object.
    M::InactiveVariant inactive;
    const auto place = m.resolve(p, path, past, &inactive);
    if (inactive.field && !inactive.terminal) return m.fail(Reason::inactive_union_member);
    if (!place && (!inactive.field || inactive.field->bit_width)) return m.fail(Reason::pointer_bounds);
    const auto type = place ? place->type : inactive.field->type;
    if (!m.similar(type, imm_type(f, n))) return m.fail(Reason::access_type);
    return m.set(f, n, Value{VKind::object, false, p.ref, m.extend(u32(p.bits), path)});
  }

  static Flow ptr_derived(M& m, Frame&, N n) { return m.unsupported(n); }

  // static_cast between pointers through `void*` ([expr.static.cast]/14): in constant evaluation
  // [expr.const] requires a pointer to a similar object or a null pointer. The compiler
  // modes also accept one-past array pointers and Clang accepts a one-past singleton.
  static Flow ptr_cast(M& m, Frame& f, N n) {
    Value p = m.operand(f, n, 0);
    if (p.kind == VKind::object && constant(m)) {
      const M::Shape& rs = m.shape(m.result_type(f, n));
      QualType to = rs.inner;
      if (!rs.is_nullptr && !ast::is_void(*m.in_, to)) {
        bool past = false;
        Value whole = p;
        whole.past = false;
        auto pl = m.resolve(whole, {}, past);
        if (!pl || !m.similar(pl->type, to)) return m.fail(Reason::void_cast_type);
        if (p.past || past) {
          QualType from = m.type_of(f, f.fn->operands_of(n)[0]);
          const auto mode = m.config_.compatibility;
          if (ast::is_void(*m.in_, m.shape(from).inner)) {
            if (mode == ast::Compatibility::spec || (mode == ast::Compatibility::gcc && p.past))
              return m.fail(Reason::void_cast_type);
            // GCC treats an address inside a nested array as a position in its complete
            // array, so the end of one row designates the start of the next row.
            const auto& object = m.objects_[p.ref];
            if (mode == ast::Compatibility::gcc && m.shape(object.type).kind == M::Kind::array) {
              const i64 offset = m.offset_of(p);
              if (offset >= 0 && u64(offset) < m.complete_size(object)) {
                if (Flow fl = m.address(p.ref, to, offset, p); fl != Flow::next) return fl;
              } else if (offset >= 0 && u64(offset) == m.complete_size(object) &&
                         p.bits != 0 && m.paths_[u32(p.bits)].parent != 0) {
                // The terminal position has no following row. Preserve the equal byte address
                // and row distance, but reject going back into the preceding row.
                p.gcc_nested_end = true;
              }
            }
          }
        }
      }
    }
    return m.set(f, n, p);
  }

  static Flow ptr_reinterpret(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::reinterpret) : m.unsupported(n); }
  static Flow ptr_to_int(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::reinterpret) : m.unsupported(n); }
  static Flow int_to_ptr(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::reinterpret) : m.unsupported(n); }

  // ---------------------------------------------------------------- memory and lifetime

  static Flow alloc(M& m, Frame& f, N n) {
    QualType t = imm_type(f, n);
    auto storage = ir::Storage(imms(f, n)[1]);
    auto init = ir::Init(imms(f, n)[2] & 0xffu);
    const bool dynamic = storage == ir::Storage::dynamic && constant(m);
    if (storage != ir::Storage::automatic && storage != ir::Storage::temporary && !dynamic) return m.unsupported(n);
    // Lay out the record independently of cv. The object below retains it for access checks.
    // On an array, the flag orders its flat elements' field initializations; on a record, its
    // scalar array fields'.
    const auto& shape = m.shape(t);
    if (dynamic && shape.kind != M::Kind::integer && shape.kind != M::Kind::floating && shape.kind != M::Kind::pointer)
      return m.unsupported(n);
    const bool ordered = has(f, n, ir::Flag::ordered_subobjects);
    const bool scalar_array_record = ordered && shape.kind != M::Kind::array;
    const QualType record_type = ast::without_cv(t);
    const auto* record = constant(m) ? (scalar_array_record ? m.local_scalar_array_storage(record_type)
                                                           : m.record_storage(record_type)) : nullptr;
    if (scalar_array_record && (storage != ir::Storage::automatic || !record)) return m.unsupported(n);
    const M::RecordStorage* array_record = nullptr;
    QualType leaf = t;
    while (m.shape(leaf).kind == M::Kind::array) leaf = m.shape(leaf).inner;
    if (constant(m) && shape.kind == M::Kind::array && m.in_->types.is<ast::TClass>(m.in_->canonical(leaf))) {
      // An array of records: each element's cells follow the record's layout.
      array_record = m.record_storage(ast::without_cv(leaf));
      if (!array_record || array_record->dynamic || array_record->primary_base ||
          (ordered && (storage != ir::Storage::automatic || !array_record->flat_array_element ||
                       m.shape(shape.inner).kind == M::Kind::array)))
        return m.unsupported(n);
    }
    const auto extent = m.storage_extent(t, array_record);
    const u64 leaves = record ? record->ncells : extent.cells;
    if (!m.can_allocate(leaves) || (leaves == 0 && !record && !array_record) || (array_record && extent.bytes == 0))
      return m.unsupported(n);
    u32 o = m.make_object(t, dynamic ? M::Origin::dynamic : M::Origin::automatic, record, array_record);
    M::Object& ob = m.objects_[o];
    ob.local_scalar_array_record = scalar_array_record;
    ob.ordered_record_array = ordered && array_record;
    if (init == ir::Init::zero) {
      m.fill_zero(ob);
    } else {
      M::Fill fill = init == ir::Init::erroneous ? M::Fill::erroneous : M::Fill::indeterminate;
      for (u32 c = ob.cell0; c < ob.cell0 + ob.ncells; ++c) m.cells_[c].fill = fill;
    }
    return m.set(f, n, Value{VKind::object, false, o, 0}, 1);
  }

  static Flow alloc_peer_root(M& m, Frame&, N n) { return m.unsupported(n); }

  static Flow dealloc(M& m, Frame& f, N n) {
    Value p = m.operand(f, n, 1);
    if (ir::Storage(imms(f, n)[0]) == ir::Storage::dynamic) {
      if (!constant(m)) return m.unsupported(n);
      if (p.kind != VKind::object || p.bits != 0 || p.past ||
          m.objects_[p.ref].origin != M::Origin::dynamic || !m.objects_[p.ref].storage)
        return m.fail(Reason::invalid_deallocation);
      const auto& pointer = m.shape(m.type_of(f, f.fn->operands_of(n)[1]));
      if (pointer.kind != M::Kind::pointer || !m.similar(pointer.inner, m.objects_[p.ref].type))
        return m.fail(Reason::access_type);
      m.objects_[p.ref].storage = false;
      return Flow::next;
    }
    if (p.kind != VKind::object || p.bits != 0 || p.past || !m.objects_[p.ref].storage ||
        m.objects_[p.ref].origin != M::Origin::automatic)
      return m.fail(Reason::ill_formed);
    m.objects_[p.ref].storage = false;
    return Flow::next;
  }

  // Beginning or ending the lifetime of an object from outside the evaluation is a modification
  // of it ([expr.const]).
  static Flow lifetime_change(M& m, const Value& p) {
    if (p.kind != VKind::object) return Flow::next;
    const M::Object& ob = m.objects_[p.ref];
    if (ob.read_only) return m.fail(Reason::modify_const);
    if (constant(m) && ob.outside) return m.fail(Reason::modify_outside);
    return Flow::next;
  }

  static Flow obj__begin(M& m, Frame& f, N n) {
    const Value p = m.operand(f, n, 1);
    M::Place pl;
    if (Flow fl = m.locate(p, {}, imm_type(f, n), M::Use::lifetime, false, pl); fl != Flow::next) return fl;
    if (Flow fl = lifetime_change(m, p); fl != Flow::next) return fl;
    auto& object = m.objects_[pl.obj];
    const bool unknown = has(f, n, ir::Flag::outside_unknown);
    if (object.orders_subobject_initialization()) {
      if (unknown || has(f, n, ir::Flag::outside_lifetime)) return m.unsupported(n);
      if (p.bits == 0) {
        // The local's final marker completes either all direct initializers or a bulk
        // zero/vacuous initialization with no element expressions.
        if (object.record_life != M::Life::before ||
            (object.initialized_subobjects != 0 && object.initialized_subobjects != object.ncells))
          return m.unsupported(n);
      } else {
        if (!m.pending_subobject(pl)) return m.unsupported(n);
        ++object.initialized_subobjects;
      }
    }
    if (unknown || has(f, n, ir::Flag::outside_lifetime)) {
      if (p.bits != 0 || object.origin != M::Origin::automatic || (unknown && !object.record))
        return m.fail(Reason::ill_formed);
      object.outside = true;
      object.usable = !unknown;
      object.unknown_reference = unknown && has(f, n, ir::Flag::unknown_reference);
    }
    if (has(f, n, ir::Flag::switch_bypassed_lifetime)) object.switch_bypassed = true;
    m.set_lifetime(pl, p.bits == 0, M::Life::alive);
    return Flow::next;
  }

  static Flow obj__end(M& m, Frame& f, N n) {
    Value p = m.operand(f, n, 1);
    if (p.kind != VKind::object) return m.fail(p.kind == VKind::null ? Reason::null_access : Reason::ill_formed);
    if (!m.objects_[p.ref].storage) return m.fail(Reason::storage_ended);
    bool past = false;
    auto pl = m.resolve(p, {}, past);
    if (!pl || past) return m.fail(Reason::past_end_access);
    if (Flow fl = lifetime_change(m, p); fl != Flow::next) return fl;
    const auto& object = m.objects_[pl->obj];
    if (object.orders_subobject_initialization() && (p.bits != 0 || object.record_life != M::Life::alive))
      return m.unsupported(n);
    // [basic.life]/9: ending an object again, as the implicit destruction at the end of a scope
    // does after an explicit destructor or pseudo-destructor call (#765), is undefined. A class
    // object's own lifetime is its record's; its members' may have ended before.
    if (constant(m)) {
      const bool record = p.bits == 0 && (object.record || object.array_record);
      const auto ended = [&](u32 c) { return m.cells_[c].life == M::Life::after; };
      if (record ? object.record_life == M::Life::after
                 : !object.record && !object.array_record && pl->ncells != 0 &&
                       std::ranges::all_of(std::views::iota(pl->cell0, pl->cell0 + pl->ncells), ended))
        return m.fail(Reason::outside_lifetime);
    }
    m.set_lifetime(*pl, p.bits == 0, M::Life::after);
    return Flow::next;
  }

  static Flow obj__reuse(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow union__activate(M& m, Frame&, N n) { return m.unsupported(n); }

  static Flow check_member_receiver(M& m, Frame& f, N n, M::Place& place) {
    const auto& pointer = m.shape(m.type_of(f, f.fn->operands_of(n)[1]));
    if (pointer.kind != M::Kind::pointer || pointer.is_nullptr ||
        !m.in_->types.is<ast::TClass>(m.in_->canonical(pointer.inner)))
      return m.fail(Reason::ill_formed);
    const Value receiver = m.operand(f, n, 1);
    const bool gcc = m.config_.compatibility == ast::Compatibility::gcc;
    const auto use = gcc ? M::Use::gcc_member_receiver : M::Use::lifetime;
    if (Flow fl = m.locate(receiver, {}, pointer.inner, use, false, place); fl != Flow::next) return fl;
    // [class.cdtor] permits calls during construction and destruction. Check a completed
    // lifetime independently of the fields, which the call need not read.
    const auto& object = m.objects_[place.obj];
    // A call on an element of a record array under initialization is checked by what it reads:
    // a field whose initialization has not completed is outside its lifetime (#2066). Like GCC
    // and Clang, a call that reads nothing is accepted even on an element whose initialization
    // is pending, which [basic.life]/7 leaves undefined.
    if (!gcc && (object.record_life == M::Life::after ||
                 (place.primary_base && object.primary_base_life == M::Life::after)))
      return m.fail(Reason::outside_lifetime);
    return Flow::next;
  }

  static Flow obj__check_receiver(M& m, Frame& f, N n) {
    if (!constant(m)) return Flow::next;
    M::Place place;
    return check_member_receiver(m, f, n, place);
  }

  static Flow nullptr_value(M& m, Frame& f, N n) {
    QualType t = m.result_type(f, n);
    M::Place pl;
    if (!m.shape(t).is_nullptr) return m.fail(Reason::ill_formed);
    if (Flow fl = m.locate(m.operand(f, n, 1), {}, t, M::Use::lifetime, false, pl); fl != Flow::next) return fl;
    // [expr.const.core] excludes conversion of an indeterminate object even for nullptr_t.
    if (constant(m) && m.cells_[pl.cell0].fill == M::Fill::indeterminate) return m.fail(Reason::read_indeterminate);
    return m.set(f, n, Value::null());
  }

  static Flow load(M& m, Frame& f, N n) {
    QualType t = imm_type(f, n);
    M::Place pl;
    M::Use use = has(f, n, ir::Flag::call_body) ? M::Use::callee_read : M::Use::read;
    if (Flow fl = m.locate(m.operand(f, n, 1), imm_path(f, n, 1), t, use, has(f, n, ir::Flag::volatile_), pl);
        fl != Flow::next)
      return fl;
    const auto kind = m.shape(t).kind;
    if (pl.ncells != 1 || kind == M::Kind::array || kind == M::Kind::other) return m.unsupported(n);
    // [bit.cast]/2: a source bit that only the result's padding receives need not have a value.
    // GCC reads every byte of the source.
    if (has(f, n, ir::Flag::bit_cast_padding) && padding_rule(m) && m.cells_[pl.cell0].fill != M::Fill::value &&
        m.cells_[pl.cell0].fill != M::Fill::constant)
      return m.set(f, n, Value::integer(0));
    Value value;
    if (Flow fl = m.read_cell(t, pl.cell0, value); fl != Flow::next) return fl;
    return m.set(f, n, value);
  }

  // Whether constant evaluation applies [bit.cast]/2 to the padding of an x87 representation. GCC
  // treats those 6 bytes as zeros (docs/compatibility.toml, `bit-cast-x87-padding`).
  static bool padding_rule(M& m) { return constant(m) && m.config_.compatibility != ast::Compatibility::gcc; }

  static Flow store(M& m, Frame& f, N n) {
    QualType t = imm_type(f, n);
    Value v = m.operand(f, n, 2);
    if (v.kind == VKind::none) return m.fail(Reason::ill_formed);
    M::Place pl;
    const M::Use use = has(f, n, ir::Flag::call_body) ? M::Use::callee_write :
                       has(f, n, ir::Flag::ordered_subobjects) ? M::Use::initialize : M::Use::write;
    if (Flow fl = m.locate(m.operand(f, n, 1), imm_path(f, n, 1), t, use, has(f, n, ir::Flag::volatile_), pl);
        fl != Flow::next)
      return fl;
    // A reference member's cell is its pointer-typed field's.
    const auto kind = m.shape(m.referee_of(t) ? pl.type : t).kind;
    if (pl.ncells != 1 || kind == M::Kind::array || kind == M::Kind::other) return m.unsupported(n);
    if (use == M::Use::initialize &&
        (!m.objects_[pl.obj].orders_subobject_initialization() || !m.pending_subobject(pl)))
      return m.unsupported(n);
    M::Cell& c = m.cells_[pl.cell0];
    // [bit.cast]/2: a result bit from the source's padding is indeterminate. That leaves an
    // `unsigned char` indeterminate and any other object undefined.
    if (has(f, n, ir::Flag::bit_cast_padding) && padding_rule(m)) {
      if (m.shape(t).integer_type != ast::Builtin::unsigned_char) return m.fail(Reason::bit_cast_indeterminate);
      c.fill = M::Fill::indeterminate;
      return Flow::next;
    }
    c.fill = M::Fill::value;
    c.v = v;
    // [basic.life]/1, [class.base.init]: a subobject's lifetime begins when its initialization
    // completes, before the enclosing object's does. A constructor and its later initializers
    // can read it from then on.
    if (use == M::Use::write) m.begin_initialized(pl);
    return Flow::next;
  }

  static Flow copy(M& m, Frame& f, N n) {
    // IR generation only emits this operation for a trivial copy ([class.copy.ctor]/14,
    // [class.copy.assign]/12) or a zero fill: of a record or an array, complete or a
    // subobject (a member, a base, an element), into a complete object or a subobject.
    // Both places have the same type, so the same cells in the same order.
    const QualType t = imm_type(f, n);
    if (!constant(m) || !m.copyable(t)) return m.unsupported(n);
    const Value dst = m.operand(f, n, 1), src = m.operand(f, n, 2);
    M::Place from, to;
    if (Flow fl = m.locate(src, {}, t, M::Use::read, false, from); fl != Flow::next) return fl;
    if (Flow fl = m.locate(dst, {}, t, M::Use::write, false, to); fl != Flow::next) return fl;
    if (!m.copyable(from) || !m.copyable(to) || from.ncells != to.ncells) return m.unsupported(n);
    if (Flow fl = m.copy_record(to, from); fl != Flow::next) return fl;
    m.begin_initialized(to);
    return Flow::next;
  }
  static Flow bit_field_load(M& m, Frame& f, N n) {
    const u32 field_idx = u32(imms(f, n)[0]);
    const QualType t = m.result_type(f, n);
    const u64 step = ir::encode({ir::Step::field, field_idx});
    M::Place pl;
    const M::Use use = has(f, n, ir::Flag::call_body) ? M::Use::callee_read : M::Use::read;
    const Value rec_ptr = m.operand(f, n, 1);
    if (Flow fl = m.locate(rec_ptr, std::span(&step, 1), t, use, has(f, n, ir::Flag::volatile_), pl);
        fl != Flow::next)
      return fl;
    if (pl.ncells != 1) return m.unsupported(n);
    Value value;
    if (Flow fl = m.read_cell(t, pl.cell0, value); fl != Flow::next) return fl;
    bool parent_past = false;
    auto parent = m.resolve(rec_ptr, {}, parent_past);
    const auto* rec = (parent && !parent_past) ? parent->record : nullptr;
    if (rec && field_idx < rec->fields.size() && rec->fields[field_idx].layout.bit_width != 0) {
      const u8 bw = rec->fields[field_idx].layout.bit_width;
      const auto& s = m.shape(t);
      if (s.kind == M::Kind::integer) {
        if (s.integer_type == ast::Builtin::bool_) value.bits = value.bits & 1u;
        else if (bw < 64) value.bits = m.norm(value.bits, bw, s.is_signed);
      }
    }
    return m.set(f, n, value);
  }
  static Flow bit_field_store(M& m, Frame& f, N n) {
    const u32 field_idx = u32(imms(f, n)[0]);
    Value v = m.operand(f, n, 2);
    if (v.kind == VKind::none) return m.fail(Reason::ill_formed);
    const Value rec_ptr = m.operand(f, n, 1);
    if (rec_ptr.kind == VKind::null) return m.fail(Reason::null_access);
    if (rec_ptr.kind != VKind::object)
      return m.fail(rec_ptr.kind == VKind::function ? Reason::access_type : Reason::ill_formed);
    if (!m.objects_[rec_ptr.ref].storage) return m.fail(Reason::storage_ended);
    const u64 step = ir::encode({ir::Step::field, field_idx});
    // Determine the field's declared type from the enclosing record layout.
    bool past = false;
    auto resolved = m.resolve(rec_ptr, std::span(&step, 1), past);
    if (!resolved || past) return m.fail(Reason::past_end_access);
    const QualType t = resolved->type;
    M::Place pl;
    const M::Use use = has(f, n, ir::Flag::call_body) ? M::Use::callee_write :
                       has(f, n, ir::Flag::ordered_subobjects) ? M::Use::initialize : M::Use::write;
    if (Flow fl = m.locate(rec_ptr, std::span(&step, 1), t, use, has(f, n, ir::Flag::volatile_), pl);
        fl != Flow::next)
      return fl;
    if (pl.ncells != 1) return m.unsupported(n);
    if (use == M::Use::initialize &&
        (!m.objects_[pl.obj].orders_subobject_initialization() || !m.pending_subobject(pl)))
      return m.unsupported(n);
    bool parent_past = false;
    auto parent = m.resolve(rec_ptr, {}, parent_past);
    const auto* rec = (parent && !parent_past) ? parent->record : nullptr;
    if (rec && field_idx < rec->fields.size() && rec->fields[field_idx].layout.bit_width != 0) {
      const u8 bw = rec->fields[field_idx].layout.bit_width;
      const auto& s = m.shape(t);
      if (s.kind == M::Kind::integer) {
        if (s.integer_type == ast::Builtin::bool_) v.bits = v.bits & 1u;
        else if (bw < 64) v.bits = m.norm(v.bits, bw, s.is_signed);
      }
    }
    M::Cell& c = m.cells_[pl.cell0];
    c.fill = M::Fill::value;
    c.v = v;
    if (use == M::Use::initialize) {
      ++m.objects_[pl.obj].initialized_subobjects;
      m.set_lifetime(pl, false, M::Life::alive);
    } else if (use == M::Use::write) {
      m.begin_initialized(pl);
    }
    return Flow::next;
  }
  static Flow atomic__load(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow atomic__store(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow atomic__rmw(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow atomic__cmpxchg(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow fence(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow vfunc(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow rtti__typeid(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow rtti__dyncast(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow rtti__most_derived_addr(M& m, Frame&, N n) { return m.unsupported(n); }

  // ---------------------------------------------------------------- calls

  // A call to `e`: its body is fetched once per evaluation; in constant mode it must be a defined
  // constexpr function ([expr.const]).
  static Flow call_entity(M& m, Frame& f, N n, EntityId e, u32 first_arg,
                          std::optional<Value> adjusted_receiver = {}) {
    if (constant(m) && has(f, n, ir::Flag::not_constexpr)) return m.fail(Reason::not_constexpr);
    auto it = m.bodies_.find(std::to_underlying(e));
    if (it == m.bodies_.end()) {
      m.wanted_ = e;
      m.pending_ = Event::need_body;
      return Flow::suspend;
    }
    if (!it->second.body) return m.fail(it->second.unsupported ? Reason::callee_unsupported : Reason::undefined_function);
    if (constant(m) && !it->second.is_constexpr) return m.fail(Reason::not_constexpr);
    const auto args = f.fn->operands_of(n).subspan(first_arg);
    std::optional<Value> initializing;
    if (it->second.default_constructs != EntityId::none) {
      if (args.empty()) return m.fail(Reason::ill_formed);
      const auto& pointer = m.shape(m.type_of(f, args.front()));
      if (pointer.kind != M::Kind::pointer || pointer.is_nullptr) return m.fail(Reason::ill_formed);
      const auto type = m.in_->canonical(pointer.inner);
      if (!m.in_->types.is<ast::TClass>(type) || m.in_->types.get<ast::TClass>(type).entity != it->second.default_constructs)
        return m.fail(Reason::ill_formed);
      const Value receiver = m.reg(f, args.front());
      M::Place place;
      if (Flow fl = m.locate(receiver, {}, type, M::Use::lifetime, false, place); fl != Flow::next) return fl;
      const auto& object = m.objects_[place.obj];
      if (object.outside || !object.record || !object.record->dynamic || object.record_life != M::Life::before)
        return m.unsupported(n);
      initializing = receiver;
    }
    const Flow flow = m.enter(f, n, it->second.body, e, args, adjusted_receiver, it->second.lifetime_class);
    if (flow == Flow::called) m.frames_.back().initializing_dynamic_subobject = initializing;
    return flow;
  }
  static Flow call(M& m, Frame& f, N n) {
    const EntityId callee{u32(imms(f, n)[0])};
    if (m.byte_capture_ && n == m.byte_capture_->site && m.frames_.size() == 1 &&
        callee == EntityId::none && constant(m)) {
      const auto data_type = m.type_of(f, f.fn->operands_of(n)[2]);
      return m.capture_bytes(m.operand(f, n, 1), m.operand(f, n, 2), data_type);
    }
    return call_entity(m, f, n, callee, 1);
  }
  static Flow call_ind(M& m, Frame& f, N n) {
    Value c = m.operand(f, n, 1);
    if (c.kind == VKind::null) return m.fail(Reason::null_call);
    if (c.kind != VKind::function) return m.fail(Reason::ill_formed);
    return call_entity(m, f, n, EntityId(c.ref), 2);
  }
  static Flow call_virtual(M& m, Frame& f, N n) {
    if (!constant(m)) return m.unsupported(n);
    const auto kind = ir::VirtualCallKind(imms(f, n)[1]);
    M::Place place;
    if (Flow fl = check_member_receiver(m, f, n, place); fl != Flow::next) return fl;
    const EntityId selected{u32(imms(f, n)[0])};
    const auto& object = m.objects_[place.obj];
    if (kind == ir::VirtualCallKind::qualified_immediate) {
      // [class.cdtor]/1: using a non-static member before construction starts is undefined.
      // The completed-object profile and opaque reference imports both have a live receiver.
      if (object.record_life != M::Life::alive || (place.primary_base && object.primary_base_life != M::Life::alive))
        return m.fail(Reason::outside_lifetime);
      return call_entity(m, f, n, selected, 1);
    }

    if (object.outside) return m.fail(Reason::unknown_dynamic_type);
    if (!object.record || !object.record->dynamic || !m.config_.virtual_target) return m.unsupported(n);
    const bool immediate = kind == ir::VirtualCallKind::immediate;
    if (!object.dynamic_initialized || object.record_life != M::Life::alive ||
        (place.primary_base && object.primary_base_life != M::Life::alive))
      return m.fail(immediate ? Reason::immediate_dispatch_phase : Reason::virtual_dispatch_phase);
    const auto cls = [&](QualType t) { return m.in_->types.get<ast::TClass>(m.in_->canonical(t)).entity; };
    const EntityId receiver_class = cls(place.type);
    const EntityId dynamic_class = cls(object.type);
    const auto target = m.config_.virtual_target(selected, receiver_class, dynamic_class, immediate);
    if (!target) return m.unsupported(n);
    if (!target->is_constexpr) return m.fail(Reason::not_constexpr);
    if (target->owner == receiver_class) return call_entity(m, f, n, target->function, 1);
    if (target->owner != dynamic_class) return m.fail(Reason::ill_formed);
    // The supported override is declared in the complete class. Discard the verified
    // direct-base path and pass the address of that same complete object.
    const Value self{VKind::object, false, place.obj, 0};
    return call_entity(m, f, n, target->function, 1, self);
  }

  // `ir::BuiltinFn`; supported builtin evaluations run only in constant mode (`consteval_br`).
  static Flow builtin(M& m, Frame& f, N n) {
    const auto fn = ir::BuiltinFn(imms(f, n)[0]);
    if (fn == ir::BuiltinFn::nansl) {
      // GCC's `__builtin_nansl("")`: the positive signaling NaN with only the bit below the quiet
      // bit set.
      const auto format = (*m.target_)[ast::Builtin::long_double].format;
      if (!ast::native_values(format)) return m.fail(Reason::nansl_unsupported);
      const fp::Bits nan = fp::signaling_nan(ast::fp_format(format), {});
      return m.set(f, n, Value::floating(nan.lo, nan.hi), 1);
    }
    if (!constant(m) || f.fn->operands_of(n).size() != 4) return m.unsupported(n);
    const Value count = m.operand(f, n, 3);
    if (count.kind != VKind::integer) return m.fail(Reason::ill_formed);
    Value result;
    Flow fl = Flow::next;
    switch (fn) {
    case ir::BuiltinFn::memchr: fl = m.find_byte(m.operand(f, n, 1), m.operand(f, n, 2), count.bits, result); break;
    case ir::BuiltinFn::memcmp:
    case ir::BuiltinFn::memcmp_distinct_row_operands:
      fl = m.compare_bytes(m.operand(f, n, 1), m.operand(f, n, 2), count.bits,
                           fn == ir::BuiltinFn::memcmp_distinct_row_operands, result);
      break;
    default: return m.unsupported(n);
    }
    if (fl != Flow::next) return fl;
    return m.set(f, n, result, 1);
  }
  static Flow va_start(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow va_arg(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow va_copy(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow va_end(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow asm_(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::asm_) : m.unsupported(n); }
  static Flow compiler_memory_barrier(M& m, Frame& f, N n) { return asm_(m, f, n); }
  static Flow wasm_memory_size(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow wasm_memory_grow(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow wasm_memory_copy(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow wasm_memory_fill(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow wasm_fp_unary(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow wasm_fp_copysign(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow frame_address(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::frame_query) : m.unsupported(n); }
  static Flow return_address(M& m, Frame&, N n) { return constant(m) ? m.fail(Reason::frame_query) : m.unsupported(n); }

  // ---------------------------------------------------------------- constant evaluation

  static Flow is_const_eval(M& m, Frame& f, N n) { return m.set(f, n, Value::integer(constant(m))); }

  // ---------------------------------------------------------------- unsequenced groups

  static Flow useq__begin(M& m, Frame&, N) {
    m.groups_.push_back({m.frames_.size() - 1, 0, {}});
    return Flow::next;
  }
  static Flow useq__next(M& m, Frame&, N) {
    if (m.groups_.empty() || m.groups_.back().frame != m.frames_.size() - 1) return m.fail(Reason::ill_formed);
    ++m.groups_.back().segment;
    return Flow::next;
  }
  static Flow useq__end(M& m, Frame&, N) {
    if (m.groups_.empty() || m.groups_.back().frame != m.frames_.size() - 1) return m.fail(Reason::ill_formed);
    m.groups_.pop_back();
    return Flow::next;
  }

  // ---------------------------------------------------------------- exceptions, coroutines, reflection (not yet)

  static Flow eh__match(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow eh__ptr(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow catch__object(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow catch__begin(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow catch__end(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__size(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__frame(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__begin(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__save(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow meta__call(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow meta__effect(M& m, Frame&, N n) { return m.unsupported(n); }

  // ---------------------------------------------------------------- terminators

  static Flow br(M& m, Frame& f, N n) {
    if (constant(m) && has(f, n, ir::Flag::not_constexpr)) return m.fail(Reason::goto_);  // [expr.const]
    return m.jump(f, n, 0);
  }
  static Flow cond_br(M& m, Frame& f, N n) {
    Value c = m.operand(f, n, 0);
    if (c.kind != VKind::integer) return m.fail(Reason::ill_formed);
    return m.jump(f, n, c.bits ? 0 : 1);
  }
  static Flow switch_(M& m, Frame& f, N n) {
    Value v = m.operand(f, n, 0);
    if (v.kind != VKind::integer) return m.fail(Reason::ill_formed);
    QualType t = m.type_of(f, f.fn->operands_of(n)[0]);
    auto cases = imm_path(f, n, 0);
    for (u32 i = 0; i < cases.size(); ++i) {
      Value c;
      if (Flow fl = m.constant(ConstId(u32(cases[i])), t, c); fl != Flow::next) return fl;
      if (c.bits == v.bits && c.hi == v.hi) return m.jump(f, n, i + 1);
    }
    return m.jump(f, n, 0);
  }
  static Flow consteval_br(M& m, Frame& f, N n) {
    // `if consteval` lets the program see that it is constant-evaluated ([stmt.if]/5).
    if (constant(m) && has(f, n, ir::Flag::observes_context)) m.observed_constant_context_ = true;
    return m.jump(f, n, constant(m) ? 0 : 1);
  }

  // Returns to the caller, whose call node receives the state, then the values.
  static Flow ret(M& m, Frame& f, N n) {
    auto ops = f.fn->operands_of(n);
    // [expr.const.core]: storage may survive a call but must be released by the
    // end of the whole constant evaluation.
    if (m.frames_.size() == 1 && constant(m) && std::ranges::any_of(m.objects_, [](const M::Object& object) {
          return object.origin == M::Origin::dynamic && object.storage;
        })) return m.fail(Reason::unreleased_allocation);
    if (m.frames_.size() == 1 && m.entry_result_) {
      if (ops.size() != 1) return m.fail(Reason::ill_formed);
      if (Flow fl = m.capture_result(*m.entry_result_); fl != Flow::next) return fl;
    }
    std::vector<Value> vals;
    std::vector<QualType> types;
    for (ir::ValueId v : ops.subspan(1)) {
      vals.push_back(m.reg(f, v));
      types.push_back(m.type_of(f, v));
    }
    // The thunk returns the comparison itself. Its producer's SSA operands are still
    // in this frame, so observing them needs no second evaluation.
    if (auto* comparison = m.config_.failed_integer_comparison;
        comparison && m.frames_.size() == 1 && vals.size() == 1 && vals.front() == Value::integer(0)) {
      const auto result = f.fn->value(ops[1]);
      const N producer{result.def};
      if (!result.param && f.fn->node(producer).op == ir::Op::icmp) {
        const Value left = m.operand(f, producer, 0), right = m.operand(f, producer, 1);
        *comparison = FailedIntegerComparison{ir::Pred(imms(f, producer)[0]),
            m.type_of(f, f.fn->operands_of(producer)[0]), {left.bits, left.hi}, {right.bits, right.hi}};
      }
    }
    if (const auto init = f.initializing_dynamic_subobject) {
      auto& object = m.objects_[init->ref];
      if (init->bits != 0) {
        // Initializing a base does not finish the enclosing object.
        object.primary_base_life = M::Life::alive;
      } else {
        if (object.record->primary_base && object.primary_base_life != M::Life::alive) return m.fail(Reason::outside_lifetime);
        object.dynamic_initialized = true;
      }
    }
    std::size_t depth = m.frames_.size() - 1;
    std::erase_if(m.groups_, [&](const M::Group& g) { return g.frame >= depth; });
    m.frames_.pop_back();  // `f` dangles from here
    if (m.frames_.empty()) {
      m.results_ = std::move(vals);
      m.result_types_ = std::move(types);
      m.pending_ = Event::done;
      return Flow::stop;
    }
    Frame& caller = m.frames_.back();
    N call{caller.node};
    auto results = caller.fn->results_of(call);
    if (results.size() != vals.size() + 1) return m.fail(Reason::ill_formed);
    for (u32 i = 0; i < vals.size(); ++i) caller.regs[ir::raw(results[i + 1])] = vals[i];
    ++caller.node;
    return Flow::returned;
  }

  static Flow unreachable(M& m, Frame& f, N n) {
    if (has(f, n, ir::Flag::explicit_trap)) return m.fail(Reason::explicit_trap);
    if (has(f, n, ir::Flag::assumed_unreachable)) return m.fail(Reason::assumed_unreachable);
    return m.fail(has(f, n, ir::Flag::not_constexpr) ? Reason::static_definition : Reason::unreachable);
  }
  static Flow invoke(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow invoke_ind(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow throw_(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow exc__alloc(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow exc__free(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow rethrow(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow resume(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__start(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__suspend(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__transfer(M& m, Frame&, N n) { return m.unsupported(n); }
  static Flow coro__end(M& m, Frame&, N n) { return m.unsupported(n); }
};

Event Machine::run() {
  static constexpr auto dispatch = ir::eval_table<Ops, Ops::Handler>();
  if (failed_) return Event::failed;
  if (frames_.empty()) return Event::done;
  for (;;) {
    if (config_.poll_interval && since_poll_ >= config_.poll_interval) {
      since_poll_ = 0;
      return Event::poll;
    }
    if (steps_ >= config_.step_limit) {
      fail(Reason::step_limit, config_.step_limit);
      return Event::failed;
    }
    ++steps_;
    ++since_poll_;
    Frame& f = frames_.back();
    N n{f.node};
    switch (dispatch[std::to_underlying(f.fn->node(n).op)](*this, f, n)) {
    case Flow::next: ++frames_.back().node; break;
    case Flow::jumped:
    case Flow::called:
    case Flow::returned: break;
    case Flow::suspend:
      --steps_;  // the node runs again once the host has answered
      --since_poll_;
      return pending_;
    case Flow::stop: return failed_ ? Event::failed : Event::done;
    }
  }
}

}  // namespace ycxx::interp
