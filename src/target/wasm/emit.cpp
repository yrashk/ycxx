module ycxx.target.wasm;

import std;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.obj;
import ycxx.obj.wasm;

namespace ycxx::wasm {

namespace {

// WebAssembly binary opcodes (WebAssembly Core 2.0/3.0 specification).
namespace op {
inline constexpr std::uint8_t unreachable = 0x00;
inline constexpr std::uint8_t block = 0x02;
inline constexpr std::uint8_t loop = 0x03;
inline constexpr std::uint8_t if_ = 0x04;
inline constexpr std::uint8_t else_ = 0x05;
inline constexpr std::uint8_t end = 0x0B;
inline constexpr std::uint8_t br = 0x0C;
inline constexpr std::uint8_t br_table = 0x0E;
inline constexpr std::uint8_t return_ = 0x0F;
inline constexpr std::uint8_t call = 0x10;
inline constexpr std::uint8_t call_indirect = 0x11;
inline constexpr std::uint8_t select = 0x1B;

inline constexpr std::uint8_t local_get = 0x20;
inline constexpr std::uint8_t local_set = 0x21;
inline constexpr std::uint8_t local_tee = 0x22;
inline constexpr std::uint8_t global_get = 0x23;
inline constexpr std::uint8_t global_set = 0x24;

inline constexpr std::uint8_t i32_load = 0x28;
inline constexpr std::uint8_t i64_load = 0x29;
inline constexpr std::uint8_t f32_load = 0x2A;
inline constexpr std::uint8_t f64_load = 0x2B;
inline constexpr std::uint8_t i32_load8_u = 0x2D;
inline constexpr std::uint8_t i32_load16_u = 0x2F;
inline constexpr std::uint8_t i32_store = 0x36;
inline constexpr std::uint8_t i64_store = 0x37;
inline constexpr std::uint8_t f32_store = 0x38;
inline constexpr std::uint8_t f64_store = 0x39;
inline constexpr std::uint8_t i32_store8 = 0x3A;
inline constexpr std::uint8_t i32_store16 = 0x3B;

inline constexpr std::uint8_t i32_const = 0x41;
inline constexpr std::uint8_t i64_const = 0x42;
inline constexpr std::uint8_t f32_const = 0x43;
inline constexpr std::uint8_t f64_const = 0x44;

inline constexpr std::uint8_t i32_eq = 0x46;
inline constexpr std::uint8_t i32_ne = 0x47;
inline constexpr std::uint8_t i32_lt_s = 0x48;
inline constexpr std::uint8_t i32_lt_u = 0x49;
inline constexpr std::uint8_t i32_gt_s = 0x4A;
inline constexpr std::uint8_t i32_gt_u = 0x4B;
inline constexpr std::uint8_t i32_le_s = 0x4C;
inline constexpr std::uint8_t i32_le_u = 0x4D;
inline constexpr std::uint8_t i32_ge_s = 0x4E;
inline constexpr std::uint8_t i32_ge_u = 0x4F;

inline constexpr std::uint8_t i64_eq = 0x51;
inline constexpr std::uint8_t i64_ne = 0x52;
inline constexpr std::uint8_t i64_lt_s = 0x53;
inline constexpr std::uint8_t i64_lt_u = 0x54;
inline constexpr std::uint8_t i64_gt_s = 0x55;
inline constexpr std::uint8_t i64_gt_u = 0x56;
inline constexpr std::uint8_t i64_le_s = 0x57;
inline constexpr std::uint8_t i64_le_u = 0x58;
inline constexpr std::uint8_t i64_ge_s = 0x59;
inline constexpr std::uint8_t i64_ge_u = 0x5A;

inline constexpr std::uint8_t f32_eq = 0x5B;
inline constexpr std::uint8_t f32_ne = 0x5C;
inline constexpr std::uint8_t f32_lt = 0x5D;
inline constexpr std::uint8_t f32_gt = 0x5E;
inline constexpr std::uint8_t f32_le = 0x5F;
inline constexpr std::uint8_t f32_ge = 0x60;

inline constexpr std::uint8_t f64_eq = 0x61;
inline constexpr std::uint8_t f64_ne = 0x62;
inline constexpr std::uint8_t f64_lt = 0x63;
inline constexpr std::uint8_t f64_gt = 0x64;
inline constexpr std::uint8_t f64_le = 0x65;
inline constexpr std::uint8_t f64_ge = 0x66;

inline constexpr std::uint8_t i32_clz = 0x67;
inline constexpr std::uint8_t i32_ctz = 0x68;
inline constexpr std::uint8_t i32_add = 0x6A;
inline constexpr std::uint8_t i32_sub = 0x6B;
inline constexpr std::uint8_t i32_mul = 0x6C;
inline constexpr std::uint8_t i32_div_s = 0x6D;
inline constexpr std::uint8_t i32_div_u = 0x6E;
inline constexpr std::uint8_t i32_rem_s = 0x6F;
inline constexpr std::uint8_t i32_rem_u = 0x70;
inline constexpr std::uint8_t i32_and = 0x71;
inline constexpr std::uint8_t i32_or = 0x72;
inline constexpr std::uint8_t i32_xor = 0x73;
inline constexpr std::uint8_t i32_shl = 0x74;
inline constexpr std::uint8_t i32_shr_s = 0x75;
inline constexpr std::uint8_t i32_shr_u = 0x76;

inline constexpr std::uint8_t i64_clz = 0x79;
inline constexpr std::uint8_t i64_ctz = 0x7A;
inline constexpr std::uint8_t i64_add = 0x7C;
inline constexpr std::uint8_t i64_sub = 0x7D;
inline constexpr std::uint8_t i64_mul = 0x7E;
inline constexpr std::uint8_t i64_div_s = 0x7F;
inline constexpr std::uint8_t i64_div_u = 0x80;
inline constexpr std::uint8_t i64_rem_s = 0x81;
inline constexpr std::uint8_t i64_rem_u = 0x82;
inline constexpr std::uint8_t i64_and = 0x83;
inline constexpr std::uint8_t i64_or = 0x84;
inline constexpr std::uint8_t i64_xor = 0x85;
inline constexpr std::uint8_t i64_shl = 0x86;
inline constexpr std::uint8_t i64_shr_s = 0x87;
inline constexpr std::uint8_t i64_shr_u = 0x88;

inline constexpr std::uint8_t f32_abs = 0x8B;
inline constexpr std::uint8_t f32_neg = 0x8C;
inline constexpr std::uint8_t f32_add = 0x92;
inline constexpr std::uint8_t f32_sub = 0x93;
inline constexpr std::uint8_t f32_mul = 0x94;
inline constexpr std::uint8_t f32_div = 0x95;

inline constexpr std::uint8_t f64_abs = 0x99;
inline constexpr std::uint8_t f64_neg = 0x9A;
inline constexpr std::uint8_t f64_add = 0xA0;
inline constexpr std::uint8_t f64_sub = 0xA1;
inline constexpr std::uint8_t f64_mul = 0xA2;
inline constexpr std::uint8_t f64_div = 0xA3;

inline constexpr std::uint8_t i32_wrap_i64 = 0xA7;
inline constexpr std::uint8_t i64_extend_i32_s = 0xAC;
inline constexpr std::uint8_t i64_extend_i32_u = 0xAD;
inline constexpr std::uint8_t f32_convert_i32_s = 0xB2;
inline constexpr std::uint8_t f32_convert_i32_u = 0xB3;
inline constexpr std::uint8_t f32_convert_i64_s = 0xB4;
inline constexpr std::uint8_t f32_convert_i64_u = 0xB5;
inline constexpr std::uint8_t f32_demote_f64 = 0xB6;
inline constexpr std::uint8_t f64_convert_i32_s = 0xB7;
inline constexpr std::uint8_t f64_convert_i32_u = 0xB8;
inline constexpr std::uint8_t f64_convert_i64_s = 0xB9;
inline constexpr std::uint8_t f64_convert_i64_u = 0xBA;
inline constexpr std::uint8_t f64_promote_f32 = 0xBB;
inline constexpr std::uint8_t i32_reinterpret_f32 = 0xBC;
inline constexpr std::uint8_t i64_reinterpret_f64 = 0xBD;
inline constexpr std::uint8_t f32_reinterpret_i32 = 0xBE;
inline constexpr std::uint8_t f64_reinterpret_i64 = 0xBF;

inline constexpr std::uint8_t i32_extend8_s = 0xC0;
inline constexpr std::uint8_t i32_extend16_s = 0xC1;

inline constexpr std::uint8_t prefix_fc = 0xFC;
inline constexpr std::uint8_t block_type_empty = 0x40;
}  // namespace op

constexpr bool is_narrow_int(l2::Type t) noexcept {
  return t == l2::Type::i1 || t == l2::Type::i8 || t == l2::Type::i16;
}

constexpr std::uint32_t narrow_mask(l2::Type t) noexcept {
  switch (t) {
    case l2::Type::i1: return 0x1u;
    case l2::Type::i8: return 0xFFu;
    case l2::Type::i16: return 0xFFFFu;
    default: return 0xFFFF'FFFFu;
  }
}

constexpr std::uint64_t align_up(std::uint64_t value, std::uint64_t align) noexcept {
  return (value + align - 1) & ~(align - 1);
}

std::expected<obj::wasm::val_type, std::string> to_val_type(l2::Type t, std::uint8_t pointer_bytes) {
  switch (t) {
    case l2::Type::i1:
    case l2::Type::i8:
    case l2::Type::i16:
    case l2::Type::i32: return obj::wasm::val_type::i32();
    case l2::Type::i64: return obj::wasm::val_type::i64();
    case l2::Type::ptr:
      return pointer_bytes == 4 ? obj::wasm::val_type::i32() : obj::wasm::val_type::i64();
    case l2::Type::f32: return obj::wasm::val_type::f32();
    case l2::Type::f64: return obj::wasm::val_type::f64();
    case l2::Type::state: return std::unexpected("unexpected state type in Wasm value position");
    case l2::Type::i128: return std::unexpected("unlegalized i128 type reached Wasm backend");
    case l2::Type::f128: return std::unexpected("unlegalized f128 type reached Wasm backend");
    case l2::Type::f80: return std::unexpected("unsupported f80 type reached Wasm backend");
  }
  return std::unexpected("unknown L2 type in Wasm backend");
}

enum class LabelKind : std::uint8_t { block, loop, if_ };

struct LabelEntry {
  LabelKind kind = LabelKind::block;
  std::uint32_t target = detail::invalid_index;
};

struct Emitter {
  const l2::Function& f;
  const detail::CfgAnalysis& cfg;
  MachineCode mc{};
  bool is_64 = false;

  std::vector<std::uint32_t> val_local;  // ValueId -> Wasm local index (invalid_index for state)
  std::vector<std::uint64_t> alloca_offset;
  bool has_alloca = false;
  std::uint64_t frame_size = 0;
  std::uint64_t max_align = 16;
  std::uint32_t fp_local = detail::invalid_index;
  std::uint32_t saved_sp_local = detail::invalid_index;
  std::uint32_t pc_local = detail::invalid_index;
  std::array<std::uint32_t, 7> umulh_locals{
      detail::invalid_index, detail::invalid_index, detail::invalid_index, detail::invalid_index,
      detail::invalid_index, detail::invalid_index, detail::invalid_index};

  std::vector<LabelEntry> label_stack;
  bool top_level_terminated = false;
  std::string error;

  Emitter(const l2::Function& fn, const detail::CfgAnalysis& analysis)
      : f(fn), cfg(analysis), is_64(fn.pointer_bytes == 8) {
    mc.pointer_bytes = fn.pointer_bytes;
  }

  void fail(std::string msg) {
    if (error.empty()) error = std::move(msg);
  }

  bool failed() const noexcept { return !error.empty(); }

  void emit_u8(std::uint8_t b) { mc.expr.push_back(b); }

  void emit_uleb32(std::uint32_t v) { obj::wasm::append_uleb32(mc.expr, v); }

  void emit_sleb32(std::int32_t v) { obj::wasm::append_sleb32(mc.expr, v); }

  void emit_sleb64(std::int64_t v) { obj::wasm::append_sleb64(mc.expr, v); }

  void emit_i32_const(std::int32_t v) {
    emit_u8(op::i32_const);
    emit_sleb32(v);
  }

  void emit_i64_const(std::int64_t v) {
    emit_u8(op::i64_const);
    emit_sleb64(v);
  }

  void emit_ptr_const(std::int64_t v) {
    if (is_64) {
      emit_i64_const(v);
    } else {
      emit_i32_const(static_cast<std::int32_t>(v));
    }
  }

  void emit_local_get(std::uint32_t idx) {
    emit_u8(op::local_get);
    emit_uleb32(idx);
  }

  void emit_local_set(std::uint32_t idx) {
    emit_u8(op::local_set);
    emit_uleb32(idx);
  }

  void emit_local_tee(std::uint32_t idx) {
    emit_u8(op::local_tee);
    emit_uleb32(idx);
  }

  void emit_sp_global_get() {
    emit_u8(op::global_get);
    const auto off = static_cast<std::uint32_t>(mc.expr.size());
    mc.relocs.push_back({off, RelocKind::global_index_leb, ir::EntityId::none, 0, 0});
    obj::wasm::append_uleb32_padded5(mc.expr, 0);
  }

  void emit_sp_global_set() {
    emit_u8(op::global_set);
    const auto off = static_cast<std::uint32_t>(mc.expr.size());
    mc.relocs.push_back({off, RelocKind::global_index_leb, ir::EntityId::none, 0, 0});
    obj::wasm::append_uleb32_padded5(mc.expr, 0);
  }

  void emit_mask_if_narrow(l2::Type t) {
    if (!is_narrow_int(t)) return;
    emit_i32_const(static_cast<std::int32_t>(narrow_mask(t)));
    emit_u8(op::i32_and);
  }

  // Sign-extend a Strategy-A zero-extended narrow value on top of the stack to signed i32.
  void emit_sext_narrow_to_i32(l2::Type t, std::uint32_t src_local) {
    switch (t) {
      case l2::Type::i1:
        emit_i32_const(0);
        emit_local_get(src_local);
        emit_u8(op::i32_sub);
        break;
      case l2::Type::i8:
        emit_local_get(src_local);
        emit_u8(op::i32_extend8_s);
        break;
      case l2::Type::i16:
        emit_local_get(src_local);
        emit_u8(op::i32_extend16_s);
        break;
      default: emit_local_get(src_local); break;
    }
  }

  std::uint32_t local_of(ir::ValueId v) {
    const auto raw = ir::raw(v);
    if (raw >= val_local.size() || val_local[raw] == detail::invalid_index) {
      fail("internal error: missing local for L2 value");
      return 0;
    }
    return val_local[raw];
  }

  std::uint32_t intern_call_type(const obj::wasm::func_type& sig) {
    for (std::uint32_t i = 0; i < mc.call_types.size(); ++i) {
      if (mc.call_types[i] == sig) return i;
    }
    const auto idx = static_cast<std::uint32_t>(mc.call_types.size());
    mc.call_types.push_back(sig);
    return idx;
  }

  void record_callee_sig(ir::EntityId target, const obj::wasm::func_type& sig) {
    for (const auto& existing : mc.callee_sigs) {
      if (existing.target == target) {
        if (existing.signature != sig) {
          fail("conflicting call signatures for same direct callee in function");
        }
        return;
      }
    }
    mc.callee_sigs.push_back({target, sig});
  }

  void emit_load_value(l2::Type t, std::uint32_t ptr_local) {
    mc.uses_memory = true;
    emit_local_get(ptr_local);
    switch (t) {
      case l2::Type::i1:
        emit_u8(op::i32_load8_u);
        emit_u8(0);  // align_log2 = 0
        emit_u8(0);  // offset = 0
        emit_i32_const(1);
        emit_u8(op::i32_and);
        break;
      case l2::Type::i8:
        emit_u8(op::i32_load8_u);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i16:
        emit_u8(op::i32_load16_u);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i32:
        emit_u8(op::i32_load);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i64:
        emit_u8(op::i64_load);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::ptr:
        emit_u8(is_64 ? op::i64_load : op::i32_load);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::f32:
        emit_u8(op::f32_load);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::f64:
        emit_u8(op::f64_load);
        emit_u8(0);
        emit_u8(0);
        break;
      default: fail("unsupported load type in Wasm backend"); break;
    }
  }

  void emit_store_op(l2::Type t) {
    mc.uses_memory = true;
    switch (t) {
      case l2::Type::i1:
      case l2::Type::i8:
        emit_u8(op::i32_store8);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i16:
        emit_u8(op::i32_store16);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i32:
        emit_u8(op::i32_store);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::i64:
        emit_u8(op::i64_store);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::ptr:
        emit_u8(is_64 ? op::i64_store : op::i32_store);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::f32:
        emit_u8(op::f32_store);
        emit_u8(0);
        emit_u8(0);
        break;
      case l2::Type::f64:
        emit_u8(op::f64_store);
        emit_u8(0);
        emit_u8(0);
        break;
      default: fail("unsupported store type in Wasm backend"); break;
    }
  }

  void emit_epilogue() {
    if (!has_alloca) return;
    if (max_align <= 16) {
      emit_local_get(fp_local);
      emit_ptr_const(static_cast<std::int64_t>(frame_size));
      emit_u8(is_64 ? op::i64_add : op::i32_add);
      emit_sp_global_set();
    } else {
      emit_local_get(saved_sp_local);
      emit_sp_global_set();
    }
  }

  // Zero-temp parallel block-argument moves via the Wasm operand stack.
  void emit_edge_moves(const ir::Succ& s) {
    const auto args = f.args_of(s);
    const auto params = f.params_of(s.target);
    if (args.size() != params.size()) {
      fail("internal error: edge arg/param count mismatch");
      return;
    }
    for (std::size_t i = 0; i < args.size(); ++i) {
      if (f.type(args[i]) == l2::Type::state) continue;
      emit_local_get(local_of(args[i]));
    }
    for (std::size_t i = args.size(); i-- > 0;) {
      if (f.type(params[i]) == l2::Type::state) continue;
      emit_local_set(local_of(params[i]));
    }
  }

  std::optional<std::uint32_t> find_label_depth(std::uint32_t target, LabelKind kind) const noexcept {
    for (std::size_t i = label_stack.size(); i-- > 0;) {
      if (label_stack[i].target == target && label_stack[i].kind == kind) {
        return static_cast<std::uint32_t>(label_stack.size() - 1 - i);
      }
    }
    return std::nullopt;
  }

  void emit_node(ir::NodeId nid) {
    const auto& nd = f.node(nid);
    const auto ops = f.operands_of(nid);
    struct NodeResults {
      std::uint32_t base = 0;
      std::uint32_t count = 0;
      std::size_t size() const noexcept { return count; }
      ir::ValueId operator[](std::size_t i) const noexcept { return ir::ValueId(base + static_cast<std::uint32_t>(i)); }
    };
    const NodeResults res{nd.res0, nd.nres};
    const auto imms = f.imms_of(nid);

    switch (nd.op) {
      case l2::Op::const_: {
        const auto dst_v = res[0];
        const auto t = f.type(dst_v);
        const auto imm = imms[0];
        switch (t) {
          case l2::Type::i1:
          case l2::Type::i8:
          case l2::Type::i16:
            emit_i32_const(static_cast<std::int32_t>(imm & narrow_mask(t)));
            break;
          case l2::Type::i32:
            emit_i32_const(static_cast<std::int32_t>(static_cast<std::uint32_t>(imm)));
            break;
          case l2::Type::i64: emit_i64_const(static_cast<std::int64_t>(imm)); break;
          case l2::Type::ptr: emit_ptr_const(static_cast<std::int64_t>(imm)); break;
          case l2::Type::f32: {
            emit_u8(op::f32_const);
            const auto bits32 = static_cast<std::uint32_t>(imm);
            for (std::uint32_t b = 0; b < 4; ++b) {
              emit_u8(static_cast<std::uint8_t>((bits32 >> (b * 8u)) & 0xFFu));
            }
            break;
          }
          case l2::Type::f64: {
            emit_u8(op::f64_const);
            for (std::uint32_t b = 0; b < 8; ++b) {
              emit_u8(static_cast<std::uint8_t>((imm >> (b * 8u)) & 0xFFu));
            }
            break;
          }
          default: fail("unsupported const_ type in Wasm backend"); return;
        }
        emit_local_set(local_of(dst_v));
        break;
      }

      case l2::Op::symbol: {
        const auto target = static_cast<ir::EntityId>(static_cast<std::uint32_t>(imms[0]));
        const bool is_func = std::ranges::binary_search(f.function_symbols, target);
        emit_u8(is_64 ? op::i64_const : op::i32_const);
        const auto off = static_cast<std::uint32_t>(mc.expr.size());
        if (is_func) {
          mc.uses_indirect_table = true;
          const auto kind = is_64 ? RelocKind::table_index_sleb64 : RelocKind::table_index_sleb;
          mc.relocs.push_back({off, kind, target, 0, 0});
        } else {
          mc.uses_memory = true;
          const auto kind = is_64 ? RelocKind::memory_addr_sleb64 : RelocKind::memory_addr_sleb;
          mc.relocs.push_back({off, kind, target, 0, 0});
        }
        if (is_64) {
          obj::wasm::append_sleb64_padded10(mc.expr, 0);
        } else {
          obj::wasm::append_sleb32_padded5(mc.expr, 0);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::alloca: {
        const auto off = alloca_offset[ir::raw(nid)];
        emit_local_get(fp_local);
        if (off != 0) {
          emit_ptr_const(static_cast<std::int64_t>(off));
          emit_u8(is_64 ? op::i64_add : op::i32_add);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::add:
      case l2::Op::sub:
      case l2::Op::mul:
      case l2::Op::shl:
      case l2::Op::udiv:
      case l2::Op::urem:
      case l2::Op::lshr:
      case l2::Op::and_:
      case l2::Op::or_:
      case l2::Op::xor_: {
        const auto t = f.type(res[0]);
        const bool wide64 = (t == l2::Type::i64);
        emit_local_get(local_of(ops[0]));
        emit_local_get(local_of(ops[1]));
        switch (nd.op) {
          case l2::Op::add: emit_u8(wide64 ? op::i64_add : op::i32_add); break;
          case l2::Op::sub: emit_u8(wide64 ? op::i64_sub : op::i32_sub); break;
          case l2::Op::mul: emit_u8(wide64 ? op::i64_mul : op::i32_mul); break;
          case l2::Op::shl: emit_u8(wide64 ? op::i64_shl : op::i32_shl); break;
          case l2::Op::udiv: emit_u8(wide64 ? op::i64_div_u : op::i32_div_u); break;
          case l2::Op::urem: emit_u8(wide64 ? op::i64_rem_u : op::i32_rem_u); break;
          case l2::Op::lshr: emit_u8(wide64 ? op::i64_shr_u : op::i32_shr_u); break;
          case l2::Op::and_: emit_u8(wide64 ? op::i64_and : op::i32_and); break;
          case l2::Op::or_: emit_u8(wide64 ? op::i64_or : op::i32_or); break;
          case l2::Op::xor_: emit_u8(wide64 ? op::i64_xor : op::i32_xor); break;
          default: break;
        }
        if (nd.op == l2::Op::add || nd.op == l2::Op::sub || nd.op == l2::Op::mul || nd.op == l2::Op::shl) {
          emit_mask_if_narrow(t);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::neg: {
        const auto t = f.type(res[0]);
        if (t == l2::Type::i64) {
          emit_i64_const(0);
          emit_local_get(local_of(ops[0]));
          emit_u8(op::i64_sub);
        } else {
          emit_i32_const(0);
          emit_local_get(local_of(ops[0]));
          emit_u8(op::i32_sub);
          emit_mask_if_narrow(t);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::sdiv:
      case l2::Op::srem: {
        const auto t = f.type(res[0]);
        if (t == l2::Type::i64) {
          emit_local_get(local_of(ops[0]));
          emit_local_get(local_of(ops[1]));
          emit_u8(nd.op == l2::Op::sdiv ? op::i64_div_s : op::i64_rem_s);
        } else {
          emit_sext_narrow_to_i32(t, local_of(ops[0]));
          emit_sext_narrow_to_i32(t, local_of(ops[1]));
          emit_u8(nd.op == l2::Op::sdiv ? op::i32_div_s : op::i32_rem_s);
          emit_mask_if_narrow(t);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::ashr: {
        const auto t = f.type(res[0]);
        if (t == l2::Type::i64) {
          emit_local_get(local_of(ops[0]));
          emit_local_get(local_of(ops[1]));
          emit_u8(op::i64_shr_s);
        } else {
          emit_sext_narrow_to_i32(t, local_of(ops[0]));
          emit_local_get(local_of(ops[1]));
          emit_u8(op::i32_shr_s);
          emit_mask_if_narrow(t);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::clz:
      case l2::Op::ctz: {
        const auto t = f.type(res[0]);
        emit_local_get(local_of(ops[0]));
        if (nd.op == l2::Op::clz) {
          emit_u8(t == l2::Type::i64 ? op::i64_clz : op::i32_clz);
        } else {
          emit_u8(t == l2::Type::i64 ? op::i64_ctz : op::i32_ctz);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::icmp: {
        const auto t = f.type(ops[0]);
        const auto pred = static_cast<ir::Pred>(imms[0]);
        const bool is_signed =
            (pred == ir::Pred::slt || pred == ir::Pred::sle || pred == ir::Pred::sgt || pred == ir::Pred::sge);
        const bool wide64 = (t == l2::Type::i64) || (t == l2::Type::ptr && is_64);
        if (is_signed && is_narrow_int(t)) {
          emit_sext_narrow_to_i32(t, local_of(ops[0]));
          emit_sext_narrow_to_i32(t, local_of(ops[1]));
        } else {
          emit_local_get(local_of(ops[0]));
          emit_local_get(local_of(ops[1]));
        }
        switch (pred) {
          case ir::Pred::eq: emit_u8(wide64 ? op::i64_eq : op::i32_eq); break;
          case ir::Pred::ne: emit_u8(wide64 ? op::i64_ne : op::i32_ne); break;
          case ir::Pred::slt: emit_u8(wide64 ? op::i64_lt_s : op::i32_lt_s); break;
          case ir::Pred::sle: emit_u8(wide64 ? op::i64_le_s : op::i32_le_s); break;
          case ir::Pred::sgt: emit_u8(wide64 ? op::i64_gt_s : op::i32_gt_s); break;
          case ir::Pred::sge: emit_u8(wide64 ? op::i64_ge_s : op::i32_ge_s); break;
          case ir::Pred::ult:
          case ir::Pred::lt: emit_u8(wide64 ? op::i64_lt_u : op::i32_lt_u); break;
          case ir::Pred::ule:
          case ir::Pred::le: emit_u8(wide64 ? op::i64_le_u : op::i32_le_u); break;
          case ir::Pred::ugt:
          case ir::Pred::gt: emit_u8(wide64 ? op::i64_gt_u : op::i32_gt_u); break;
          case ir::Pred::uge:
          case ir::Pred::ge: emit_u8(wide64 ? op::i64_ge_u : op::i32_ge_u); break;
          default: fail("unsupported icmp predicate in Wasm backend"); return;
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::select: {
        // Wasm select stack order: [val_if_true, val_if_false, cond] -> result.
        emit_local_get(local_of(ops[1]));
        emit_local_get(local_of(ops[2]));
        emit_local_get(local_of(ops[0]));
        emit_u8(op::select);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fadd:
      case l2::Op::fsub:
      case l2::Op::fmul:
      case l2::Op::fdiv: {
        const bool is_f64 = (f.type(res[0]) == l2::Type::f64);
        emit_local_get(local_of(ops[0]));
        emit_local_get(local_of(ops[1]));
        switch (nd.op) {
          case l2::Op::fadd: emit_u8(is_f64 ? op::f64_add : op::f32_add); break;
          case l2::Op::fsub: emit_u8(is_f64 ? op::f64_sub : op::f32_sub); break;
          case l2::Op::fmul: emit_u8(is_f64 ? op::f64_mul : op::f32_mul); break;
          case l2::Op::fdiv: emit_u8(is_f64 ? op::f64_div : op::f32_div); break;
          default: break;
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fneg:
      case l2::Op::fabs: {
        const bool is_f64 = (f.type(res[0]) == l2::Type::f64);
        emit_local_get(local_of(ops[0]));
        if (nd.op == l2::Op::fneg) {
          emit_u8(is_f64 ? op::f64_neg : op::f32_neg);
        } else {
          emit_u8(is_f64 ? op::f64_abs : op::f32_abs);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fcmp: {
        const bool is_f64 = (f.type(ops[0]) == l2::Type::f64);
        const auto pred = static_cast<ir::Pred>(imms[0]);
        emit_local_get(local_of(ops[0]));
        emit_local_get(local_of(ops[1]));
        switch (pred) {
          case ir::Pred::eq: emit_u8(is_f64 ? op::f64_eq : op::f32_eq); break;
          case ir::Pred::ne: emit_u8(is_f64 ? op::f64_ne : op::f32_ne); break;
          case ir::Pred::lt: emit_u8(is_f64 ? op::f64_lt : op::f32_lt); break;
          case ir::Pred::le: emit_u8(is_f64 ? op::f64_le : op::f32_le); break;
          case ir::Pred::gt: emit_u8(is_f64 ? op::f64_gt : op::f32_gt); break;
          case ir::Pred::ge: emit_u8(is_f64 ? op::f64_ge : op::f32_ge); break;
          default: fail("unsupported fcmp predicate in Wasm backend"); return;
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fpext: {
        emit_local_get(local_of(ops[0]));
        emit_u8(op::f64_promote_f32);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fptrunc: {
        emit_local_get(local_of(ops[0]));
        emit_u8(op::f32_demote_f64);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::fptosi:
      case l2::Op::fptoui: {
        const auto src_t = f.type(ops[0]);
        const auto dst_t = f.type(res[0]);
        const bool is_u = (nd.op == l2::Op::fptoui);
        const bool dst64 = (dst_t == l2::Type::i64);
        const bool src64 = (src_t == l2::Type::f64);
        const std::uint32_t sub_op =
            (dst64 ? 4u : 0u) + (src64 ? 2u : 0u) + (is_u ? 1u : 0u);
        emit_local_get(local_of(ops[0]));
        emit_u8(op::prefix_fc);
        emit_uleb32(sub_op);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::sitofp:
      case l2::Op::uitofp: {
        const auto src_t = f.type(ops[0]);
        const auto dst_t = f.type(res[0]);
        const bool is_u = (nd.op == l2::Op::uitofp);
        emit_local_get(local_of(ops[0]));
        if (dst_t == l2::Type::f32) {
          if (src_t == l2::Type::i64) {
            emit_u8(is_u ? op::f32_convert_i64_u : op::f32_convert_i64_s);
          } else {
            emit_u8(is_u ? op::f32_convert_i32_u : op::f32_convert_i32_s);
          }
        } else {
          if (src_t == l2::Type::i64) {
            emit_u8(is_u ? op::f64_convert_i64_u : op::f64_convert_i64_s);
          } else {
            emit_u8(is_u ? op::f64_convert_i32_u : op::f64_convert_i32_s);
          }
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::zext: {
        const auto dst_t = f.type(res[0]);
        emit_local_get(local_of(ops[0]));
        if (dst_t == l2::Type::i64) emit_u8(op::i64_extend_i32_u);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::sext: {
        const auto src_t = f.type(ops[0]);
        const auto dst_t = f.type(res[0]);
        emit_sext_narrow_to_i32(src_t, local_of(ops[0]));
        if (dst_t == l2::Type::i64) {
          emit_u8(op::i64_extend_i32_s);
        } else {
          // Under Strategy A, narrow-to-narrow sext (i1->i8, i1->i16, i8->i16) MUST mask.
          emit_mask_if_narrow(dst_t);
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::trunc: {
        const auto src_t = f.type(ops[0]);
        const auto dst_t = f.type(res[0]);
        emit_local_get(local_of(ops[0]));
        if (src_t == l2::Type::i64) emit_u8(op::i32_wrap_i64);
        emit_mask_if_narrow(dst_t);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::umulh: {
        // Exact 4x32-bit half-product expansion (zero overflow for all u64 pairs).
        const auto a = local_of(ops[0]);
        const auto b = local_of(ops[1]);
        const auto a_lo = umulh_locals[0];
        const auto a_hi = umulh_locals[1];
        const auto b_lo = umulh_locals[2];
        const auto b_hi = umulh_locals[3];
        const auto p0 = umulh_locals[4];
        const auto p1 = umulh_locals[5];
        const auto p2 = umulh_locals[6];
        constexpr std::int64_t mask32 = 0xFFFF'FFFFLL;

        // a_lo = a & 0xffffffff; a_hi = a >>> 32
        emit_local_get(a);
        emit_i64_const(mask32);
        emit_u8(op::i64_and);
        emit_local_set(a_lo);
        emit_local_get(a);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_local_set(a_hi);

        // b_lo = b & 0xffffffff; b_hi = b >>> 32
        emit_local_get(b);
        emit_i64_const(mask32);
        emit_u8(op::i64_and);
        emit_local_set(b_lo);
        emit_local_get(b);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_local_set(b_hi);

        // p0 = a_lo * b_lo; p1 = a_lo * b_hi; p2 = a_hi * b_lo
        emit_local_get(a_lo);
        emit_local_get(b_lo);
        emit_u8(op::i64_mul);
        emit_local_set(p0);
        emit_local_get(a_lo);
        emit_local_get(b_hi);
        emit_u8(op::i64_mul);
        emit_local_set(p1);
        emit_local_get(a_hi);
        emit_local_get(b_lo);
        emit_u8(op::i64_mul);
        emit_local_set(p2);

        // mid = (p0 >>> 32) + (p1 & 0xffffffff) + (p2 & 0xffffffff)  (reusing p0 for mid)
        emit_local_get(p0);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_local_get(p1);
        emit_i64_const(mask32);
        emit_u8(op::i64_and);
        emit_u8(op::i64_add);
        emit_local_get(p2);
        emit_i64_const(mask32);
        emit_u8(op::i64_and);
        emit_u8(op::i64_add);
        emit_local_set(p0);

        // res = (a_hi * b_hi) + (p1 >>> 32) + (p2 >>> 32) + (mid >>> 32)
        emit_local_get(a_hi);
        emit_local_get(b_hi);
        emit_u8(op::i64_mul);
        emit_local_get(p1);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_u8(op::i64_add);
        emit_local_get(p2);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_u8(op::i64_add);
        emit_local_get(p0);
        emit_i64_const(32);
        emit_u8(op::i64_shr_u);
        emit_u8(op::i64_add);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::ptradd: {
        emit_local_get(local_of(ops[0]));
        emit_local_get(local_of(ops[1]));
        emit_u8(is_64 ? op::i64_add : op::i32_add);
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::ptr2int:
      case l2::Op::int2ptr: {
        emit_local_get(local_of(ops[0]));
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::bitcast: {
        const auto src_t = f.type(ops[0]);
        const auto dst_t = f.type(res[0]);
        emit_local_get(local_of(ops[0]));
        if (src_t == l2::Type::f32 && dst_t == l2::Type::i32) {
          emit_u8(op::i32_reinterpret_f32);
        } else if (src_t == l2::Type::i32 && dst_t == l2::Type::f32) {
          emit_u8(op::f32_reinterpret_i32);
        } else if (src_t == l2::Type::f64 && dst_t == l2::Type::i64) {
          emit_u8(op::i64_reinterpret_f64);
        } else if (src_t == l2::Type::i64 && dst_t == l2::Type::f64) {
          emit_u8(op::f64_reinterpret_i64);
        } else {
          fail("unsupported bitcast types in Wasm backend");
          return;
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::load: {
        emit_load_value(f.type(res[0]), local_of(ops[1]));
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::store: {
        emit_local_get(local_of(ops[1]));
        emit_local_get(local_of(ops[2]));
        emit_store_op(f.type(ops[2]));
        break;
      }

      case l2::Op::atomic_load: {
        emit_load_value(f.type(res[1]), local_of(ops[1]));
        emit_local_set(local_of(res[1]));
        break;
      }

      case l2::Op::atomic_store: {
        emit_local_get(local_of(ops[1]));
        emit_local_get(local_of(ops[2]));
        emit_store_op(f.type(ops[2]));
        break;
      }

      case l2::Op::atomic_rmw: {
        const auto ptr_loc = local_of(ops[1]);
        const auto val_loc = local_of(ops[2]);
        const auto old_loc = local_of(res[1]);
        const auto t = f.type(res[1]);
        const bool wide64 = (t == l2::Type::i64);
        const auto rmw_op = static_cast<ir::Rmw>(imms[0]);

        // Load old value (unsigned -> Strategy A canonical).
        emit_load_value(t, ptr_loc);
        emit_local_set(old_loc);

        // Store updated value.
        emit_local_get(ptr_loc);
        if (rmw_op == ir::Rmw::xchg) {
          emit_local_get(val_loc);
        } else {
          emit_local_get(old_loc);
          emit_local_get(val_loc);
          switch (rmw_op) {
            case ir::Rmw::add: emit_u8(wide64 ? op::i64_add : op::i32_add); break;
            case ir::Rmw::sub: emit_u8(wide64 ? op::i64_sub : op::i32_sub); break;
            case ir::Rmw::and_: emit_u8(wide64 ? op::i64_and : op::i32_and); break;
            case ir::Rmw::or_: emit_u8(wide64 ? op::i64_or : op::i32_or); break;
            case ir::Rmw::xor_: emit_u8(wide64 ? op::i64_xor : op::i32_xor); break;
            default: fail("unsupported atomic_rmw op in Wasm backend"); return;
          }
        }
        emit_store_op(t);
        break;
      }

      case l2::Op::atomic_cmpxchg: {
        const auto ptr_loc = local_of(ops[1]);
        const auto exp_loc = local_of(ops[2]);
        const auto des_loc = local_of(ops[3]);
        const auto obs_loc = local_of(res[1]);
        const auto ok_loc = local_of(res[2]);
        const auto t = f.type(res[1]);
        const bool wide64 = (t == l2::Type::i64);

        // obs = load(ptr)
        emit_load_value(t, ptr_loc);
        emit_local_set(obs_loc);

        // ok = (obs == expected); if (ok) store(ptr, desired)  (MUST NOT store on failure!)
        emit_local_get(obs_loc);
        emit_local_get(exp_loc);
        emit_u8(wide64 ? op::i64_eq : op::i32_eq);
        emit_local_tee(ok_loc);
        emit_u8(op::if_);
        emit_u8(op::block_type_empty);
        emit_local_get(ptr_loc);
        emit_local_get(des_loc);
        emit_store_op(t);
        emit_u8(op::end);
        break;
      }

      case l2::Op::fence:
      case l2::Op::compiler_memory_barrier:
        // Single-threaded Wasm: no-op.
        break;

      case l2::Op::wasm_memory_size:
        mc.uses_memory = true;
        emit_u8(0x3F);  // memory.size
        emit_u8(0x00);  // memory 0
        emit_local_set(local_of(res[1]));
        break;

      case l2::Op::wasm_memory_grow:
        mc.uses_memory = true;
        emit_local_get(local_of(ops[1]));
        emit_u8(0x40);  // memory.grow
        emit_u8(0x00);  // memory 0
        emit_local_set(local_of(res[1]));
        break;

      case l2::Op::wasm_memory_copy:
        mc.uses_memory = true;
        mc.uses_bulk_memory = true;
        emit_local_get(local_of(ops[1]));  // dst
        emit_local_get(local_of(ops[2]));  // src
        emit_local_get(local_of(ops[3]));  // len
        emit_u8(0xFC);
        emit_u8(0x0A);  // memory.copy
        emit_u8(0x00);  // dst memory 0
        emit_u8(0x00);  // src memory 0
        break;

      case l2::Op::wasm_memory_fill:
        mc.uses_memory = true;
        mc.uses_bulk_memory = true;
        emit_local_get(local_of(ops[1]));  // dst
        emit_local_get(local_of(ops[2]));  // val (i32)
        emit_local_get(local_of(ops[3]));  // len
        emit_u8(0xFC);
        emit_u8(0x0B);  // memory.fill
        emit_u8(0x00);  // dst memory 0
        break;

      case l2::Op::wasm_fp_unary: {
        const auto rt = f.type(res[0]);
        const bool is_f64 = rt == l2::Type::f64;
        emit_local_get(local_of(ops[0]));
        switch (imms[0]) {
          case 0: emit_u8(is_f64 ? 0x9F : 0x91); break;  // sqrt
          case 1: emit_u8(is_f64 ? 0x9B : 0x8D); break;  // ceil
          case 2: emit_u8(is_f64 ? 0x9C : 0x8E); break;  // floor
          case 3: emit_u8(is_f64 ? 0x9D : 0x8F); break;  // trunc
          case 4: emit_u8(is_f64 ? 0x9E : 0x90); break;  // nearest
          default: fail("unknown wasm_fp_unary sub-op"); return;
        }
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::wasm_fp_copysign: {
        const auto rt = f.type(res[0]);
        emit_local_get(local_of(ops[0]));
        emit_local_get(local_of(ops[1]));
        emit_u8(rt == l2::Type::f64 ? 0xA6 : 0x98);  // f64.copysign / f32.copysign
        emit_local_set(local_of(res[0]));
        break;
      }

      case l2::Op::call: {
        const auto target = static_cast<ir::EntityId>(static_cast<std::uint32_t>(imms[0]));
        const auto sext_mask = imms[1];
        obj::wasm::func_type sig;
        for (std::size_t k = 0; k + 1 < ops.size(); ++k) {
          const auto arg = ops[k + 1];
          const auto at = f.type(arg);
          auto vt = to_val_type(at, mc.pointer_bytes);
          if (!vt) {
            fail(vt.error());
            return;
          }
          sig.params.push_back(*vt);
          emit_local_get(local_of(arg));
          if ((at == l2::Type::i8 || at == l2::Type::i16) && k < 64 && ((sext_mask >> k) & 1ULL) != 0) {
            emit_u8(at == l2::Type::i8 ? op::i32_extend8_s : op::i32_extend16_s);
          }
        }
        for (std::size_t r = 1; r < res.size(); ++r) {
          auto vt = to_val_type(f.type(res[r]), mc.pointer_bytes);
          if (!vt) {
            fail(vt.error());
            return;
          }
          sig.results.push_back(*vt);
        }
        record_callee_sig(target, sig);
        emit_u8(op::call);
        const auto off = static_cast<std::uint32_t>(mc.expr.size());
        mc.relocs.push_back({off, RelocKind::function_index_leb, target, 0, 0});
        obj::wasm::append_uleb32_padded5(mc.expr, 0);
        for (std::size_t r = res.size(); r-- > 1;) {
          emit_mask_if_narrow(f.type(res[r]));
          emit_local_set(local_of(res[r]));
        }
        break;
      }

      case l2::Op::call_ind: {
        mc.uses_indirect_table = true;
        const auto sext_mask = imms[0];
        obj::wasm::func_type sig;
        for (std::size_t k = 0; k + 2 < ops.size(); ++k) {
          const auto arg = ops[k + 2];
          const auto at = f.type(arg);
          auto vt = to_val_type(at, mc.pointer_bytes);
          if (!vt) {
            fail(vt.error());
            return;
          }
          sig.params.push_back(*vt);
          emit_local_get(local_of(arg));
          if ((at == l2::Type::i8 || at == l2::Type::i16) && k < 64 && ((sext_mask >> k) & 1ULL) != 0) {
            emit_u8(at == l2::Type::i8 ? op::i32_extend8_s : op::i32_extend16_s);
          }
        }
        for (std::size_t r = 1; r < res.size(); ++r) {
          auto vt = to_val_type(f.type(res[r]), mc.pointer_bytes);
          if (!vt) {
            fail(vt.error());
            return;
          }
          sig.results.push_back(*vt);
        }
        const auto type_idx = intern_call_type(sig);
        // Push callee table index LAST (type P: i32 on wasm32, i64 on wasm64 table64).
        emit_local_get(local_of(ops[1]));
        emit_u8(op::call_indirect);
        const auto type_off = static_cast<std::uint32_t>(mc.expr.size());
        mc.relocs.push_back({type_off, RelocKind::type_index_leb, ir::EntityId::none, 0, type_idx});
        obj::wasm::append_uleb32_padded5(mc.expr, 0);
        const auto tbl_off = static_cast<std::uint32_t>(mc.expr.size());
        mc.relocs.push_back({tbl_off, RelocKind::table_number_leb, ir::EntityId::none, 0, 0});
        obj::wasm::append_uleb32_padded5(mc.expr, 0);
        for (std::size_t r = res.size(); r-- > 1;) {
          emit_mask_if_narrow(f.type(res[r]));
          emit_local_set(local_of(res[r]));
        }
        break;
      }

      default:
        fail(std::format("unsupported L2 op '{}' in Wasm backend", l2::info(nd.op).name));
        break;
    }
  }

  void emit_non_terminator_nodes(std::uint32_t b) {
    const auto blk = ir::BlockId(b);
    const auto term = f.terminator(blk);
    for (const auto nid : f.nodes_of(blk)) {
      if (nid == term) break;
      annotations::push_code_origin(mc.origins, static_cast<std::uint32_t>(mc.expr.size()), ir::raw(nid));
      emit_node(nid);
      if (failed()) return;
    }
    annotations::push_code_origin(mc.origins, static_cast<std::uint32_t>(mc.expr.size()), ir::raw(term));
  }

  // ---- Reducible CFG emission (Ramsey's dominator-tree structurer) ----
  void emit_reducible_edge(std::uint32_t src_b, const ir::Succ& s) {
    emit_edge_moves(s);
    if (failed()) return;
    const auto target = ir::raw(s.target);
    if (cfg.dominates(target, src_b)) {
      const auto depth = find_label_depth(target, LabelKind::loop);
      if (!depth) {
        fail("internal CFG error: missing loop label for back-edge");
        return;
      }
      emit_u8(op::br);
      emit_uleb32(*depth);
      top_level_terminated = false;
    } else if (cfg.is_merge[target]) {
      const auto depth = find_label_depth(target, LabelKind::block);
      if (!depth) {
        fail("internal CFG error: missing block label for merge target");
        return;
      }
      emit_u8(op::br);
      emit_uleb32(*depth);
      top_level_terminated = false;
    } else {
      emit_reducible_tree(target);
    }
  }

  void emit_reducible_block_body(std::uint32_t b) {
    emit_non_terminator_nodes(b);
    if (failed()) return;

    const auto term = f.terminator(ir::BlockId(b));
    const auto& nd = f.node(term);
    const auto ops = f.operands_of(term);
    const auto succs = f.succs_of(term);

    switch (nd.op) {
      case l2::Op::br:
        emit_reducible_edge(b, succs[0]);
        break;

      case l2::Op::cond_br:
        emit_local_get(local_of(ops[0]));
        emit_u8(op::if_);
        emit_u8(op::block_type_empty);
        label_stack.push_back({LabelKind::if_, detail::invalid_index});
        emit_reducible_edge(b, succs[0]);
        if (failed()) return;
        emit_u8(op::else_);
        emit_reducible_edge(b, succs[1]);
        if (failed()) return;
        label_stack.pop_back();
        emit_u8(op::end);
        top_level_terminated = false;
        break;

      case l2::Op::ret:
        emit_epilogue();
        for (std::size_t i = 1; i < ops.size(); ++i) emit_local_get(local_of(ops[i]));
        emit_u8(op::return_);
        top_level_terminated = label_stack.empty();
        break;

      case l2::Op::unreachable:
        emit_u8(op::unreachable);
        top_level_terminated = label_stack.empty();
        break;

      default:
        fail(std::format("unsupported terminator '{}' in Wasm backend", l2::info(nd.op).name));
        break;
    }
  }

  void emit_reducible_tree(std::uint32_t b) {
    const auto& out_merges = cfg.outside_merges[b];
    const auto& in_merges = cfg.inside_merges[b];

    // Open `block` labels for outside merges (largest RPO outermost, smallest innermost).
    for (std::size_t i = out_merges.size(); i-- > 0;) {
      emit_u8(op::block);
      emit_u8(op::block_type_empty);
      label_stack.push_back({LabelKind::block, out_merges[i]});
    }

    if (cfg.is_loop_header[b]) {
      emit_u8(op::loop);
      emit_u8(op::block_type_empty);
      label_stack.push_back({LabelKind::loop, b});

      for (std::size_t i = in_merges.size(); i-- > 0;) {
        emit_u8(op::block);
        emit_u8(op::block_type_empty);
        label_stack.push_back({LabelKind::block, in_merges[i]});
      }

      emit_reducible_block_body(b);
      if (failed()) return;

      for (const std::uint32_t m : in_merges) {
        if (label_stack.empty() || label_stack.back().kind != LabelKind::block ||
            label_stack.back().target != m) {
          fail("internal CFG error: inside merge label stack mismatch");
          return;
        }
        label_stack.pop_back();
        emit_u8(op::end);
        top_level_terminated = false;
        emit_reducible_tree(m);
        if (failed()) return;
      }

      if (label_stack.empty() || label_stack.back().kind != LabelKind::loop ||
          label_stack.back().target != b) {
        fail("internal CFG error: loop label stack mismatch");
        return;
      }
      label_stack.pop_back();
      emit_u8(op::end);
      top_level_terminated = false;
    } else {
      emit_reducible_block_body(b);
      if (failed()) return;
    }

    for (const std::uint32_t m : out_merges) {
      if (label_stack.empty() || label_stack.back().kind != LabelKind::block ||
          label_stack.back().target != m) {
        fail("internal CFG error: outside merge label stack mismatch");
        return;
      }
      label_stack.pop_back();
      emit_u8(op::end);
      top_level_terminated = false;
      emit_reducible_tree(m);
      if (failed()) return;
    }
  }

  // ---- Irreducible CFG emission (br_table state-machine dispatcher) ----
  void emit_irreducible_dispatcher() {
    const auto m = static_cast<std::uint32_t>(cfg.rpo.size());
    // Note: $pc is a non-param i32 local, so Wasm zero-initializes it to 0 == rpo_index[BlockId(0)].
    emit_u8(op::loop);
    emit_u8(op::block_type_empty);
    label_stack.push_back({LabelKind::loop, detail::invalid_index});

    for (std::uint32_t k = m; k-- > 0;) {
      emit_u8(op::block);
      emit_u8(op::block_type_empty);
      label_stack.push_back({LabelKind::block, k});
    }

    // br_table 0 1 ... (m-1) (m-1)
    emit_local_get(pc_local);
    emit_u8(op::br_table);
    emit_uleb32(m);
    for (std::uint32_t k = 0; k < m; ++k) emit_uleb32(k);
    emit_uleb32(m - 1);

    auto emit_dispatch_jump = [&](const ir::Succ& s, std::uint32_t dispatch_depth) {
      emit_edge_moves(s);
      if (failed()) return;
      const auto next_state = cfg.rpo_index[ir::raw(s.target)];
      if (next_state == detail::invalid_index) {
        fail("internal CFG error: branch to unreachable block in irreducible dispatcher");
        return;
      }
      emit_i32_const(static_cast<std::int32_t>(next_state));
      emit_local_set(pc_local);
      emit_u8(op::br);
      emit_uleb32(dispatch_depth);
    };

    for (std::uint32_t k = 0; k < m; ++k) {
      label_stack.pop_back();
      emit_u8(op::end);

      const std::uint32_t b = cfg.rpo[k];
      emit_non_terminator_nodes(b);
      if (failed()) return;

      const auto term = f.terminator(ir::BlockId(b));
      const auto& nd = f.node(term);
      const auto ops = f.operands_of(term);
      const auto succs = f.succs_of(term);
      const std::uint32_t depth_to_dispatch = m - 1 - k;

      switch (nd.op) {
        case l2::Op::br:
          emit_dispatch_jump(succs[0], depth_to_dispatch);
          break;

        case l2::Op::cond_br:
          emit_local_get(local_of(ops[0]));
          emit_u8(op::if_);
          emit_u8(op::block_type_empty);
          emit_dispatch_jump(succs[0], depth_to_dispatch + 1);
          if (failed()) return;
          emit_u8(op::else_);
          emit_dispatch_jump(succs[1], depth_to_dispatch + 1);
          if (failed()) return;
          emit_u8(op::end);
          break;

        case l2::Op::ret:
          emit_epilogue();
          for (std::size_t i = 1; i < ops.size(); ++i) emit_local_get(local_of(ops[i]));
          emit_u8(op::return_);
          break;

        case l2::Op::unreachable:
          emit_u8(op::unreachable);
          break;

        default:
          fail(std::format("unsupported terminator '{}' in Wasm backend", l2::info(nd.op).name));
          return;
      }
      if (failed()) return;
    }

    label_stack.pop_back();
    emit_u8(op::end);  // end of loop $dispatch
    top_level_terminated = false;
  }

  std::expected<MachineCode, std::string> run() {
    // 1. Validate all types and ops up front (including in unreachable blocks).
    for (const auto t : f.results) {
      auto vt = to_val_type(t, mc.pointer_bytes);
      if (!vt) return std::unexpected(vt.error());
      mc.signature.results.push_back(*vt);
    }

    for (const auto& v : f.values) {
      if (v.type == l2::Type::state) continue;
      auto vt = to_val_type(v.type, mc.pointer_bytes);
      if (!vt) return std::unexpected(vt.error());
    }

    bool needs_umulh = false;
    for (std::uint32_t bi = 0; bi < f.blocks.size(); ++bi) {
      const bool reachable = cfg.rpo_index[bi] != detail::invalid_index;
      for (const auto nid : f.nodes_of(ir::BlockId(bi))) {
        const auto& nd = f.node(nid);
        switch (nd.op) {
          case l2::Op::pair:
          case l2::Op::high:
          case l2::Op::va_start:
          case l2::Op::va_arg:
          case l2::Op::invoke:
          case l2::Op::invoke_cleanup:
          case l2::Op::unwind_br:
          case l2::Op::int3:
            return std::unexpected(
                std::format("L2 op '{}' is not supported by the WebAssembly backend", l2::info(nd.op).name));
          case l2::Op::call_ind: {
            const auto ops = f.operands_of(nid);
            if (ops.size() < 2 || f.type(ops[1]) != l2::Type::ptr) {
              return std::unexpected("call_ind callee operand must have ptr type");
            }
            break;
          }
          case l2::Op::alloca: {
            const auto imms = f.imms_of(nid);
            const auto al = imms[1];
            if (al != 0 && !std::has_single_bit(al)) {
              return std::unexpected("alloca alignment must be zero or a power of two");
            }
            break;
          }
          case l2::Op::umulh:
            if (reachable) needs_umulh = true;
            break;
          case l2::Op::fpext: {
            const auto ops = f.operands_of(nid);
            if (f.type(ops[0]) != l2::Type::f32 || f.type(f.result(nid, 0)) != l2::Type::f64) {
              return std::unexpected("Wasm fpext only supports f32 -> f64");
            }
            break;
          }
          case l2::Op::fptrunc: {
            const auto ops = f.operands_of(nid);
            if (f.type(ops[0]) != l2::Type::f64 || f.type(f.result(nid, 0)) != l2::Type::f32) {
              return std::unexpected("Wasm fptrunc only supports f64 -> f32");
            }
            break;
          }
          default: break;
        }
      }
    }

    // 2. Collect static shadow stack frame layout across all reachable Op::alloca nodes.
    const std::uint64_t max_alloca_align = is_64 ? 0x4000'0000'0000'0000ULL : 0x4000'0000ULL;
    const std::uint64_t max_frame_size = is_64 ? 0x7FFF'FFFF'FFFF'FFFFULL : 0x7FFF'FFFFULL;
    alloca_offset.assign(f.nodes.size(), 0);
    std::uint64_t cursor = 0;
    for (const std::uint32_t bi : cfg.rpo) {
      for (const auto nid : f.nodes_of(ir::BlockId(bi))) {
        if (f.node(nid).op != l2::Op::alloca) continue;
        has_alloca = true;
        const auto imms = f.imms_of(nid);
        const auto sz = std::max<std::uint64_t>(imms[0], 1);
        const auto al = std::max<std::uint64_t>(imms[1], 1);
        if (al > max_alloca_align) {
          return std::unexpected(
              is_64 ? "alloca alignment exceeds wasm64 address range" : "alloca alignment exceeds wasm32 address range");
        }
        max_align = std::max(max_align, al);
        const auto off = align_up(cursor, al);
        if (off < cursor || off + sz < off || off + sz > max_frame_size) {
          return std::unexpected("shadow stack frame size overflow");
        }
        alloca_offset[ir::raw(nid)] = off;
        cursor = off + sz;
      }
    }
    if (has_alloca) {
      frame_size = align_up(cursor, max_align);
      if (frame_size < cursor || frame_size > max_frame_size) {
        return std::unexpected("shadow stack frame size exceeds target limit");
      }
      mc.uses_stack_pointer = true;
      mc.uses_memory = true;
    }

    // 3. Allocate parameter locals and non-parameter locals with provably sound strictly
    // block-local dead-local reuse:
    // - Entry parameters get fixed locals 0..P-1 and are never reused.
    // - Non-entry block parameters and any value used outside its defining block get dedicated
    //   permanent locals and are never reused.
    // - A non-parameter value whose uses occur exclusively within its defining block `def_b` is
    //   live strictly over the closed node interval `[def_node, last_use_node]` inside `def_b`
    //   (L2 SSA guarantees `def_node < use_node` for operands and `def_node <= term_node` for
    //   terminator edge arguments). Its local is drawn from a per-type block-local pool reset at
    //   each block boundary, and released only AFTER all results of `last_use_node` have been
    //   allocated (preventing operand/result aliasing within multi-result or complex nodes).
    val_local.assign(f.values.size(), detail::invalid_index);
    std::uint32_t next_local = 0;
    std::vector<std::pair<std::uint32_t, l2::Type>> narrow_entry_params;

    for (const auto v : f.params_of(ir::BlockId(0))) {
      const auto t = f.type(v);
      if (t == l2::Type::state) continue;
      auto vt = to_val_type(t, mc.pointer_bytes);
      if (!vt) return std::unexpected(vt.error());
      const auto loc = next_local++;
      val_local[ir::raw(v)] = loc;
      mc.signature.params.push_back(*vt);
      if (is_narrow_int(t)) narrow_entry_params.emplace_back(loc, t);
    }

    std::vector<obj::wasm::val_type> local_types;
    auto alloc_local = [&](obj::wasm::val_type vt) -> std::uint32_t {
      const auto loc = next_local++;
      local_types.push_back(vt);
      return loc;
    };

    auto val_type_bucket = [](obj::wasm::val_type vt) -> std::uint8_t {
      switch (vt.kind) {
        case obj::wasm::val_kind::i32: return 0;
        case obj::wasm::val_kind::i64: return 1;
        case obj::wasm::val_kind::f32: return 2;
        case obj::wasm::val_kind::f64: return 3;
        default: return 4;
      }
    };

    // Compute defining block and cross-block/last-use facts across ALL blocks (conservatively
    // including unreachable blocks when marking cross-block uses).
    std::vector<std::uint32_t> def_block(f.values.size(), detail::invalid_index);
    std::vector<std::uint32_t> last_use_node(f.values.size(), 0);
    std::vector<std::uint8_t> cross_block(f.values.size(), 0);
    std::vector<std::uint8_t> val_bucket(f.values.size(), 4);

    for (std::uint32_t vi = 0; vi < f.values.size(); ++vi) {
      const auto& val = f.values[vi];
      if (val.type == l2::Type::state) continue;
      auto vt = to_val_type(val.type, mc.pointer_bytes);
      if (!vt) return std::unexpected(vt.error());
      val_bucket[vi] = val_type_bucket(*vt);
      if (val.param) {
        cross_block[vi] = 1;
        def_block[vi] = val.def;
      } else {
        const auto dn = val.def;
        def_block[vi] = f.node(ir::NodeId(dn)).block;
        last_use_node[vi] = dn;
      }
    }

    auto note_use = [&](ir::ValueId u, std::uint32_t use_block, std::uint32_t use_node) {
      const auto ui = ir::raw(u);
      if (f.values[ui].type == l2::Type::state) return;
      if (cross_block[ui]) return;
      if (def_block[ui] != use_block) {
        cross_block[ui] = 1;
        return;
      }
      if (use_node > last_use_node[ui]) last_use_node[ui] = use_node;
    };

    for (std::uint32_t bi = 0; bi < f.blocks.size(); ++bi) {
      for (const auto nid : f.nodes_of(ir::BlockId(bi))) {
        const auto ni = ir::raw(nid);
        for (const auto u : f.operands_of(nid)) note_use(u, bi, ni);
        for (const auto& s : f.succs_of(nid)) {
          for (const auto u : f.args_of(s)) note_use(u, bi, ni);
        }
      }
    }

    std::array<std::vector<std::uint32_t>, 4> all_block_locals{};
    std::array<std::vector<std::uint32_t>, 4> free_pool{};
    std::vector<std::uint8_t> freed(f.values.size(), 0);

    for (const std::uint32_t bi : cfg.rpo) {
      const auto blk = ir::BlockId(bi);
      if (bi != 0) {
        for (const auto p : f.params_of(blk)) {
          const auto pi = ir::raw(p);
          const auto t = f.type(p);
          if (t == l2::Type::state) continue;
          auto vt = to_val_type(t, mc.pointer_bytes);
          if (!vt) return std::unexpected(vt.error());
          val_local[pi] = alloc_local(*vt);
        }
      }

      // Every strictly block-local value from prior blocks is dead here; all pooled locals are free.
      for (std::size_t k = 0; k < 4; ++k) free_pool[k] = all_block_locals[k];

      for (const auto nid : f.nodes_of(blk)) {
        const auto ni = ir::raw(nid);
        const auto& nd = f.node(nid);

        for (std::uint32_t r = 0; r < nd.nres; ++r) {
          const auto vi = nd.res0 + r;
          const auto t = f.values[vi].type;
          if (t == l2::Type::state) continue;
          auto vt = to_val_type(t, mc.pointer_bytes);
          if (!vt) return std::unexpected(vt.error());
          const auto bucket = val_bucket[vi];
          if (cross_block[vi] || bucket >= 4) {
            val_local[vi] = alloc_local(*vt);
          } else if (!free_pool[bucket].empty()) {
            val_local[vi] = free_pool[bucket].back();
            free_pool[bucket].pop_back();
          } else {
            const auto loc = alloc_local(*vt);
            all_block_locals[bucket].push_back(loc);
            val_local[vi] = loc;
          }
        }

        auto maybe_free = [&](ir::ValueId u) {
          const auto ui = ir::raw(u);
          if (f.values[ui].type == l2::Type::state) return;
          if (cross_block[ui] || freed[ui]) return;
          if (last_use_node[ui] != ni) return;
          const auto loc = val_local[ui];
          const auto bucket = val_bucket[ui];
          if (loc == detail::invalid_index || bucket >= 4) return;
          freed[ui] = 1;
          free_pool[bucket].push_back(loc);
        };
        for (const auto u : f.operands_of(nid)) maybe_free(u);
        for (const auto& s : f.succs_of(nid)) {
          for (const auto u : f.args_of(s)) maybe_free(u);
        }
        for (std::uint32_t r = 0; r < nd.nres; ++r) maybe_free(ir::ValueId(nd.res0 + r));
      }
    }

    const auto ptr_vt = is_64 ? obj::wasm::val_type::i64() : obj::wasm::val_type::i32();
    if (has_alloca) {
      fp_local = alloc_local(ptr_vt);
      if (max_align > 16) saved_sp_local = alloc_local(ptr_vt);
    }
    if (!cfg.reducible) pc_local = alloc_local(obj::wasm::val_type::i32());
    if (needs_umulh) {
      for (auto& loc : umulh_locals) loc = alloc_local(obj::wasm::val_type::i64());
    }

    // Group non-parameter locals into RLE runs.
    for (const auto vt : local_types) {
      if (!mc.locals.empty() && mc.locals.back().type == vt) {
        ++mc.locals.back().count;
      } else {
        mc.locals.push_back({1u, vt});
      }
    }

    // 4. Emit prologue: narrow entry parameter canonicalization (Strategy A) + shadow stack frame.
    for (const auto& [loc, t] : narrow_entry_params) {
      emit_local_get(loc);
      emit_i32_const(static_cast<std::int32_t>(narrow_mask(t)));
      emit_u8(op::i32_and);
      emit_local_set(loc);
    }

    if (has_alloca) {
      if (max_align <= 16) {
        emit_sp_global_get();
        emit_ptr_const(static_cast<std::int64_t>(frame_size));
        emit_u8(is_64 ? op::i64_sub : op::i32_sub);
        emit_local_tee(fp_local);
        emit_sp_global_set();
      } else {
        emit_sp_global_get();
        emit_local_tee(saved_sp_local);
        emit_ptr_const(static_cast<std::int64_t>(frame_size));
        emit_u8(is_64 ? op::i64_sub : op::i32_sub);
        emit_ptr_const(static_cast<std::int64_t>(0ULL - max_align));
        emit_u8(is_64 ? op::i64_and : op::i32_and);
        emit_local_tee(fp_local);
        emit_sp_global_set();
      }
    }

    // 5. Emit structured CFG body.
    if (cfg.reducible) {
      emit_reducible_tree(0);
    } else {
      emit_irreducible_dispatcher();
    }
    if (failed()) return std::unexpected(std::move(error));
    if (!label_stack.empty()) {
      return std::unexpected("internal CFG error: unclosed control labels at function end");
    }

    // 6. Ensure Wasm stack-type validity at function end, then emit closing `end` (0x0B).
    if (!top_level_terminated) emit_u8(op::unreachable);
    emit_u8(op::end);

    return std::move(mc);
  }
};

std::string_view val_type_name(obj::wasm::val_type vt) noexcept {
  switch (vt.kind) {
    case obj::wasm::val_kind::i32: return "i32";
    case obj::wasm::val_kind::i64: return "i64";
    case obj::wasm::val_kind::f32: return "f32";
    case obj::wasm::val_kind::f64: return "f64";
    case obj::wasm::val_kind::v128: return "v128";
    case obj::wasm::val_kind::funcref: return "funcref";
    case obj::wasm::val_kind::externref: return "externref";
    default: return "ref";
  }
}

std::string_view reloc_kind_name(RelocKind k) noexcept {
  switch (k) {
    case RelocKind::function_index_leb: return "R_WASM_FUNCTION_INDEX_LEB";
    case RelocKind::table_index_sleb: return "R_WASM_TABLE_INDEX_SLEB";
    case RelocKind::table_index_sleb64: return "R_WASM_TABLE_INDEX_SLEB64";
    case RelocKind::memory_addr_sleb: return "R_WASM_MEMORY_ADDR_SLEB";
    case RelocKind::memory_addr_sleb64: return "R_WASM_MEMORY_ADDR_SLEB64";
    case RelocKind::type_index_leb: return "R_WASM_TYPE_INDEX_LEB";
    case RelocKind::table_number_leb: return "R_WASM_TABLE_NUMBER_LEB";
    case RelocKind::global_index_leb: return "R_WASM_GLOBAL_INDEX_LEB";
  }
  return "R_WASM_UNKNOWN";
}

}  // namespace

std::expected<MachineCode, std::string> compile_function(const l2::Function& body) {
  if (auto v = l2::verify(body); !v) return std::unexpected(std::move(v.error()));
  if (body.pointer_bytes != 4 && body.pointer_bytes != 8) {
    return std::unexpected(std::format("unsupported Wasm pointer_bytes {}", body.pointer_bytes));
  }
  if (!std::ranges::is_sorted(body.function_symbols)) {
    return std::unexpected("function_symbols must be sorted in ascending EntityId order");
  }
  const auto cfg = detail::analyze_cfg(body);
  Emitter emitter(body, cfg);
  return emitter.run();
}

std::string disassemble(const MachineCode& m, const std::function<std::string(ir::EntityId)>& name,
                        std::vector<annotations::RecordedSpan>* spans) {
  std::string out;
  annotations::SpanTracker tracker;
  annotations::TextSpan hspan;
  if (spans) hspan = tracker.mark_begin(out);
  out += std::format("wasm{} (", m.pointer_bytes == 8 ? 64 : 32);
  for (std::size_t i = 0; i < m.signature.params.size(); ++i) {
    if (i != 0) out += ", ";
    out += val_type_name(m.signature.params[i]);
  }
  out += ") -> (";
  for (std::size_t i = 0; i < m.signature.results.size(); ++i) {
    if (i != 0) out += ", ";
    out += val_type_name(m.signature.results[i]);
  }
  out += ")";
  if (spans) {
    tracker.mark_end(hspan, out, out.size());
    spans->push_back({hspan, annotations::NodeKind::func, 0, 0, static_cast<std::uint32_t>(m.expr.size())});
  }
  out += "\n";

  if (!m.locals.empty()) {
    out += "  locals:";
    for (const auto& l : m.locals) {
      out += std::format(" {}x{}", l.count, val_type_name(l.type));
    }
    out += '\n';
  }

  out += std::format("  bytes: {} (sp={}, table={}, mem={}, bulk={})\n", m.expr.size(),
                     m.uses_stack_pointer, m.uses_indirect_table, m.uses_memory, m.uses_bulk_memory);

  for (std::uint32_t ri = 0; ri < m.relocs.size(); ++ri) {
    const auto& r = m.relocs[ri];
    annotations::TextSpan rspan;
    if (spans) rspan = tracker.mark_begin(out);
    std::string sym_label;
    if (r.kind == RelocKind::type_index_leb) {
      sym_label = std::format("type#{}", r.type_index);
    } else if (r.kind == RelocKind::global_index_leb && r.target == ir::EntityId::none) {
      sym_label = "env.__stack_pointer";
    } else if (r.kind == RelocKind::table_number_leb && r.target == ir::EntityId::none) {
      sym_label = "env.__indirect_function_table";
    } else if (r.target != ir::EntityId::none && name) {
      sym_label = name(r.target);
    } else {
      sym_label = std::format("entity#{}", static_cast<std::uint32_t>(r.target));
    }
    if (r.addend != 0) {
      out += std::format("  reloc +0x{:x} {} {} {:+}", r.offset, reloc_kind_name(r.kind), sym_label, r.addend);
    } else {
      out += std::format("  reloc +0x{:x} {} {}", r.offset, reloc_kind_name(r.kind), sym_label);
    }
    if (spans) {
      tracker.mark_end(rspan, out, out.size());
      spans->push_back({rspan, annotations::NodeKind::directive, ri, r.offset, r.offset});
    }
    out += '\n';
  }
  return out;
}

}  // namespace ycxx::wasm
