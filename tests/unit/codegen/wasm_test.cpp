// Unit tests and oracle generator for ycxx.target.wasm (wasm32 & wasm64 codegen + assembly, #2670).
import std;
import ycxx.engine;
import ycxx.hash;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.link.wasm;
import ycxx.obj;
import ycxx.obj.wasm;
import ycxx.target.wasm;
import ycxx.unit;

namespace engine = ycxx::engine;
namespace ir = ycxx::ir;
namespace l2 = ycxx::l2;
namespace link_wasm = ycxx::link::wasm;
namespace obj = ycxx::obj;
namespace wasm = ycxx::wasm;
using ycxx::unit::check;

namespace {

// P2996 reflection, hashing, serialization, and equality compliance checks.
static_assert(std::movable<wasm::MachineCode>);
static_assert(std::equality_comparable<wasm::MachineCode>);
static_assert(ycxx::fingerprintable<wasm::MachineCode>);
static_assert(engine::serializable<wasm::MachineCode>);

constexpr ir::EntityId eid(std::uint32_t n) { return static_cast<ir::EntityId>(n); }
std::span<const ir::ValueId> one(const ir::ValueId& v) { return {&v, 1}; }

// Entity ID table for the core test unit.
namespace ent {
inline constexpr auto arith_i32 = eid(1);
inline constexpr auto arith_i64 = eid(2);
inline constexpr auto narrow_ops = eid(3);
inline constexpr auto test_umulh = eid(4);
inline constexpr auto test_fp = eid(5);
inline constexpr auto cfg_diamond = eid(6);
inline constexpr auto cfg_nested_loop = eid(7);
inline constexpr auto cfg_cyclic_swap = eid(8);
inline constexpr auto cfg_same_target = eid(9);
inline constexpr auto cfg_irreducible = eid(10);
inline constexpr auto cfg_trap_nonvoid = eid(11);
inline constexpr auto stack_helper = eid(12);
inline constexpr auto stack_align64 = eid(13);
inline constexpr auto recv_i32 = eid(14);
inline constexpr auto call_sext_check = eid(15);
inline constexpr auto ind_fn_a = eid(16);
inline constexpr auto ind_fn_b = eid(17);
inline constexpr auto indirect_dispatch = eid(18);
inline constexpr auto data_and_bss = eid(19);
inline constexpr auto run_atomics = eid(20);
inline constexpr auto ctor_p65535 = eid(21);
inline constexpr auto ctor_p101 = eid(22);
inline constexpr auto ctor_p200 = eid(23);
inline constexpr auto wasm_call_ctors = eid(24);
inline constexpr auto run_ctors_check = eid(25);
inline constexpr auto custom_orig = eid(26);
inline constexpr auto cfg_merge_loop_header = eid(27);
inline constexpr auto call_own_aliases = eid(28);
inline constexpr auto ref_custom_export = eid(29);
inline constexpr auto ref_aliased_fn = eid(30);
inline constexpr auto loc_ctor_c1 = eid(31);
inline constexpr auto ref_loc_ctor_c2 = eid(32);
inline constexpr auto loc_export_same = eid(33);
inline constexpr auto loc_export_diff = eid(34);

inline constexpr auto g_data_arr = eid(100);
inline constexpr auto g_rodata_str = eid(101);
inline constexpr auto g_bss_counter = eid(102);
inline constexpr auto g_ptr_to_arr1 = eid(103);
inline constexpr auto g_fn_ptr_b = eid(104);
inline constexpr auto g_ctor_trace = eid(105);
inline constexpr auto g_atomic_buf = eid(106);
inline constexpr auto g_exp_data_orig = eid(107);
inline constexpr auto ref_exp_data_pub = eid(108);
inline constexpr auto g_fn_ptr_alias = eid(109);
inline constexpr auto g_fn_ptr_loc_c2 = eid(110);
inline constexpr auto g_ptr_to_exp_data = eid(111);
inline constexpr auto g_loc_data_same = eid(112);
inline constexpr auto g_loc_data_diff = eid(113);
}  // namespace ent

// ---- 1. arith_i32(a, b) -> i32 ----
l2::Function make_arith_i32(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type params[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(params);
  const auto st = b.param(bb0, 0), x = b.param(bb0, 1), y = b.param(bb0, 2);
  const auto c3 = b.value(l2::Op::const_, l2::Type::i32, {}, {3});
  const auto c1 = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
  const auto c2 = b.value(l2::Op::const_, l2::Type::i32, {}, {2});
  const auto v_add = b.value(l2::Op::add, l2::Type::i32, {x, y});
  const auto v_sub = b.value(l2::Op::sub, l2::Type::i32, {x, y});
  const auto v_mul = b.value(l2::Op::mul, l2::Type::i32, {v_add, c3});
  const auto v_neg = b.value(l2::Op::neg, l2::Type::i32, {v_sub});
  const auto v_sdiv = b.value(l2::Op::sdiv, l2::Type::i32, {v_neg, c2});
  const auto v_srem = b.value(l2::Op::srem, l2::Type::i32, {v_neg, c3});
  const auto v_udiv = b.value(l2::Op::udiv, l2::Type::i32, {x, c2});
  const auto v_urem = b.value(l2::Op::urem, l2::Type::i32, {x, c3});
  const auto v_shl = b.value(l2::Op::shl, l2::Type::i32, {y, c2});
  const auto v_lshr = b.value(l2::Op::lshr, l2::Type::i32, {v_shl, c1});
  const auto v_ashr = b.value(l2::Op::ashr, l2::Type::i32, {v_neg, c1});
  const auto v_and = b.value(l2::Op::and_, l2::Type::i32, {v_mul, v_shl});
  const auto v_or = b.value(l2::Op::or_, l2::Type::i32, {v_and, v_lshr});
  const auto v_xor = b.value(l2::Op::xor_, l2::Type::i32, {v_or, v_ashr});
  const auto v_clz = b.value(l2::Op::clz, l2::Type::i32, {x});
  const auto v_ctz = b.value(l2::Op::ctz, l2::Type::i32, {y});
  const auto cmp_gt = b.value(l2::Op::icmp, l2::Type::i1, {x, y}, {static_cast<std::uint64_t>(ir::Pred::sgt)});
  const auto cmp_ult = b.value(l2::Op::icmp, l2::Type::i1, {y, x}, {static_cast<std::uint64_t>(ir::Pred::ult)});
  const auto sel1 = b.value(l2::Op::select, l2::Type::i32, {cmp_gt, v_sdiv, v_srem});
  const auto sel2 = b.value(l2::Op::select, l2::Type::i32, {cmp_ult, v_udiv, v_urem});
  auto acc = b.value(l2::Op::add, l2::Type::i32, {v_xor, v_clz});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, v_ctz});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, sel1});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, sel2});
  const ir::ValueId rops[] = {st, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 2. arith_i64(a, b) -> i64 ----
l2::Function make_arith_i64(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type params[] = {l2::Type::state, l2::Type::i64, l2::Type::i64};
  const auto bb0 = b.begin_block(params);
  const auto st = b.param(bb0, 0), a = b.param(bb0, 1), c = b.param(bb0, 2);
  const auto v_clz = b.value(l2::Op::clz, l2::Type::i64, {a});
  const auto v_ctz = b.value(l2::Op::ctz, l2::Type::i64, {c});
  const auto v_sub = b.value(l2::Op::sub, l2::Type::i64, {a, c});
  const auto cmp = b.value(l2::Op::icmp, l2::Type::i1, {a, c}, {static_cast<std::uint64_t>(ir::Pred::sge)});
  const auto v_sum = b.value(l2::Op::add, l2::Type::i64, {v_clz, v_ctz});
  const auto v_sel = b.value(l2::Op::select, l2::Type::i64, {cmp, v_sub, v_sum});
  const auto res = b.value(l2::Op::add, l2::Type::i64, {v_sel, v_sum});
  const ir::ValueId rops[] = {st, res};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i64});
}

// ---- 3. narrow_ops(i8 a_signed, i8 b_unsigned, i16 c_signed) -> i32 ----
// Tests Strategy A: prologue masking of sign-extended incoming params, narrow-to-narrow sext
// (i8(-1)->i16->zext i32 == 65535, i1(1)->i8->zext i32 == 255), signed vs unsigned narrow ops.
l2::Function make_narrow_ops(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type params[] = {l2::Type::state, l2::Type::i8, l2::Type::i8, l2::Type::i16};
  const auto bb0 = b.begin_block(params);
  const auto st = b.param(bb0, 0), a8 = b.param(bb0, 1), u8 = b.param(bb0, 2), s16 = b.param(bb0, 3);

  // a8 arrives as -12 (sign-extended in i32: 0xfffffff4). Prologue masks to 0xf4 (244).
  const auto c3_8 = b.value(l2::Op::const_, l2::Type::i8, {}, {3});
  const auto c2_8 = b.value(l2::Op::const_, l2::Type::i8, {}, {2});
  const auto sd = b.value(l2::Op::sdiv, l2::Type::i8, {a8, c3_8});         // -12 / 3 = -4 (0xfc)
  const auto ud = b.value(l2::Op::udiv, l2::Type::i8, {u8, c3_8});         // 240 / 3 = 80
  const auto ash = b.value(l2::Op::ashr, l2::Type::i8, {a8, c2_8});        // -12 >> 2 = -3 (0xfd)
  const auto lsh = b.value(l2::Op::lshr, l2::Type::i8, {u8, c2_8});        // 240 >>> 2 = 60
  const auto lt_s = b.value(l2::Op::icmp, l2::Type::i1, {a8, u8},
                            {static_cast<std::uint64_t>(ir::Pred::slt)});  // -12 < -16 -> 0
  const auto lt_u = b.value(l2::Op::icmp, l2::Type::i1, {u8, a8},
                            {static_cast<std::uint64_t>(ir::Pred::ult)});  // 240 < 244 -> 1

  // Narrow-to-narrow sext: i8(-1) (stored sign-extended ~0ULL in const_!) -> i16 -> zext i32 == 65535.
  const auto m1_8 = b.value(l2::Op::const_, l2::Type::i8, {}, {~std::uint64_t{0}});
  const auto m1_16 = b.value(l2::Op::sext, l2::Type::i16, {m1_8});
  const auto z_m1_16 = b.value(l2::Op::zext, l2::Type::i32, {m1_16});      // MUST be 65535!

  // Narrow-to-narrow sext: i1(1) -> i8 -> zext i32 == 255.
  const auto t1 = b.value(l2::Op::const_, l2::Type::i1, {}, {1});
  const auto t1_8 = b.value(l2::Op::sext, l2::Type::i8, {t1});
  const auto z_t1_8 = b.value(l2::Op::zext, l2::Type::i32, {t1_8});        // MUST be 255!

  // s16 arrives as -100 (0xffffff9c). sext i16->i32 == -100, zext i16->i32 == 65436.
  const auto s_sd = b.value(l2::Op::sext, l2::Type::i32, {sd});            // -4
  const auto z_ud = b.value(l2::Op::zext, l2::Type::i32, {ud});            // 80
  const auto s_ash = b.value(l2::Op::sext, l2::Type::i32, {ash});          // -3
  const auto z_lsh = b.value(l2::Op::zext, l2::Type::i32, {lsh});          // 60
  const auto s_s16 = b.value(l2::Op::sext, l2::Type::i32, {s16});          // -100
  const auto z_lt_s = b.value(l2::Op::zext, l2::Type::i32, {lt_s});        // 0
  const auto z_lt_u = b.value(l2::Op::zext, l2::Type::i32, {lt_u});        // 1

  // Also test trunc i64 -> i8
  const auto big64 = b.value(l2::Op::const_, l2::Type::i64, {}, {0x123456789ABCDE42ULL});
  const auto tr8 = b.value(l2::Op::trunc, l2::Type::i8, {big64});          // 0x42 = 66
  const auto z_tr8 = b.value(l2::Op::zext, l2::Type::i32, {tr8});

  // Sum: (-4) + 80 + (-3) + 60 + (-100) + 0 + 1 + 65535 + 255 + 66 = 65890
  auto acc = b.value(l2::Op::add, l2::Type::i32, {s_sd, z_ud});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, s_ash});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_lsh});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, s_s16});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_lt_s});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_lt_u});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_m1_16});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_t1_8});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_tr8});
  const ir::ValueId rops[] = {st, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 4. test_umulh(a, b) -> i64 ----
l2::Function make_test_umulh(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type params[] = {l2::Type::state, l2::Type::i64, l2::Type::i64};
  const auto bb0 = b.begin_block(params);
  const auto st = b.param(bb0, 0), a = b.param(bb0, 1), c = b.param(bb0, 2);
  const auto hi = b.value(l2::Op::umulh, l2::Type::i64, {a, c});
  const ir::ValueId rops[] = {st, hi};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i64});
}

// ---- 5. test_fp() -> i32 ----
// Tests f32/f64 ops, NaN bit preservation in const_, fcmp (including NaN), saturating fptosi/fptoui, bitcast.
l2::Function make_test_fp(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type params[] = {l2::Type::state};
  const auto bb0 = b.begin_block(params);
  const auto st = b.param(bb0, 0);

  const auto f32_3 = b.value(l2::Op::const_, l2::Type::f32, {}, {std::bit_cast<std::uint32_t>(3.5f)});
  const auto f32_m2 = b.value(l2::Op::const_, l2::Type::f32, {}, {std::bit_cast<std::uint32_t>(-2.0f)});
  const auto f32_abs = b.value(l2::Op::fabs, l2::Type::f32, {f32_m2});       // 2.0f
  const auto f32_neg = b.value(l2::Op::fneg, l2::Type::f32, {f32_abs});      // -2.0f
  const auto f32_sum = b.value(l2::Op::fadd, l2::Type::f32, {f32_3, f32_abs});  // 5.5f
  const auto f64_p = b.value(l2::Op::fpext, l2::Type::f64, {f32_sum});       // 5.5
  const auto f64_2 = b.value(l2::Op::const_, l2::Type::f64, {}, {std::bit_cast<std::uint64_t>(2.0)});
  const auto f64_mul = b.value(l2::Op::fmul, l2::Type::f64, {f64_p, f64_2}); // 11.0
  const auto f64_sub = b.value(l2::Op::fsub, l2::Type::f64, {f64_mul, f64_2});  // 9.0
  const auto f64_div = b.value(l2::Op::fdiv, l2::Type::f64, {f64_sub, f64_2});  // 4.5
  const auto f32_d = b.value(l2::Op::fptrunc, l2::Type::f32, {f64_div});     // 4.5f
  const auto i_si = b.value(l2::Op::fptosi, l2::Type::i32, {f32_d});         // 4

  // Saturating truncation (+nontrapping-fptoint): +inf -> INT32_MAX, NaN -> 0.
  const auto f64_inf = b.value(l2::Op::const_, l2::Type::f64, {}, {0x7FF0000000000000ULL});
  const auto sat_max = b.value(l2::Op::fptosi, l2::Type::i32, {f64_inf});
  const auto c_imax = b.value(l2::Op::const_, l2::Type::i32, {}, {0x7FFFFFFFULL});
  const auto sat_ok = b.value(l2::Op::icmp, l2::Type::i1, {sat_max, c_imax},
                              {static_cast<std::uint64_t>(ir::Pred::eq)});

  // Exact NaN payload preservation through f32.const + bitcast f32->i32 + fcmp ne,
  // plus NaN -> 0 saturating fptosi & fptoui.
  constexpr std::uint32_t nan_payload = 0x7FC12345u;
  const auto f32_nan = b.value(l2::Op::const_, l2::Type::f32, {}, {nan_payload});
  const auto nan_bits = b.value(l2::Op::bitcast, l2::Type::i32, {f32_nan});
  const auto exp_bits = b.value(l2::Op::const_, l2::Type::i32, {}, {nan_payload});
  const auto bits_ok = b.value(l2::Op::icmp, l2::Type::i1, {nan_bits, exp_bits},
                               {static_cast<std::uint64_t>(ir::Pred::eq)});
  const auto nan_si = b.value(l2::Op::fptosi, l2::Type::i32, {f32_nan});
  const auto nan_ui = b.value(l2::Op::fptoui, l2::Type::i32, {f32_nan});
  const auto z32 = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto nan_sat_ok = b.value(l2::Op::icmp, l2::Type::i1,
                                  {b.value(l2::Op::or_, l2::Type::i32, {nan_si, nan_ui}), z32},
                                  {static_cast<std::uint64_t>(ir::Pred::eq)});
  const auto nan_ne = b.value(l2::Op::fcmp, l2::Type::i1, {f32_nan, f32_nan},
                              {static_cast<std::uint64_t>(ir::Pred::ne)});
  const auto nan_eq = b.value(l2::Op::fcmp, l2::Type::i1, {f32_nan, f32_nan},
                              {static_cast<std::uint64_t>(ir::Pred::eq)});
  const auto neg_lt = b.value(l2::Op::fcmp, l2::Type::i1, {f32_neg, f32_3},
                              {static_cast<std::uint64_t>(ir::Pred::lt)});

  // sitofp (negative signed i32 -> f32 and i64 -> f64), uitofp, fptoui, and bitcast (i32->f32, i64<->f64).
  const auto c100 = b.value(l2::Op::const_, l2::Type::i64, {}, {100});
  const auto f64_100 = b.value(l2::Op::uitofp, l2::Type::f64, {c100});
  const auto u64_100 = b.value(l2::Op::fptoui, l2::Type::i64, {f64_100});
  const auto i32_100 = b.value(l2::Op::trunc, l2::Type::i32, {u64_100});  // 100

  const auto m25_32 = b.value(l2::Op::const_, l2::Type::i32, {}, {static_cast<std::uint64_t>(-25)});
  const auto f32_m25 = b.value(l2::Op::sitofp, l2::Type::f32, {m25_32});
  const auto si_m25 = b.value(l2::Op::fptosi, l2::Type::i32, {f32_m25});  // -25
  const auto m10_64 = b.value(l2::Op::const_, l2::Type::i64, {}, {static_cast<std::uint64_t>(-10LL)});
  const auto f64_m10 = b.value(l2::Op::sitofp, l2::Type::f64, {m10_64});
  const auto si_m10 = b.value(l2::Op::fptosi, l2::Type::i32, {f64_m10});  // -10

  // bitcast i32 -> f32 (5.0f = 0x40A00000) and i64 -> f64 -> i64 (7.0 = 0x401C000000000000).
  const auto c_f32_5 = b.value(l2::Op::const_, l2::Type::i32, {}, {std::bit_cast<std::uint32_t>(5.0f)});
  const auto bc_f32_5 = b.value(l2::Op::bitcast, l2::Type::f32, {c_f32_5});
  const auto i32_5 = b.value(l2::Op::fptosi, l2::Type::i32, {bc_f32_5});  // 5
  constexpr std::uint64_t d7_bits = 0x401C000000000000ULL;
  const auto c_d7 = b.value(l2::Op::const_, l2::Type::i64, {}, {d7_bits});
  const auto bc_f64_7 = b.value(l2::Op::bitcast, l2::Type::f64, {c_d7});
  const auto bc_i64_7 = b.value(l2::Op::bitcast, l2::Type::i64, {bc_f64_7});
  const auto bc64_ok = b.value(l2::Op::icmp, l2::Type::i1, {bc_i64_7, c_d7},
                               {static_cast<std::uint64_t>(ir::Pred::eq)});
  const auto i32_7 = b.value(l2::Op::fptosi, l2::Type::i32, {bc_f64_7});  // 7

  const auto z_sat = b.value(l2::Op::zext, l2::Type::i32, {sat_ok});          // 1
  const auto z_bits = b.value(l2::Op::zext, l2::Type::i32, {bits_ok});        // 1
  const auto z_nan_sat = b.value(l2::Op::zext, l2::Type::i32, {nan_sat_ok});  // 1
  const auto z_ne = b.value(l2::Op::zext, l2::Type::i32, {nan_ne});           // 1
  const auto z_eq = b.value(l2::Op::zext, l2::Type::i32, {nan_eq});           // 0
  const auto z_lt = b.value(l2::Op::zext, l2::Type::i32, {neg_lt});           // 1
  const auto z_bc64 = b.value(l2::Op::zext, l2::Type::i32, {bc64_ok});        // 1

  // Expected: 4 + 100 + (-25) + (-10) + 5 + 7 + 1 + 1 + 1 + 1 + 0 + 1 + 1 = 87
  auto acc = b.value(l2::Op::add, l2::Type::i32, {i_si, i32_100});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, si_m25});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, si_m10});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, i32_5});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, i32_7});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_sat});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_bits});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_nan_sat});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_ne});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_eq});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_lt});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, z_bc64});
  const ir::ValueId rops[] = {st, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 6. cfg_diamond(x) -> i32 (includes unreachable dead block!) ----
l2::Function make_cfg_diamond(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), x = b.param(bb0, 1);
  const auto c0 = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto cond = b.value(l2::Op::icmp, l2::Type::i1, {x, c0}, {static_cast<std::uint64_t>(ir::Pred::sgt)});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0}}, {ir::BlockId(2), {st0}}};
  b.emit(l2::Op::cond_br, {}, one(cond), {}, 0, s0);

  const l2::Type ps[] = {l2::Type::state};
  const auto bb1 = b.begin_block(ps);
  const auto st1 = b.param(bb1, 0);
  const auto c10 = b.value(l2::Op::const_, l2::Type::i32, {}, {10});
  const auto v1 = b.value(l2::Op::add, l2::Type::i32, {x, c10});
  const l2::Builder::SuccArgs s1[] = {{ir::BlockId(3), {st1, v1}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s1);

  const auto bb2 = b.begin_block(ps);
  const auto st2 = b.param(bb2, 0);
  const auto c20 = b.value(l2::Op::const_, l2::Type::i32, {}, {20});
  const auto v2 = b.value(l2::Op::sub, l2::Type::i32, {c20, x});
  const l2::Builder::SuccArgs s2[] = {{ir::BlockId(3), {st2, v2}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s2);

  const l2::Type p3[] = {l2::Type::state, l2::Type::i32};
  const auto bb3 = b.begin_block(p3);
  const ir::ValueId r3[] = {b.param(bb3, 0), b.param(bb3, 1)};
  b.emit(l2::Op::ret, {}, r3);

  // Unreachable block 4 (must be skipped cleanly!).
  (void)b.begin_block(ps);
  b.emit(l2::Op::unreachable, {}, {});

  return b.finish({l2::Type::i32});
}

// ---- 7. cfg_nested_loop(n) -> i32 (outer loop + inner loop + early break) ----
// Sums (i * 10 + j) for i in 0..n-1, j in 0..i-1, breaking early from outer loop if sum >= 100.
l2::Function make_cfg_nested_loop(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), n = b.param(bb0, 1);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto c1 = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
  const auto c100 = b.value(l2::Op::const_, l2::Type::i32, {}, {100});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0, z, z}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s0);

  // bb1: outer header (st, i, sum)
  const l2::Type p_hdr[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb1 = b.begin_block(p_hdr);
  const auto st1 = b.param(bb1, 0), i = b.param(bb1, 1), sum1 = b.param(bb1, 2);
  const auto cond_i = b.value(l2::Op::icmp, l2::Type::i1, {i, n}, {static_cast<std::uint64_t>(ir::Pred::slt)});
  const l2::Builder::SuccArgs s1[] = {{ir::BlockId(2), {st1, z, sum1}}, {ir::BlockId(5), {st1, sum1}}};
  b.emit(l2::Op::cond_br, {}, one(cond_i), {}, 0, s1);

  // bb2: inner header (st, j, sum)
  const auto bb2 = b.begin_block(p_hdr);
  const auto st2 = b.param(bb2, 0), j = b.param(bb2, 1), sum2 = b.param(bb2, 2);
  const auto cond_j = b.value(l2::Op::icmp, l2::Type::i1, {j, i}, {static_cast<std::uint64_t>(ir::Pred::slt)});
  const l2::Builder::SuccArgs s2[] = {{ir::BlockId(3), {st2}}, {ir::BlockId(4), {st2, sum2}}};
  b.emit(l2::Op::cond_br, {}, one(cond_j), {}, 0, s2);

  // bb3: inner body -> self-increment back to bb2
  const l2::Type ps[] = {l2::Type::state};
  const auto bb3 = b.begin_block(ps);
  const auto st3 = b.param(bb3, 0);
  const auto sum3a = b.value(l2::Op::add, l2::Type::i32, {sum2, i});
  const auto sum3b = b.value(l2::Op::add, l2::Type::i32, {sum3a, j});
  const auto j_next = b.value(l2::Op::add, l2::Type::i32, {j, c1});
  const l2::Builder::SuccArgs s3[] = {{ir::BlockId(2), {st3, j_next, sum3b}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s3);

  // bb4: outer latch (st, sum): if sum >= 100 break to bb5, else back to bb1
  const l2::Type p_exit[] = {l2::Type::state, l2::Type::i32};
  const auto bb4 = b.begin_block(p_exit);
  const auto st4 = b.param(bb4, 0), sum4 = b.param(bb4, 1);
  const auto done_early =
      b.value(l2::Op::icmp, l2::Type::i1, {sum4, c100}, {static_cast<std::uint64_t>(ir::Pred::sge)});
  const auto i_next = b.value(l2::Op::add, l2::Type::i32, {i, c1});
  const l2::Builder::SuccArgs s4[] = {{ir::BlockId(5), {st4, sum4}}, {ir::BlockId(1), {st4, i_next, sum4}}};
  b.emit(l2::Op::cond_br, {}, one(done_early), {}, 0, s4);

  // bb5: merge exit (st, sum)
  const auto bb5 = b.begin_block(p_exit);
  const ir::ValueId r5[] = {b.param(bb5, 0), b.param(bb5, 1)};
  b.emit(l2::Op::ret, {}, r5);
  return b.finish({l2::Type::i32});
}

// ---- 8. cfg_cyclic_swap(n, a, b) -> i32 ----
// Tests self-loop with cyclic parallel block-argument move (a, b) -> (b, a) N times!
// Returns a * 100 + b.
l2::Function make_cfg_cyclic_swap(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), n0 = b.param(bb0, 1), a0 = b.param(bb0, 2), b0 = b.param(bb0, 3);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto c1 = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
  const auto c100 = b.value(l2::Op::const_, l2::Type::i32, {}, {100});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0, n0, a0, b0}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s0);

  // bb1: self-loop header (st, n, a, b)
  const auto bb1 = b.begin_block(p0);
  const auto st1 = b.param(bb1, 0), n = b.param(bb1, 1), a = b.param(bb1, 2), bv = b.param(bb1, 3);
  const auto cont = b.value(l2::Op::icmp, l2::Type::i1, {n, z}, {static_cast<std::uint64_t>(ir::Pred::sgt)});
  const auto n_dec = b.value(l2::Op::sub, l2::Type::i32, {n, c1});
  // Cyclic swap: (a, bv) -> (bv, a) on self-loop back-edge!
  const l2::Builder::SuccArgs s1[] = {{ir::BlockId(1), {st1, n_dec, bv, a}}, {ir::BlockId(2), {st1, a, bv}}};
  b.emit(l2::Op::cond_br, {}, one(cont), {}, 0, s1);

  const l2::Type p2[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb2 = b.begin_block(p2);
  const auto st2 = b.param(bb2, 0), fa = b.param(bb2, 1), fb = b.param(bb2, 2);
  const auto m = b.value(l2::Op::mul, l2::Type::i32, {fa, c100});
  const auto res = b.value(l2::Op::add, l2::Type::i32, {m, fb});
  const ir::ValueId r2[] = {st2, res};
  b.emit(l2::Op::ret, {}, r2);
  return b.finish({l2::Type::i32});
}

// ---- 9. cfg_same_target(cond_i32) -> i32 ----
// Tests cond_br(c, M, M) with identical target block and distinct block args!
l2::Function make_cfg_same_target(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), x = b.param(bb0, 1);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto c100 = b.value(l2::Op::const_, l2::Type::i32, {}, {100});
  const auto c200 = b.value(l2::Op::const_, l2::Type::i32, {}, {200});
  const auto cond = b.value(l2::Op::icmp, l2::Type::i1, {x, z}, {static_cast<std::uint64_t>(ir::Pred::ne)});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0, c100}}, {ir::BlockId(1), {st0, c200}}};
  b.emit(l2::Op::cond_br, {}, one(cond), {}, 0, s0);

  const auto bb1 = b.begin_block(p0);
  const auto st1 = b.param(bb1, 0), v = b.param(bb1, 1);
  const auto c7 = b.value(l2::Op::const_, l2::Type::i32, {}, {7});
  const auto res = b.value(l2::Op::add, l2::Type::i32, {v, c7});
  const ir::ValueId r1[] = {st1, res};
  b.emit(l2::Op::ret, {}, r1);
  return b.finish({l2::Type::i32});
}

// ---- 10. cfg_irreducible(entry_flag, n) -> i32 ----
// Irreducible 2-entry cycle: bb0 -> bb1 or bb2; bb1 <-> bb2.
// entry_flag != 0, n=5 -> 10+1+10+1+10 = 32; entry_flag == 0, n=5 -> 1+10+1+10+1 = 23.
l2::Function make_cfg_irreducible(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), flag = b.param(bb0, 1), n0 = b.param(bb0, 2);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto c1 = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
  const auto c10 = b.value(l2::Op::const_, l2::Type::i32, {}, {10});
  const auto cond = b.value(l2::Op::icmp, l2::Type::i1, {flag, z}, {static_cast<std::uint64_t>(ir::Pred::ne)});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0, n0, z}}, {ir::BlockId(2), {st0, n0, z}}};
  b.emit(l2::Op::cond_br, {}, one(cond), {}, 0, s0);

  // bb1 (st, n, acc): acc += 10, n -= 1; if n > 0 -> bb2 else -> bb3
  const auto bb1 = b.begin_block(p0);
  const auto st1 = b.param(bb1, 0), n1 = b.param(bb1, 1), acc1 = b.param(bb1, 2);
  const auto acc1_n = b.value(l2::Op::add, l2::Type::i32, {acc1, c10});
  const auto n1_d = b.value(l2::Op::sub, l2::Type::i32, {n1, c1});
  const auto go2 = b.value(l2::Op::icmp, l2::Type::i1, {n1_d, z}, {static_cast<std::uint64_t>(ir::Pred::sgt)});
  const l2::Builder::SuccArgs s1[] = {{ir::BlockId(2), {st1, n1_d, acc1_n}}, {ir::BlockId(3), {st1, acc1_n}}};
  b.emit(l2::Op::cond_br, {}, one(go2), {}, 0, s1);

  // bb2 (st, n, acc): acc += 1, n -= 1; if n > 0 -> bb1 else -> bb3
  const auto bb2 = b.begin_block(p0);
  const auto st2 = b.param(bb2, 0), n2 = b.param(bb2, 1), acc2 = b.param(bb2, 2);
  const auto acc2_n = b.value(l2::Op::add, l2::Type::i32, {acc2, c1});
  const auto n2_d = b.value(l2::Op::sub, l2::Type::i32, {n2, c1});
  const auto go1 = b.value(l2::Op::icmp, l2::Type::i1, {n2_d, z}, {static_cast<std::uint64_t>(ir::Pred::sgt)});
  const l2::Builder::SuccArgs s2[] = {{ir::BlockId(1), {st2, n2_d, acc2_n}}, {ir::BlockId(3), {st2, acc2_n}}};
  b.emit(l2::Op::cond_br, {}, one(go1), {}, 0, s2);

  // bb3 (st, acc): ret acc
  const l2::Type p3[] = {l2::Type::state, l2::Type::i32};
  const auto bb3 = b.begin_block(p3);
  const ir::ValueId r3[] = {b.param(bb3, 0), b.param(bb3, 1)};
  b.emit(l2::Op::ret, {}, r3);
  return b.finish({l2::Type::i32});
}

// ---- 11. cfg_trap_nonvoid() -> i32 ----
l2::Function make_cfg_trap_nonvoid(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state};
  (void)b.begin_block(p0);
  b.emit(l2::Op::unreachable, {}, {});
  return b.finish({l2::Type::i32});
}

// ---- 12 & 13. Shadow stack: stack_helper(x) -> i32 (early return + alloca) & stack_align64(x) -> i32 ----
l2::Function make_stack_helper(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), x = b.param(bb0, 1);
  const auto slot = b.value(l2::Op::alloca, l2::Type::ptr, {}, {16, 16, 0});
  const auto st1 = b.value(l2::Op::store, l2::Type::state, {st0, slot, x}, {0});
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto neg = b.value(l2::Op::icmp, l2::Type::i1, {x, z}, {static_cast<std::uint64_t>(ir::Pred::slt)});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st1}}, {ir::BlockId(2), {st1}}};
  b.emit(l2::Op::cond_br, {}, one(neg), {}, 0, s0);

  const l2::Type ps[] = {l2::Type::state};
  const auto bb1 = b.begin_block(ps);
  const auto st_a = b.param(bb1, 0);
  const auto c99 = b.value(l2::Op::const_, l2::Type::i32, {}, {99});
  const ir::ValueId r1[] = {st_a, c99};
  b.emit(l2::Op::ret, {}, r1);

  const auto bb2 = b.begin_block(ps);
  const auto st_b = b.param(bb2, 0);
  const auto v = b.value(l2::Op::load, l2::Type::i32, {st_b, slot}, {0});
  const auto c11 = b.value(l2::Op::const_, l2::Type::i32, {}, {11});
  const auto sum = b.value(l2::Op::add, l2::Type::i32, {v, c11});
  const ir::ValueId r2[] = {st_b, sum};
  b.emit(l2::Op::ret, {}, r2);
  return b.finish({l2::Type::i32});
}

l2::Function make_stack_align64(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const auto pint = l2::ptr_int(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), x = b.param(bb0, 1);

  // Over-aligned 64-byte local + normal 4-byte local.
  const auto aligned = b.value(l2::Op::alloca, l2::Type::ptr, {}, {64, 64, 0});
  const auto small = b.value(l2::Op::alloca, l2::Type::ptr, {}, {4, 4, 1});
  const auto st1 = b.value(l2::Op::store, l2::Type::state, {st0, aligned, x}, {0});

  // Verify (ptr2int(aligned) & 63) == 0.
  const auto addr = b.value(l2::Op::ptr2int, pint, {aligned});
  const auto mask63 = b.value(l2::Op::const_, pint, {}, {63});
  const auto rem = b.value(l2::Op::and_, pint, {addr, mask63});
  const auto z_p = b.value(l2::Op::const_, pint, {}, {0});
  const auto aligned_ok = b.value(l2::Op::icmp, l2::Type::i1, {rem, z_p},
                                  {static_cast<std::uint64_t>(ir::Pred::eq)});

  // Call stack_helper(x) and stack_helper(-1) (early return path!) to verify SP preservation & non-clobbering.
  const l2::Type call_res[] = {l2::Type::state, l2::Type::i32};
  const ir::ValueId call1_ops[] = {st1, x};
  const std::uint64_t helper_imms[] = {static_cast<std::uint64_t>(ent::stack_helper), 0, 0, 0};
  const auto c1_nid = b.emit(l2::Op::call, call_res, call1_ops, helper_imms);
  const auto st2 = ir::ValueId(b.peek().node(c1_nid).res0);
  const auto r_h1 = ir::ValueId(b.peek().node(c1_nid).res0 + 1);

  const auto m1 = b.value(l2::Op::const_, l2::Type::i32, {}, {~std::uint64_t{0}});
  const ir::ValueId call2_ops[] = {st2, m1};
  const auto c2_nid = b.emit(l2::Op::call, call_res, call2_ops, helper_imms);
  const auto st3 = ir::ValueId(b.peek().node(c2_nid).res0);
  const auto r_h2 = ir::ValueId(b.peek().node(c2_nid).res0 + 1);

  const auto st4 = b.value(l2::Op::store, l2::Type::state, {st3, small, r_h1}, {0});
  const auto v_al = b.value(l2::Op::load, l2::Type::i32, {st4, aligned}, {0});
  const auto v_sm = b.value(l2::Op::load, l2::Type::i32, {st4, small}, {0});
  const auto z_ok = b.value(l2::Op::zext, l2::Type::i32, {aligned_ok});
  const auto c1000 = b.value(l2::Op::const_, l2::Type::i32, {}, {1000});
  const auto ok_scaled = b.value(l2::Op::mul, l2::Type::i32, {z_ok, c1000});
  // Expected for x=5: 1000 + 5 + 16 + 99 = 1120
  auto acc = b.value(l2::Op::add, l2::Type::i32, {ok_scaled, v_al});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, v_sm});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, r_h2});
  const ir::ValueId rops[] = {st4, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 14 & 15. Call-site narrow sext mask: recv_i32(i32)->i32 & call_sext_check(i8)->i32 ----
l2::Function make_recv_i32(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const ir::ValueId rops[] = {b.param(bb0, 0), b.param(bb0, 1)};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

l2::Function make_call_sext_check(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i8};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), v8 = b.param(bb0, 1);
  // First call with sext_mask = 1 (bit 0 set -> i32.extend8_s): v8=-7 -> -7.
  const l2::Type call_res[] = {l2::Type::state, l2::Type::i32};
  const ir::ValueId ops1[] = {st0, v8};
  const std::uint64_t imms_s[] = {static_cast<std::uint64_t>(ent::recv_i32), 1, 0, 0};
  const auto c1 = b.emit(l2::Op::call, call_res, ops1, imms_s);
  const auto st1 = ir::ValueId(b.peek().node(c1).res0);
  const auto r_s = ir::ValueId(b.peek().node(c1).res0 + 1);
  // Second call with sext_mask = 0 (zero-extended): v8=-7 -> 249.
  const ir::ValueId ops2[] = {st1, v8};
  const std::uint64_t imms_u[] = {static_cast<std::uint64_t>(ent::recv_i32), 0, 0, 0};
  const auto c2 = b.emit(l2::Op::call, call_res, ops2, imms_u);
  const auto st2 = ir::ValueId(b.peek().node(c2).res0);
  const auto r_u = ir::ValueId(b.peek().node(c2).res0 + 1);
  // Return r_u * 1000 + r_s: for v8=-7 -> 249000 + (-7) = 248993.
  const auto c1000 = b.value(l2::Op::const_, l2::Type::i32, {}, {1000});
  const auto scaled = b.value(l2::Op::mul, l2::Type::i32, {r_u, c1000});
  const auto out = b.value(l2::Op::add, l2::Type::i32, {scaled, r_s});
  const ir::ValueId rops[] = {st2, out};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 16, 17, 18. Indirect calls via Op::symbol (func) & static DataReloc(function_target=true) ----
l2::Function make_ind_fn(std::uint8_t pb, std::int32_t delta) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st = b.param(bb0, 0), x = b.param(bb0, 1);
  const auto c = b.value(l2::Op::const_, l2::Type::i32, {}, {static_cast<std::uint64_t>(delta)});
  const auto r = b.value(l2::Op::add, l2::Type::i32, {x, c});
  const ir::ValueId rops[] = {st, r};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

l2::Function make_indirect_dispatch(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), which = b.param(bb0, 1), x = b.param(bb0, 2);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto cond = b.value(l2::Op::icmp, l2::Type::i1, {which, z}, {static_cast<std::uint64_t>(ir::Pred::eq)});
  // Path 0: function address directly via Op::symbol (in function_symbols!)
  const auto fn_a = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::ind_fn_a)});
  // Path 1: function pointer loaded from static data slot g_fn_ptr_b (DataReloc::function_target = true)
  const auto slot = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_fn_ptr_b)});
  const auto fn_b = b.value(l2::Op::load, l2::Type::ptr, {st0, slot}, {0});
  const auto callee = b.value(l2::Op::select, l2::Type::ptr, {cond, fn_a, fn_b});
  const l2::Type cres[] = {l2::Type::state, l2::Type::i32};
  const ir::ValueId cops[] = {st0, callee, x};
  const std::uint64_t ind_imms[] = {0, 0, 0};
  const auto cnid = b.emit(l2::Op::call_ind, cres, cops, ind_imms);
  const auto st1 = ir::ValueId(b.peek().node(cnid).res0);
  const auto res = ir::ValueId(b.peek().node(cnid).res0 + 1);
  const ir::ValueId rops[] = {st1, res};
  b.emit(l2::Op::ret, {}, rops);
  auto fn = b.finish({l2::Type::i32});
  fn.function_symbols = {ent::ind_fn_a};
  return fn;
}

// ---- 19. data_and_bss() -> i32 ----
// Reads .rodata cstring ('A'=65), .data via pointer-with-addend (g_ptr_to_arr1 -> g_data_arr[1] == 42),
// reads zero-initialized .bss (0), increments .bss to 5, reads back 5 -> returns 65 + 42 + 5 = 112.
l2::Function make_data_and_bss(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0);

  const auto p_str = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_rodata_str)});
  const auto ch0 = b.value(l2::Op::load, l2::Type::i8, {st0, p_str}, {0});
  const auto ch0_32 = b.value(l2::Op::zext, l2::Type::i32, {ch0});  // 65

  const auto p_ptr = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_ptr_to_arr1)});
  const auto arr1 = b.value(l2::Op::load, l2::Type::ptr, {st0, p_ptr}, {0});
  const auto v_arr1 = b.value(l2::Op::load, l2::Type::i32, {st0, arr1}, {0});  // 42

  const auto p_bss = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_bss_counter)});
  const auto bss0 = b.value(l2::Op::load, l2::Type::i32, {st0, p_bss}, {0});   // 0
  const auto c5 = b.value(l2::Op::const_, l2::Type::i32, {}, {5});
  const auto bss_new = b.value(l2::Op::add, l2::Type::i32, {bss0, c5});
  const auto st1 = b.value(l2::Op::store, l2::Type::state, {st0, p_bss, bss_new}, {0});
  const auto bss1 = b.value(l2::Op::load, l2::Type::i32, {st1, p_bss}, {0});   // 5

  auto acc = b.value(l2::Op::add, l2::Type::i32, {ch0_32, v_arr1});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, bss1});
  const ir::ValueId rops[] = {st1, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 20. run_atomics() -> i32 ----
// Exercises atomic_load, atomic_store, atomic_rmw (all 6 ops across i8/i16/i32/i64),
// atomic_cmpxchg (success + failure non-store!), fence, compiler_memory_barrier.
l2::Function make_run_atomics(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const auto pint = l2::ptr_int(pb);
  const l2::Type p0[] = {l2::Type::state};
  const auto bb0 = b.begin_block(p0);
  auto st = b.param(bb0, 0);

  const auto base = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_atomic_buf)});
  const auto ord_sc = static_cast<std::uint64_t>(ir::MemOrder::seq_cst);
  const auto ord_rlx = static_cast<std::uint64_t>(ir::MemOrder::relaxed);

  // Fence & compiler_memory_barrier.
  st = b.value(l2::Op::fence, l2::Type::state, {st}, {ord_sc});
  st = b.value(l2::Op::compiler_memory_barrier, l2::Type::state, {st});

  // Helper lambda for RMW (returns {new_st, old_val}).
  auto emit_rmw = [&](l2::Type t, ir::ValueId ptr, ir::ValueId val, ir::Rmw op_k) {
    const l2::Type rts[] = {l2::Type::state, t};
    const ir::ValueId ops[] = {st, ptr, val};
    const std::uint64_t imms[] = {static_cast<std::uint64_t>(op_k), ord_sc};
    const auto nid = b.emit(l2::Op::atomic_rmw, rts, ops, imms);
    st = ir::ValueId(b.peek().node(nid).res0);
    return ir::ValueId(b.peek().node(nid).res0 + 1);
  };
  auto emit_aload = [&](l2::Type t, ir::ValueId ptr) {
    const l2::Type rts[] = {l2::Type::state, t};
    const ir::ValueId ops[] = {st, ptr};
    const std::uint64_t imms[] = {ord_sc};
    const auto nid = b.emit(l2::Op::atomic_load, rts, ops, imms);
    st = ir::ValueId(b.peek().node(nid).res0);
    return ir::ValueId(b.peek().node(nid).res0 + 1);
  };
  auto emit_cx = [&](l2::Type t, ir::ValueId ptr, ir::ValueId exp, ir::ValueId des) {
    const l2::Type rts[] = {l2::Type::state, t, l2::Type::i1};
    const ir::ValueId ops[] = {st, ptr, exp, des};
    const std::uint64_t imms[] = {ord_sc, ord_rlx};
    const auto nid = b.emit(l2::Op::atomic_cmpxchg, rts, ops, imms);
    st = ir::ValueId(b.peek().node(nid).res0);
    return std::pair{ir::ValueId(b.peek().node(nid).res0 + 1), ir::ValueId(b.peek().node(nid).res0 + 2)};
  };

  // --- i32 slot at base + 0 ---
  const auto v10 = b.value(l2::Op::const_, l2::Type::i32, {}, {10});
  const auto v5 = b.value(l2::Op::const_, l2::Type::i32, {}, {5});
  const auto v3 = b.value(l2::Op::const_, l2::Type::i32, {}, {3});
  const auto v0xFF = b.value(l2::Op::const_, l2::Type::i32, {}, {0xFF});
  const auto v0x0F = b.value(l2::Op::const_, l2::Type::i32, {}, {0x0F});
  const auto v0x30 = b.value(l2::Op::const_, l2::Type::i32, {}, {0x30});
  const auto v0x05 = b.value(l2::Op::const_, l2::Type::i32, {}, {0x05});
  st = b.value(l2::Op::atomic_store, l2::Type::state, {st, base, v10}, {ord_sc});
  const auto old_add = emit_rmw(l2::Type::i32, base, v5, ir::Rmw::add);     // old=10, mem=15
  const auto old_sub = emit_rmw(l2::Type::i32, base, v3, ir::Rmw::sub);     // old=15, mem=12
  const auto old_xchg = emit_rmw(l2::Type::i32, base, v0xFF, ir::Rmw::xchg); // old=12, mem=0xFF
  (void)emit_rmw(l2::Type::i32, base, v0x0F, ir::Rmw::and_);                 // mem=0x0F
  (void)emit_rmw(l2::Type::i32, base, v0x30, ir::Rmw::or_);                  // mem=0x3F
  (void)emit_rmw(l2::Type::i32, base, v0x05, ir::Rmw::xor_);                 // mem=0x3A (58)
  const auto cur32 = emit_aload(l2::Type::i32, base);                       // 58

  // cmpxchg failure: expected=99 != 58 -> ok=0, obs=58, mem MUST remain 58!
  const auto c99 = b.value(l2::Op::const_, l2::Type::i32, {}, {99});
  const auto c77 = b.value(l2::Op::const_, l2::Type::i32, {}, {77});
  const auto [f_obs, f_ok] = emit_cx(l2::Type::i32, base, c99, c77);
  const auto after_fail = emit_aload(l2::Type::i32, base);  // MUST still be 58!
  // cmpxchg success: expected=58 -> ok=1, obs=58, mem becomes 77!
  const auto [s_obs, s_ok] = emit_cx(l2::Type::i32, base, cur32, c77);
  const auto after_succ = emit_aload(l2::Type::i32, base);  // 77

  // --- i8 slot at base + 8 ---
  const auto off8 = b.value(l2::Op::const_, pint, {}, {8});
  const auto p8 = b.value(l2::Op::ptradd, l2::Type::ptr, {base, off8});
  const auto v200_8 = b.value(l2::Op::const_, l2::Type::i8, {}, {200});
  const auto v10_8 = b.value(l2::Op::const_, l2::Type::i8, {}, {10});
  st = b.value(l2::Op::atomic_store, l2::Type::state, {st, p8, v200_8}, {ord_sc});
  const auto old8 = emit_rmw(l2::Type::i8, p8, v10_8, ir::Rmw::add);  // old=200, mem=210
  const auto cur8 = emit_aload(l2::Type::i8, p8);                     // 210

  // --- i16 slot at base + 10 ---
  const auto off10 = b.value(l2::Op::const_, pint, {}, {10});
  const auto p16 = b.value(l2::Op::ptradd, l2::Type::ptr, {base, off10});
  const auto v500_16 = b.value(l2::Op::const_, l2::Type::i16, {}, {500});
  const auto v25_16 = b.value(l2::Op::const_, l2::Type::i16, {}, {25});
  st = b.value(l2::Op::atomic_store, l2::Type::state, {st, p16, v500_16}, {ord_sc});
  const auto old16 = emit_rmw(l2::Type::i16, p16, v25_16, ir::Rmw::sub);  // old=500, mem=475
  const auto cur16 = emit_aload(l2::Type::i16, p16);                      // 475

  // --- i64 slot at base + 16 ---
  const auto off16 = b.value(l2::Op::const_, pint, {}, {16});
  const auto p64 = b.value(l2::Op::ptradd, l2::Type::ptr, {base, off16});
  const auto v1000_64 = b.value(l2::Op::const_, l2::Type::i64, {}, {1000});
  const auto v50_64 = b.value(l2::Op::const_, l2::Type::i64, {}, {50});
  const auto v1200_64 = b.value(l2::Op::const_, l2::Type::i64, {}, {1200});
  st = b.value(l2::Op::atomic_store, l2::Type::state, {st, p64, v1000_64}, {ord_sc});
  const auto old64 = emit_rmw(l2::Type::i64, p64, v50_64, ir::Rmw::add);  // old=1000, mem=1050
  const auto cur64_pre = emit_aload(l2::Type::i64, p64);                  // 1050
  const auto [cx64_obs, cx64_ok] = emit_cx(l2::Type::i64, p64, cur64_pre, v1200_64);
  const auto cur64_post = emit_aload(l2::Type::i64, p64);                 // 1200

  // Combine everything into a deterministic checksum:
  // old_add(10) + old_sub(15) + old_xchg(12) + f_obs(58) + f_ok(0) + after_fail(58)
  // + s_obs(58) + s_ok(1) + after_succ(77)
  // + old8(200) + cur8(210) + old16(500) + cur16(475)
  // + old64(1000) + cx64_obs(1050) + cx64_ok(1) + cur64_post(1200) = 4925
  auto acc = b.value(l2::Op::add, l2::Type::i32, {old_add, old_sub});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, old_xchg});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, f_obs});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {f_ok})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, after_fail});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, s_obs});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {s_ok})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, after_succ});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {old8})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {cur8})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {old16})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {cur16})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::trunc, l2::Type::i32, {old64})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::trunc, l2::Type::i32, {cx64_obs})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::zext, l2::Type::i32, {cx64_ok})});
  acc = b.value(l2::Op::add, l2::Type::i32, {acc, b.value(l2::Op::trunc, l2::Type::i32, {cur64_post})});
  const ir::ValueId rops[] = {st, acc};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 21-25. WASM_INIT_FUNCS priority ordering (101 -> 200 -> 65535 -> trace == 123) ----
l2::Function make_ctor_digit(std::uint8_t pb, std::int32_t digit) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0);
  const auto p = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_ctor_trace)});
  const auto cur = b.value(l2::Op::load, l2::Type::i32, {st0, p}, {0});
  const auto c10 = b.value(l2::Op::const_, l2::Type::i32, {}, {10});
  const auto cd = b.value(l2::Op::const_, l2::Type::i32, {}, {static_cast<std::uint64_t>(digit)});
  const auto m = b.value(l2::Op::mul, l2::Type::i32, {cur, c10});
  const auto nxt = b.value(l2::Op::add, l2::Type::i32, {m, cd});
  const auto st1 = b.value(l2::Op::store, l2::Type::state, {st0, p, nxt}, {0});
  b.emit(l2::Op::ret, {}, one(st1));
  return b.finish({});
}

l2::Function make_run_ctors_check(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0);
  const l2::Type cres[] = {l2::Type::state};
  const std::uint64_t cimms[] = {static_cast<std::uint64_t>(ent::wasm_call_ctors), 0, 0, 0};
  const auto cnid = b.emit(l2::Op::call, cres, one(st0), cimms);
  const auto st1 = ir::ValueId(b.peek().node(cnid).res0);
  const auto p = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_ctor_trace)});
  const auto val = b.value(l2::Op::load, l2::Type::i32, {st1, p}, {0});
  const ir::ValueId rops[] = {st1, val};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 26-27. Custom export_name + alias forwarding wrapper ----
l2::Function make_custom_orig(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st = b.param(bb0, 0), x = b.param(bb0, 1);
  const auto c3 = b.value(l2::Op::const_, l2::Type::i32, {}, {3});
  const auto c5 = b.value(l2::Op::const_, l2::Type::i32, {}, {5});
  const auto r = b.value(l2::Op::add, l2::Type::i32, {b.value(l2::Op::mul, l2::Type::i32, {x, c3}), c5});
  const ir::ValueId rops[] = {st, r};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

// ---- 27. cfg_merge_loop_header(flag, n) -> i32 ----
// Exercises a block (bb3) that is BOTH a merge node (2 forward entries bb1, bb2) AND a loop header,
// with an inner diamond merge (bb6 in inside_merges[bb3]) and loop exit (bb7).
l2::Function make_cfg_merge_loop_header(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st0 = b.param(bb0, 0), flag = b.param(bb0, 1), n = b.param(bb0, 2);
  const auto z = b.value(l2::Op::const_, l2::Type::i32, {}, {0});
  const auto c1 = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
  const auto c3 = b.value(l2::Op::const_, l2::Type::i32, {}, {3});
  const auto c10 = b.value(l2::Op::const_, l2::Type::i32, {}, {10});
  const auto c100 = b.value(l2::Op::const_, l2::Type::i32, {}, {100});
  const auto c200 = b.value(l2::Op::const_, l2::Type::i32, {}, {200});
  const auto is_nz = b.value(l2::Op::icmp, l2::Type::i1, {flag, z}, {static_cast<std::uint64_t>(ir::Pred::ne)});
  const l2::Builder::SuccArgs s0[] = {{ir::BlockId(1), {st0}}, {ir::BlockId(2), {st0}}};
  b.emit(l2::Op::cond_br, {}, one(is_nz), {}, 0, s0);

  const l2::Type ps[] = {l2::Type::state};
  const auto bb1 = b.begin_block(ps);
  const l2::Builder::SuccArgs s1[] = {{ir::BlockId(3), {b.param(bb1, 0), z, c100}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s1);

  const auto bb2 = b.begin_block(ps);
  const l2::Builder::SuccArgs s2[] = {{ir::BlockId(3), {b.param(bb2, 0), z, c200}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s2);

  // bb3: merge AND loop header (st, i, acc)
  const auto bb3 = b.begin_block(p0);
  const auto st3 = b.param(bb3, 0), i = b.param(bb3, 1), acc = b.param(bb3, 2);
  const auto more = b.value(l2::Op::icmp, l2::Type::i1, {i, n}, {static_cast<std::uint64_t>(ir::Pred::slt)});
  const auto odd = b.value(l2::Op::and_, l2::Type::i32, {i, c1});
  const auto is_even = b.value(l2::Op::icmp, l2::Type::i1, {odd, z}, {static_cast<std::uint64_t>(ir::Pred::eq)});
  const l2::Builder::SuccArgs s3[] = {{ir::BlockId(4), {st3}}, {ir::BlockId(8), {st3, acc}}};
  b.emit(l2::Op::cond_br, {}, one(more), {}, 0, s3);

  // bb4: inner diamond split
  const auto bb4 = b.begin_block(ps);
  const auto st4 = b.param(bb4, 0);
  const l2::Builder::SuccArgs s4[] = {{ir::BlockId(5), {st4}}, {ir::BlockId(6), {st4}}};
  b.emit(l2::Op::cond_br, {}, one(is_even), {}, 0, s4);

  // bb5: even arm (+10)
  const auto bb5 = b.begin_block(ps);
  const auto acc_e = b.value(l2::Op::add, l2::Type::i32, {acc, c10});
  const l2::Builder::SuccArgs s5[] = {{ir::BlockId(7), {b.param(bb5, 0), acc_e}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s5);

  // bb6: odd arm (+3)
  const auto bb6 = b.begin_block(ps);
  const auto acc_o = b.value(l2::Op::add, l2::Type::i32, {acc, c3});
  const l2::Builder::SuccArgs s6[] = {{ir::BlockId(7), {b.param(bb6, 0), acc_o}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s6);

  // bb7: inside_merge of loop bb3 -> back-edge to bb3
  const l2::Type p_acc[] = {l2::Type::state, l2::Type::i32};
  const auto bb7 = b.begin_block(p_acc);
  const auto i_next = b.value(l2::Op::add, l2::Type::i32, {i, c1});
  const l2::Builder::SuccArgs s7[] = {{ir::BlockId(3), {b.param(bb7, 0), i_next, b.param(bb7, 1)}}};
  b.emit(l2::Op::br, {}, {}, {}, 0, s7);

  // bb8: exit block
  const auto bb8 = b.begin_block(p_acc);
  const ir::ValueId r8[] = {b.param(bb8, 0), b.param(bb8, 1)};
  b.emit(l2::Op::ret, {}, r8);
  return b.finish({l2::Type::i32});
}

// ---- 28. call_own_aliases(x) -> i32 ----
// Exercises intra-TU direct calls AND address-of (Op::symbol + DataReloc) targeting:
//   - global function's export_name ("custom_export_fn") & alias ("aliased_fn")
//   - local function's alias ("loc_ctor_c2", modeling anonymous-namespace C1/C2)
//   - data export_name ("g_exp_data_pub") via both Op::symbol and DataReloc
l2::Function make_call_own_aliases(std::uint8_t pb) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  auto st = b.param(bb0, 0);
  const auto x = b.param(bb0, 1);

  const l2::Type cres[] = {l2::Type::state, l2::Type::i32};
  const std::uint64_t ind_imms[] = {0, 0, 0};

  // 1. Direct call to global function custom_orig (exported as "custom_export_fn"): 3*x + 5
  {
    const ir::ValueId cops[] = {st, x};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(ent::ref_custom_export), 0, 0, 0};
    const auto cn = b.emit(l2::Op::call, cres, cops, cimms);
    st = ir::ValueId(b.peek().node(cn).res0);
    const auto r1 = ir::ValueId(b.peek().node(cn).res0 + 1);

    // 2. Direct call to global alias ("aliased_fn"): 3*x + 5
    const ir::ValueId cops2[] = {st, x};
    const std::uint64_t cimms2[] = {static_cast<std::uint64_t>(ent::ref_aliased_fn), 0, 0, 0};
    const auto cn2 = b.emit(l2::Op::call, cres, cops2, cimms2);
    st = ir::ValueId(b.peek().node(cn2).res0);
    const auto r2 = ir::ValueId(b.peek().node(cn2).res0 + 1);

    // 3. Indirect call via Op::symbol(&aliased_fn): 3*x + 5
    const auto fp_sym = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::ref_aliased_fn)});
    const ir::ValueId cops3[] = {st, fp_sym, x};
    const auto cn3 = b.emit(l2::Op::call_ind, cres, cops3, ind_imms);
    st = ir::ValueId(b.peek().node(cn3).res0);
    const auto r3 = ir::ValueId(b.peek().node(cn3).res0 + 1);

    // 4. Indirect call via DataReloc slot pointing to "aliased_fn": 3*x + 5
    const auto slot_alias = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_fn_ptr_alias)});
    const auto fp_data = b.value(l2::Op::load, l2::Type::ptr, {st, slot_alias}, {0});
    const ir::ValueId cops4[] = {st, fp_data, x};
    const auto cn4 = b.emit(l2::Op::call_ind, cres, cops4, ind_imms);
    st = ir::ValueId(b.peek().node(cn4).res0);
    const auto r4 = ir::ValueId(b.peek().node(cn4).res0 + 1);

    // 5. Direct call to local alias ("loc_ctor_c2"): x + 500
    const ir::ValueId cops5[] = {st, x};
    const std::uint64_t cimms5[] = {static_cast<std::uint64_t>(ent::ref_loc_ctor_c2), 0, 0, 0};
    const auto cn5 = b.emit(l2::Op::call, cres, cops5, cimms5);
    st = ir::ValueId(b.peek().node(cn5).res0);
    const auto r5 = ir::ValueId(b.peek().node(cn5).res0 + 1);

    // 6. Indirect call via Op::symbol(&loc_ctor_c2) AND DataReloc slot pointing to "loc_ctor_c2": 2 * (x + 500)
    const auto fp_loc_sym =
        b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::ref_loc_ctor_c2)});
    const ir::ValueId cops6[] = {st, fp_loc_sym, x};
    const auto cn6 = b.emit(l2::Op::call_ind, cres, cops6, ind_imms);
    st = ir::ValueId(b.peek().node(cn6).res0);
    const auto r6 = ir::ValueId(b.peek().node(cn6).res0 + 1);

    const auto slot_loc =
        b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_fn_ptr_loc_c2)});
    const auto fp_loc_data = b.value(l2::Op::load, l2::Type::ptr, {st, slot_loc}, {0});
    const ir::ValueId cops7[] = {st, fp_loc_data, x};
    const auto cn7 = b.emit(l2::Op::call_ind, cres, cops7, ind_imms);
    st = ir::ValueId(b.peek().node(cn7).res0);
    const auto r7 = ir::ValueId(b.peek().node(cn7).res0 + 1);

    // 7. Data export_name ("g_exp_data_pub") via Op::symbol AND via DataReloc pointer: 33 + 33
    const auto p_exp_d =
        b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::ref_exp_data_pub)});
    const auto v_d1 = b.value(l2::Op::load, l2::Type::i32, {st, p_exp_d}, {0});
    const auto p_ptr_d =
        b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(ent::g_ptr_to_exp_data)});
    const auto ptr_d = b.value(l2::Op::load, l2::Type::ptr, {st, p_ptr_d}, {0});
    const auto v_d2 = b.value(l2::Op::load, l2::Type::i32, {st, ptr_d}, {0});

    // For x = 2: 4*(3*2+5) + 3*(2+500) + 33 + 33 = 44 + 1506 + 66 = 1616
    auto acc = b.value(l2::Op::add, l2::Type::i32, {r1, r2});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, r3});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, r4});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, r5});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, r6});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, r7});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, v_d1});
    acc = b.value(l2::Op::add, l2::Type::i32, {acc, v_d2});
    const ir::ValueId rops[] = {st, acc};
    b.emit(l2::Op::ret, {}, rops);
  }
  auto fn = b.finish({l2::Type::i32});
  fn.function_symbols = {ent::ref_aliased_fn, ent::ref_loc_ctor_c2};
  return fn;
}

l2::Function make_const_i32_fn(std::uint8_t pb, std::int32_t val) {
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state};
  const auto bb0 = b.begin_block(p0);
  const auto c = b.value(l2::Op::const_, l2::Type::i32, {}, {static_cast<std::uint64_t>(val)});
  const ir::ValueId rops[] = {b.param(bb0, 0), c};
  b.emit(l2::Op::ret, {}, rops);
  return b.finish({l2::Type::i32});
}

wasm::Unit build_core_unit(obj::target arch) {
  const std::uint8_t pb = (arch == obj::target::wasm64) ? 8u : 4u;
  wasm::Unit u;
  u.name = (pb == 8) ? "core_w64.o" : "core_w32.o";

  auto add_fn = [&](ir::EntityId id, std::string name, l2::Function body, obj::binding bind = obj::binding::global,
                    std::string export_nm = "", std::vector<std::string> aliases = {}) {
    u.functions.push_back({id, std::move(body), false, {}, std::move(aliases)});
    wasm::Symbol s;
    s.entity = id;
    s.name = std::move(name);
    s.bind = bind;
    s.export_name = std::move(export_nm);
    u.symbols.push_back(std::move(s));
  };

  add_fn(ent::arith_i32, "arith_i32", make_arith_i32(pb), obj::binding::global, "arith_i32");
  add_fn(ent::arith_i64, "arith_i64", make_arith_i64(pb), obj::binding::global, "arith_i64");
  add_fn(ent::narrow_ops, "narrow_ops", make_narrow_ops(pb), obj::binding::global, "narrow_ops");
  add_fn(ent::test_umulh, "test_umulh", make_test_umulh(pb), obj::binding::global, "test_umulh");
  add_fn(ent::test_fp, "test_fp", make_test_fp(pb), obj::binding::global, "test_fp");
  add_fn(ent::cfg_diamond, "cfg_diamond", make_cfg_diamond(pb), obj::binding::global, "cfg_diamond");
  add_fn(ent::cfg_nested_loop, "cfg_nested_loop", make_cfg_nested_loop(pb), obj::binding::global, "cfg_nested_loop");
  add_fn(ent::cfg_cyclic_swap, "cfg_cyclic_swap", make_cfg_cyclic_swap(pb), obj::binding::global, "cfg_cyclic_swap");
  add_fn(ent::cfg_same_target, "cfg_same_target", make_cfg_same_target(pb), obj::binding::global, "cfg_same_target");
  add_fn(ent::cfg_irreducible, "cfg_irreducible", make_cfg_irreducible(pb), obj::binding::global, "cfg_irreducible");
  add_fn(ent::cfg_merge_loop_header, "cfg_merge_loop_header", make_cfg_merge_loop_header(pb), obj::binding::global,
         "cfg_merge_loop_header");
  add_fn(ent::cfg_trap_nonvoid, "cfg_trap_nonvoid", make_cfg_trap_nonvoid(pb), obj::binding::global,
         "cfg_trap_nonvoid");
  // Deliberately place wrapper-generating function BEFORE relocated functions to verify body-index stability.
  add_fn(ent::custom_orig, "custom_orig", make_custom_orig(pb), obj::binding::global, "custom_export_fn",
         {"aliased_fn"});
  add_fn(ent::stack_helper, "stack_helper", make_stack_helper(pb), obj::binding::local);
  add_fn(ent::stack_align64, "stack_align64", make_stack_align64(pb), obj::binding::global, "stack_align64");
  add_fn(ent::recv_i32, "recv_i32", make_recv_i32(pb), obj::binding::local);
  add_fn(ent::call_sext_check, "call_sext_check", make_call_sext_check(pb), obj::binding::global, "call_sext_check");
  add_fn(ent::ind_fn_a, "ind_fn_a", make_ind_fn(pb, 100), obj::binding::local);
  add_fn(ent::ind_fn_b, "ind_fn_b", make_ind_fn(pb, 200), obj::binding::local);
  add_fn(ent::indirect_dispatch, "indirect_dispatch", make_indirect_dispatch(pb), obj::binding::global,
         "indirect_dispatch");
  add_fn(ent::data_and_bss, "data_and_bss", make_data_and_bss(pb), obj::binding::global, "data_and_bss");
  add_fn(ent::run_atomics, "run_atomics", make_run_atomics(pb), obj::binding::global, "run_atomics");
  add_fn(ent::ctor_p65535, "ctor_p65535", make_ctor_digit(pb, 3), obj::binding::local);
  add_fn(ent::ctor_p101, "ctor_p101", make_ctor_digit(pb, 1), obj::binding::local);
  add_fn(ent::ctor_p200, "ctor_p200", make_ctor_digit(pb, 2), obj::binding::local);
  add_fn(ent::run_ctors_check, "run_ctors_check", make_run_ctors_check(pb), obj::binding::global, "run_ctors_check");
  // Local function with local alias (models anonymous-namespace C1/C2 ctor alias).
  add_fn(ent::loc_ctor_c1, "loc_ctor_c1", make_ind_fn(pb, 500), obj::binding::local, "", {"loc_ctor_c2"});
  add_fn(ent::call_own_aliases, "call_own_aliases", make_call_own_aliases(pb), obj::binding::global,
         "call_own_aliases");
  // Local functions with export_name == name AND export_name != name (must both export on wasm-ld & link::wasm!).
  add_fn(ent::loc_export_same, "loc_export_same", make_const_i32_fn(pb, 77), obj::binding::local, "loc_export_same");
  add_fn(ent::loc_export_diff, "loc_export_diff", make_const_i32_fn(pb, 88), obj::binding::local,
         "loc_export_diff_pub");

  // External symbol __wasm_call_ctors (synthesized by both link::wasm and wasm-ld).
  {
    wasm::Symbol s;
    s.entity = ent::wasm_call_ctors;
    s.name = "__wasm_call_ctors";
    s.bind = obj::binding::global;
    u.symbols.push_back(std::move(s));
  }
  // Distinct EntityIds referencing intra-TU defined function, global alias, local alias, and data export_name.
  u.symbols.push_back({ent::ref_custom_export, "custom_orig", obj::binding::global});
  u.symbols.push_back({ent::ref_aliased_fn, "aliased_fn", obj::binding::global});
  u.symbols.push_back({ent::ref_loc_ctor_c2, "loc_ctor_c2", obj::binding::local});
  u.symbols.push_back({ent::ref_exp_data_pub, "g_exp_data_pub", obj::binding::global});

  // Static data definitions:
  // g_data_arr: int32_t[2] = {10, 42}
  {
    wasm::DataDef d;
    d.entity = ent::g_data_arr;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {10, 0, 0, 0, 42, 0, 0, 0};
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_data_arr, "g_data_arr", obj::binding::local});
  }
  // g_rodata_str: "ABC\0"
  {
    wasm::DataDef d;
    d.entity = ent::g_rodata_str;
    d.kind = wasm::DataKind::cstring;
    d.align = 1;
    d.bytes = {'A', 'B', 'C', 0};
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_rodata_str, "g_rodata_str", obj::binding::local});
  }
  // g_bss_counter: zero-initialized 4-byte .bss
  {
    wasm::DataDef d;
    d.entity = ent::g_bss_counter;
    d.kind = wasm::DataKind::bss;
    d.align = 4;
    d.size = 4;
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_bss_counter, "g_bss_counter", obj::binding::local});
  }
  // g_ptr_to_arr1: pointer to &g_data_arr + 4 (non-zero addend!)
  {
    wasm::DataDef d;
    d.entity = ent::g_ptr_to_arr1;
    d.kind = wasm::DataKind::data_const;
    d.align = pb;
    d.bytes.assign(pb, 0);
    d.relocs.push_back({0, ent::g_data_arr, 4, false});
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_ptr_to_arr1, "g_ptr_to_arr1", obj::binding::local});
  }
  // g_fn_ptr_b: function pointer to ind_fn_b (function_target = true!)
  {
    wasm::DataDef d;
    d.entity = ent::g_fn_ptr_b;
    d.kind = wasm::DataKind::data_const;
    d.align = pb;
    d.bytes.assign(pb, 0);
    d.relocs.push_back({0, ent::ind_fn_b, 0, true});
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_fn_ptr_b, "g_fn_ptr_b", obj::binding::local});
  }
  // g_ctor_trace: zero-initialized 4-byte .bss
  {
    wasm::DataDef d;
    d.entity = ent::g_ctor_trace;
    d.kind = wasm::DataKind::bss;
    d.align = 4;
    d.size = 4;
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_ctor_trace, "g_ctor_trace", obj::binding::local});
  }
  // g_atomic_buf: zero-initialized 32-byte .bss (align 8)
  {
    wasm::DataDef d;
    d.entity = ent::g_atomic_buf;
    d.kind = wasm::DataKind::bss;
    d.align = 8;
    d.size = 32;
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_atomic_buf, "g_atomic_buf", obj::binding::local});
  }
  // g_exp_data_orig with custom export_name "g_exp_data_pub" (= 33)
  {
    wasm::DataDef d;
    d.entity = ent::g_exp_data_orig;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {33, 0, 0, 0};
    u.data.push_back(std::move(d));
    wasm::Symbol s;
    s.entity = ent::g_exp_data_orig;
    s.name = "g_exp_data_orig";
    s.bind = obj::binding::global;
    s.export_name = "g_exp_data_pub";
    u.symbols.push_back(std::move(s));
  }
  // g_fn_ptr_alias: static DataReloc targeting global alias "aliased_fn" via distinct EntityId
  {
    wasm::DataDef d;
    d.entity = ent::g_fn_ptr_alias;
    d.kind = wasm::DataKind::data_const;
    d.align = pb;
    d.bytes.assign(pb, 0);
    d.relocs.push_back({0, ent::ref_aliased_fn, 0, true});
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_fn_ptr_alias, "g_fn_ptr_alias", obj::binding::local});
  }
  // g_fn_ptr_loc_c2: static DataReloc targeting local alias "loc_ctor_c2" via distinct EntityId
  {
    wasm::DataDef d;
    d.entity = ent::g_fn_ptr_loc_c2;
    d.kind = wasm::DataKind::data_const;
    d.align = pb;
    d.bytes.assign(pb, 0);
    d.relocs.push_back({0, ent::ref_loc_ctor_c2, 0, true});
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_fn_ptr_loc_c2, "g_fn_ptr_loc_c2", obj::binding::local});
  }
  // g_ptr_to_exp_data: static DataReloc targeting data export_name "g_exp_data_pub" via distinct EntityId
  {
    wasm::DataDef d;
    d.entity = ent::g_ptr_to_exp_data;
    d.kind = wasm::DataKind::data_const;
    d.align = pb;
    d.bytes.assign(pb, 0);
    d.relocs.push_back({0, ent::ref_exp_data_pub, 0, false});
    u.data.push_back(std::move(d));
    u.symbols.push_back({ent::g_ptr_to_exp_data, "g_ptr_to_exp_data", obj::binding::local});
  }
  // Local data symbols with export_name == name AND export_name != name
  {
    wasm::DataDef d;
    d.entity = ent::g_loc_data_same;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {11, 0, 0, 0};
    u.data.push_back(std::move(d));
    wasm::Symbol s;
    s.entity = ent::g_loc_data_same;
    s.name = "g_loc_data_same";
    s.bind = obj::binding::local;
    s.export_name = "g_loc_data_same";
    u.symbols.push_back(std::move(s));
  }
  {
    wasm::DataDef d;
    d.entity = ent::g_loc_data_diff;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {22, 0, 0, 0};
    u.data.push_back(std::move(d));
    wasm::Symbol s;
    s.entity = ent::g_loc_data_diff;
    s.name = "g_loc_data_diff";
    s.bind = obj::binding::local;
    s.export_name = "g_loc_data_diff_pub";
    u.symbols.push_back(std::move(s));
  }

  // WASM_INIT_FUNCS in deliberately unsorted order (65535, 101, 200) -> must run 101, 200, 65535 -> 123!
  auto add_init = [&](ir::EntityId fn_e, std::uint32_t prio) {
    wasm::DataDef d;
    d.kind = wasm::DataKind::init_func;
    d.init_priority = prio;
    d.relocs.push_back({0, fn_e, 0, true});
    u.data.push_back(std::move(d));
  };
  add_init(ent::ctor_p65535, 65535);
  add_init(ent::ctor_p101, 101);
  add_init(ent::ctor_p200, 200);

  return u;
}

// Multi-object COMDAT deduplication pair (shared weak function + shared weak data).
std::pair<wasm::Unit, wasm::Unit> build_comdat_pair(obj::target arch) {
  const std::uint8_t pb = (arch == obj::target::wasm64) ? 8u : 4u;
  constexpr auto e_shared_fn = eid(200);
  constexpr auto e_shared_val = eid(201);
  constexpr auto e_tu_b = eid(202);
  constexpr auto e_main_comdat = eid(203);

  auto make_shared_fn = [&]() {
    l2::Builder b;
    b.set_pointer_bytes(pb);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
    const auto bb0 = b.begin_block(p0);
    const auto st = b.param(bb0, 0), x = b.param(bb0, 1);
    const auto p = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(e_shared_val)});
    const auto v = b.value(l2::Op::load, l2::Type::i32, {st, p}, {0});
    const auto sum = b.value(l2::Op::add, l2::Type::i32, {x, v});
    const ir::ValueId rops[] = {st, sum};
    b.emit(l2::Op::ret, {}, rops);
    return b.finish({l2::Type::i32});
  };

  auto make_caller = [&](ir::EntityId target_fn, std::int32_t arg_v) {
    l2::Builder b;
    b.set_pointer_bytes(pb);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const auto st0 = b.param(bb0, 0);
    const auto ca = b.value(l2::Op::const_, l2::Type::i32, {}, {static_cast<std::uint64_t>(arg_v)});
    const l2::Type cres[] = {l2::Type::state, l2::Type::i32};
    const ir::ValueId cops[] = {st0, ca};
    const std::uint64_t imms1[] = {static_cast<std::uint64_t>(e_shared_fn), 0, 0, 0};
    const auto cn1 = b.emit(l2::Op::call, cres, cops, imms1);
    const auto st1 = ir::ValueId(b.peek().node(cn1).res0);
    const auto r1 = ir::ValueId(b.peek().node(cn1).res0 + 1);
    if (target_fn == ir::EntityId::none) {
      const ir::ValueId rops[] = {st1, r1};
      b.emit(l2::Op::ret, {}, rops);
    } else {
      const std::uint64_t imms2[] = {static_cast<std::uint64_t>(target_fn), 0, 0, 0};
      const auto cn2 = b.emit(l2::Op::call, cres, one(st1), imms2);
      const auto st2 = ir::ValueId(b.peek().node(cn2).res0);
      const auto r2 = ir::ValueId(b.peek().node(cn2).res0 + 1);
      const auto sum = b.value(l2::Op::add, l2::Type::i32, {r1, r2});
      const ir::ValueId rops[] = {st2, sum};
      b.emit(l2::Op::ret, {}, rops);
    }
    return b.finish({l2::Type::i32});
  };

  wasm::Unit ua;
  ua.name = (pb == 8) ? "comdat_a_w64.o" : "comdat_a_w32.o";
  ua.functions.push_back({e_shared_fn, make_shared_fn(), true, "grp_shared_fn"});
  ua.functions.push_back({e_main_comdat, make_caller(e_tu_b, 10), false});
  {
    wasm::DataDef d;
    d.entity = e_shared_val;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {30, 0, 0, 0};  // 30
    d.weak = true;
    d.comdat_group = "grp_shared_val";
    ua.data.push_back(std::move(d));
  }
  ua.symbols.push_back({e_shared_fn, "shared_comdat_fn", obj::binding::global});
  ua.symbols.push_back({e_shared_val, "shared_comdat_val", obj::binding::global});
  ua.symbols.push_back({e_tu_b, "tu_b_fn", obj::binding::global});
  {
    wasm::Symbol s;
    s.entity = e_main_comdat;
    s.name = "comdat_main";
    s.export_name = "comdat_main";
    ua.symbols.push_back(std::move(s));
  }

  wasm::Unit ub;
  ub.name = (pb == 8) ? "comdat_b_w64.o" : "comdat_b_w32.o";
  ub.functions.push_back({e_shared_fn, make_shared_fn(), true, "grp_shared_fn"});
  ub.functions.push_back({e_tu_b, make_caller(ir::EntityId::none, 20), false});
  {
    wasm::DataDef d;
    d.entity = e_shared_val;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {30, 0, 0, 0};
    d.weak = true;
    d.comdat_group = "grp_shared_val";
    ub.data.push_back(std::move(d));
  }
  ub.symbols.push_back({e_shared_fn, "shared_comdat_fn", obj::binding::global});
  ub.symbols.push_back({e_shared_val, "shared_comdat_val", obj::binding::global});
  ub.symbols.push_back({e_tu_b, "tu_b_fn", obj::binding::global});

  return {std::move(ua), std::move(ub)};
}

// Pure 0-alloca unit verifying env.__stack_pointer is NOT imported when unneeded.
wasm::Unit build_noalloc_unit(obj::target arch) {
  const std::uint8_t pb = (arch == obj::target::wasm64) ? 8u : 4u;
  constexpr auto e_add = eid(300);
  l2::Builder b;
  b.set_pointer_bytes(pb);
  const l2::Type p0[] = {l2::Type::state, l2::Type::i32, l2::Type::i32};
  const auto bb0 = b.begin_block(p0);
  const auto st = b.param(bb0, 0), x = b.param(bb0, 1), y = b.param(bb0, 2);
  const auto sum = b.value(l2::Op::add, l2::Type::i32, {x, y});
  const ir::ValueId rops[] = {st, sum};
  b.emit(l2::Op::ret, {}, rops);
  wasm::Unit u;
  u.name = (pb == 8) ? "noalloc_w64.o" : "noalloc_w32.o";
  u.functions.push_back({e_add, b.finish({l2::Type::i32})});
  wasm::Symbol s;
  s.entity = e_add;
  s.name = "add_pure";
  s.export_name = "add_pure";
  u.symbols.push_back(std::move(s));
  return u;
}

void write_bytes_file(const std::filesystem::path& p, std::span<const std::uint8_t> bytes) {
  std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
  check(ofs.good(), std::format("open output file '{}'", p.native_encoded_string()));
  ofs.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  check(ofs.good(), std::format("write output file '{}'", p.native_encoded_string()));
}

void test_in_process_suite(obj::target arch) {
  const bool is_64 = (arch == obj::target::wasm64);
  const std::uint8_t pb = is_64 ? 8u : 4u;

  // 1. Determinism, serialization, and disassembly check on MachineCode.
  {
    const auto fn = make_stack_align64(pb);
    auto mc1 = wasm::compile_function(fn);
    auto mc2 = wasm::compile_function(fn);
    check(mc1.has_value(), mc1 ? "ok" : mc1.error());
    check(mc2.has_value(), mc2 ? "ok" : mc2.error());
    check(*mc1 == *mc2, "compile_function is bit-deterministic");
    check(mc1->uses_stack_pointer, "alloca function sets uses_stack_pointer");
    check(mc1->uses_memory, "alloca function sets uses_memory");

    // Serialize/deserialize round-trip of MachineCode.
    engine::Sink sink;
    engine::serialize(sink, *mc1);
    engine::Source src(sink.bytes());
    const auto mc_rt = engine::deserialize<wasm::MachineCode>(src);
    check(!src.failed() && src.done(), "MachineCode deserializes cleanly");
    check(mc_rt == *mc1, "MachineCode serialize/deserialize round-trip equals original");

    const std::string dis = wasm::disassemble(*mc1, [](ir::EntityId e) {
      return std::format("ent_{}", static_cast<std::uint32_t>(e));
    });
    check(dis.contains(is_64 ? "wasm64" : "wasm32"), "disassemble includes pointer width");
    check(dis.contains("R_WASM_GLOBAL_INDEX_LEB"), "disassemble lists stack pointer reloc");
    check(dis.contains("R_WASM_FUNCTION_INDEX_LEB"), "disassemble lists direct call reloc");
  }

  // 2. Full core unit codegen + write_object/read_object round-trip + invariants + link::wasm.
  {
    const auto unit = build_core_unit(arch);
    auto o = wasm::codegen(unit, arch);
    check(o.has_value(), o ? "ok" : o.error().message);
    check(o->arch == arch, "obj::object arch matches requested target");
    check(o->wasm.has_value(), "obj::object carries obj::wasm::module");
    check(o->sections.empty(), "obj::object::sections left empty for Wasm");
    check(o->comdat_groups.empty(), "obj::object::comdat_groups left empty for Wasm");

    // Verify ALL 7 baseline target_features (+memory64 on wasm64 ONLY, NEVER on wasm32).
    check(o->wasm->target_features.has_value(), "target_features section emitted");
    std::set<std::string> feat_names;
    for (const auto& tf : *o->wasm->target_features) {
      check(tf.prefix == obj::wasm::feature_prefix::used, "target_feature uses '+' (used) prefix");
      feat_names.insert(tf.name);
    }
    const std::set<std::string> expected_feats = is_64
        ? std::set<std::string>{"bulk-memory", "bulk-memory-opt", "memory64", "multivalue", "mutable-globals",
                                "nontrapping-fptoint", "reference-types", "sign-ext"}
        : std::set<std::string>{"bulk-memory", "bulk-memory-opt", "multivalue", "mutable-globals",
                                "nontrapping-fptoint", "reference-types", "sign-ext"};
    check(feat_names == expected_feats, "exact baseline (+memory64 iff wasm64) target_features emitted");

    // Verify intra-TU alias/export references emit ZERO duplicate/undefined symbols, export_name != name
    // is encoded in the Export section WITHOUT polluting WASM_SYMBOL_TABLE, and local exports are consistent.
    {
      int def_aliased = 0, undef_aliased = 0;
      int sym_custom_exp = 0, sym_loc_diff_pub = 0;
      int def_loc_c2 = 0, undef_loc_c2 = 0;
      int def_exp_data = 0, undef_exp_data = 0;
      std::optional<std::uint32_t> custom_orig_fidx, loc_diff_fidx;
      bool saw_custom_orig_ok = false, saw_loc_same_ok = false, saw_loc_diff_ok = false, saw_arith_no_strip = false;
      for (const auto& sym : o->wasm->linking->symbols) {
        const auto nm = obj::wasm::symbol_display_name(*o->wasm, sym);
        if (nm == "aliased_fn") sym.is_undefined() ? ++undef_aliased : ++def_aliased;
        if (nm == "custom_export_fn") ++sym_custom_exp;
        if (nm == "loc_export_diff_pub") ++sym_loc_diff_pub;
        if (nm == "loc_ctor_c2") sym.is_undefined() ? ++undef_loc_c2 : ++def_loc_c2;
        if (nm == "g_exp_data_pub") sym.is_undefined() ? ++undef_exp_data : ++def_exp_data;
        if (nm == "custom_orig") {
          saw_custom_orig_ok = !sym.is_local() && sym.is_exported() && sym.is_no_strip();
          custom_orig_fidx = sym.index;
        }
        if (nm == "loc_export_same") {
          saw_loc_same_ok = !sym.is_local() && sym.is_exported() && sym.is_no_strip();
        }
        if (nm == "loc_export_diff") {
          saw_loc_diff_ok = !sym.is_local() && sym.is_exported() && sym.is_no_strip();
          loc_diff_fidx = sym.index;
        }
        if (nm == "arith_i32") {
          saw_arith_no_strip = sym.is_exported() && sym.is_no_strip();
        }
      }
      bool saw_custom_exp_entry = false, saw_loc_diff_exp_entry = false;
      for (const auto& ex : o->wasm->exports) {
        if (ex.name == "custom_export_fn" && ex.kind == obj::wasm::external_kind::func && custom_orig_fidx &&
            ex.index == *custom_orig_fidx)
          saw_custom_exp_entry = true;
        if (ex.name == "loc_export_diff_pub" && ex.kind == obj::wasm::external_kind::func && loc_diff_fidx &&
            ex.index == *loc_diff_fidx)
          saw_loc_diff_exp_entry = true;
      }
      check(def_aliased == 1 && undef_aliased == 0, "aliased_fn defined once with zero spurious undef");
      check(sym_custom_exp == 0 && saw_custom_orig_ok && saw_custom_exp_entry,
            "export_name != name uses Export section without polluting WASM_SYMBOL_TABLE");
      check(sym_loc_diff_pub == 0 && saw_loc_diff_ok && saw_loc_diff_exp_entry,
            "local export_name != name uses Export section without polluting WASM_SYMBOL_TABLE");
      check(def_loc_c2 == 1 && undef_loc_c2 == 0, "local alias loc_ctor_c2 defined once with zero spurious undef");
      check(def_exp_data == 1 && undef_exp_data == 0, "g_exp_data_pub defined once with zero spurious undef");
      check(saw_loc_same_ok, "local export_name == name promoted with exported|no_strip");
      check(saw_arith_no_strip, "global export_name == name sets exported|no_strip");
    }

    // Verify .bss segments are active zero-filled segments and NEVER WASM_SYM_BINDING_COMMON.
    check(o->wasm->linking.has_value(), "linking v2 section present");
    bool saw_bss_seg = false;
    for (std::size_t i = 0; i < o->wasm->linking->segments.size(); ++i) {
      if (o->wasm->linking->segments[i].name.starts_with(".bss.")) {
        saw_bss_seg = true;
        check(o->wasm->data[i].mode == obj::wasm::data_mode::active_mem0, ".bss segment is active_mem0");
        check(std::ranges::all_of(o->wasm->data[i].bytes, [](std::uint8_t b) { return b == 0; }),
              ".bss segment is zero-filled");
      }
    }
    check(saw_bss_seg, "at least one .bss segment emitted");
    for (const auto& sym : o->wasm->linking->symbols) {
      check(!sym.is_common(), "never emits 2-field WASM_SYM_BINDING_COMMON");
    }

    // Verify WASM_INIT_FUNCS count & priorities.
    check(o->wasm->linking->init_funcs.size() == 3, "3 init_funcs recorded");

    // Verify write_object -> read_object exact round-trip equality!
    auto raw = obj::wasm::write_object(*o);
    check(raw.has_value(), raw ? "ok" : raw.error());
    auto rt = obj::wasm::read_object(*raw, o->name);
    check(rt.has_value(), rt ? "ok" : rt.error());
    check(*rt == *o, "obj::wasm write_object/read_object exact round-trip equality");

    // Link with native link::wasm.
    link_wasm::options opts;
    opts.no_entry = true;
    opts.exports = {"aliased_fn"};
    const obj::object objs[] = {*o};
    auto linked = link_wasm::link(objs, opts);
    check(linked.has_value(), linked ? "ok" : linked.error());
    check(linked->size() > 8, "linked Wasm module non-empty");
  }

  // 3. Zero-alloca object omits env.__stack_pointer import.
  {
    const auto u = build_noalloc_unit(arch);
    auto o = wasm::codegen(u, arch);
    check(o.has_value(), o ? "ok" : o.error().message);
    for (const auto& imp : o->wasm->imports) {
      check(imp.field_name != "__stack_pointer", "0-alloca object does not import __stack_pointer");
      check(imp.field_name != "__indirect_function_table", "pure object does not import indirect table");
    }
  }

  // 4. Multi-object COMDAT dedup in-process link check.
  {
    auto [ua, ub] = build_comdat_pair(arch);
    auto oa = wasm::codegen(ua, arch);
    auto ob = wasm::codegen(ub, arch);
    check(oa.has_value(), oa ? "ok" : oa.error().message);
    check(ob.has_value(), ob ? "ok" : ob.error().message);
    check(oa->wasm->linking->comdats.size() == 2, "object A emits 2 COMDAT groups (func + data)");
    check(ob->wasm->linking->comdats.size() == 2, "object B emits 2 COMDAT groups (func + data)");
    link_wasm::options opts;
    opts.no_entry = true;
    const obj::object objs[] = {*oa, *ob};
    auto linked = link_wasm::link(objs, opts);
    check(linked.has_value(), linked ? "ok" : linked.error());
  }

  // 5. Custom import_module / import_name + Symbol::signature for address-only extern function.
  {
    constexpr auto e_caller = eid(400);
    constexpr auto e_wasi = eid(401);
    constexpr auto e_addr_only = eid(402);

    l2::Builder b;
    b.set_pointer_bytes(pb);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
    const auto bb0 = b.begin_block(p0);
    const auto st0 = b.param(bb0, 0), code = b.param(bb0, 1);
    const l2::Type cres[] = {l2::Type::state};
    const ir::ValueId cops[] = {st0, code};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(e_wasi), 0, 0, 0};
    const auto cn = b.emit(l2::Op::call, cres, cops, cimms);
    const auto st1 = ir::ValueId(b.peek().node(cn).res0);
    const auto fptr = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(e_addr_only)});
    const auto p_int = b.value(l2::Op::ptr2int, l2::ptr_int(pb), {fptr});
    const auto p32 = (pb == 8) ? b.value(l2::Op::trunc, l2::Type::i32, {p_int}) : p_int;
    const ir::ValueId rops[] = {st1, p32};
    b.emit(l2::Op::ret, {}, rops);
    auto fn = b.finish({l2::Type::i32});
    fn.function_symbols = {e_addr_only};

    wasm::Unit u;
    u.name = "imports_test.o";
    u.functions.push_back({e_caller, std::move(fn)});
    u.symbols.push_back({e_caller, "call_wasi", obj::binding::global});
    {
      wasm::Symbol sw;
      sw.entity = e_wasi;
      sw.name = "my_proc_exit";
      sw.import_module = "wasi_snapshot_preview1";
      sw.import_name = "proc_exit";
      u.symbols.push_back(std::move(sw));
    }
    {
      wasm::Symbol sa;
      sa.entity = e_addr_only;
      sa.name = "addr_only_ext";
      sa.signature = obj::wasm::func_type{{obj::wasm::val_type::i32()}, {obj::wasm::val_type::i64()}};
      u.symbols.push_back(std::move(sa));
    }
    auto o = wasm::codegen(u, arch);
    check(o.has_value(), o ? "ok" : o.error().message);
    bool saw_wasi_imp = false;
    bool saw_addr_sig = false;
    for (const auto& imp : o->wasm->imports) {
      if (imp.kind == obj::wasm::external_kind::func && imp.module_name == "wasi_snapshot_preview1" &&
          imp.field_name == "proc_exit") {
        saw_wasi_imp = true;
      }
      if (imp.kind == obj::wasm::external_kind::func && imp.field_name == "addr_only_ext") {
        const auto& sig = o->wasm->types[imp.type_index];
        saw_addr_sig = (sig == obj::wasm::func_type{{obj::wasm::val_type::i32()}, {obj::wasm::val_type::i64()}});
      }
    }
    check(saw_wasi_imp, "custom import_module + import_name emitted on import_entry");
    check(saw_addr_sig, "Symbol::signature used for address-only extern function import");

    auto raw = obj::wasm::write_object(*o);
    check(raw.has_value(), raw ? "ok" : raw.error());
    auto rt = obj::wasm::read_object(*raw, o->name);
    check(rt.has_value() && *rt == *o, "custom import object round-trips cleanly");
  }

  // 6. Undefined weak_reference merge lattice (strong dominates weak; weak+weak stays weak)
  //    and non-null-terminated DataKind::cstring omits WASM_SEG_FLAG_STRINGS.
  {
    constexpr auto e_fn = eid(420);
    constexpr auto e_fn_s = eid(421);
    constexpr auto e_fn_w = eid(422);
    constexpr auto e_fn_w1 = eid(423);
    constexpr auto e_fn_w2 = eid(424);
    constexpr auto e_d_s = eid(425);
    constexpr auto e_d_w = eid(426);
    constexpr auto e_d_w1 = eid(427);
    constexpr auto e_d_w2 = eid(428);
    constexpr auto e_bad_cstr = eid(429);

    auto run_merge = [&](bool strong_first) {
      l2::Builder b;
      b.set_pointer_bytes(pb);
      const l2::Type p0[] = {l2::Type::state};
      const auto bb0 = b.begin_block(p0);
      auto st = b.param(bb0, 0);
      const l2::Type cres[] = {l2::Type::state};
      auto emit_call = [&](ir::EntityId target) {
        const std::uint64_t cimms[] = {static_cast<std::uint64_t>(target), 0, 0, 0};
        const auto cn = b.emit(l2::Op::call, cres, one(st), cimms);
        st = ir::ValueId(b.peek().node(cn).res0);
      };
      if (strong_first) {
        emit_call(e_fn_s);
        emit_call(e_fn_w);
      } else {
        emit_call(e_fn_w);
        emit_call(e_fn_s);
      }
      emit_call(e_fn_w1);
      emit_call(e_fn_w2);
      const auto p1 = b.value(l2::Op::symbol, l2::Type::ptr, {},
                              {static_cast<std::uint64_t>(strong_first ? e_d_s : e_d_w)});
      const auto p2 = b.value(l2::Op::symbol, l2::Type::ptr, {},
                              {static_cast<std::uint64_t>(strong_first ? e_d_w : e_d_s)});
      const auto p3 = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(e_d_w1)});
      const auto p4 = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(e_d_w2)});
      const auto v1 = b.value(l2::Op::load, l2::Type::i32, {st, p1}, {0});
      const auto v2 = b.value(l2::Op::load, l2::Type::i32, {st, p2}, {0});
      const auto v3 = b.value(l2::Op::load, l2::Type::i32, {st, p3}, {0});
      const auto v4 = b.value(l2::Op::load, l2::Type::i32, {st, p4}, {0});
      auto s12 = b.value(l2::Op::add, l2::Type::i32, {v1, v2});
      auto s34 = b.value(l2::Op::add, l2::Type::i32, {v3, v4});
      auto sum = b.value(l2::Op::add, l2::Type::i32, {s12, s34});
      const ir::ValueId rops[] = {st, sum};
      b.emit(l2::Op::ret, {}, rops);

      wasm::Unit u;
      u.name = "weak_merge.o";
      u.functions.push_back({e_fn, b.finish({l2::Type::i32})});
      {
        wasm::DataDef d;
        d.entity = e_bad_cstr;
        d.kind = wasm::DataKind::cstring;
        d.align = 1;
        d.bytes = {'n', 'o', 'n', 'u', 'l'};  // intentionally not null-terminated
        u.data.push_back(std::move(d));
      }
      u.symbols.push_back({e_fn, "merge_driver", obj::binding::global});
      u.symbols.push_back({e_fn_s, "mix_fn", obj::binding::global, false});
      u.symbols.push_back({e_fn_w, "mix_fn", obj::binding::global, true});
      u.symbols.push_back({e_fn_w1, "all_weak_fn", obj::binding::global, true});
      u.symbols.push_back({e_fn_w2, "all_weak_fn", obj::binding::global, true});
      u.symbols.push_back({e_d_s, "mix_data", obj::binding::global, false});
      u.symbols.push_back({e_d_w, "mix_data", obj::binding::global, true});
      u.symbols.push_back({e_d_w1, "all_weak_data", obj::binding::global, true});
      u.symbols.push_back({e_d_w2, "all_weak_data", obj::binding::global, true});
      u.symbols.push_back({e_bad_cstr, "non_nul_cstr", obj::binding::local});

      auto o = wasm::codegen(u, arch);
      check(o.has_value(), o ? "ok" : o.error().message);
      bool mix_fn_strong = false, weak_fn_weak = false, mix_data_strong = false, weak_data_weak = false;
      for (const auto& sym : o->wasm->linking->symbols) {
        const auto nm = obj::wasm::symbol_display_name(*o->wasm, sym);
        if (nm == "mix_fn") mix_fn_strong = sym.is_undefined() && !sym.is_weak();
        if (nm == "all_weak_fn") weak_fn_weak = sym.is_undefined() && sym.is_weak();
        if (nm == "mix_data") mix_data_strong = sym.is_undefined() && !sym.is_weak();
        if (nm == "all_weak_data") weak_data_weak = sym.is_undefined() && sym.is_weak();
      }
      check(mix_fn_strong, "strong+weak undef func merges to strong");
      check(weak_fn_weak, "weak+weak undef func stays weak");
      check(mix_data_strong, "strong+weak undef data merges to strong");
      check(weak_data_weak, "weak+weak undef data stays weak");
      check(o->wasm->linking->segments.size() == 1 &&
                (o->wasm->linking->segments[0].flags & obj::wasm::segment_flags::strings) == 0u,
            "non-null-terminated cstring omits WASM_SEG_FLAG_STRINGS");
    };
    run_merge(true);
    run_merge(false);
  }

  // 7. Strictly block-local dead-local reuse keeps local count bounded under >120k SSA values
  //    (avoiding Wasm's 50,000-local validation ceiling) while preserving loop-carried & dead-def safety.
  {
    l2::Builder b;
    b.set_pointer_bytes(pb);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
    const auto bb0 = b.begin_block(p0);
    const auto st0 = b.param(bb0, 0);
    auto acc = b.param(bb0, 1);
    for (std::uint32_t i = 0; i < 60000u; ++i) {
      const auto k = b.value(l2::Op::const_, l2::Type::i32, {}, {1});
      acc = b.value(l2::Op::add, l2::Type::i32, {acc, k});
    }
    // Also exercise multi-use (`add acc, acc`) and an unused result in the same block.
    const auto doubled = b.value(l2::Op::add, l2::Type::i32, {acc, acc});
    (void)b.value(l2::Op::const_, l2::Type::i32, {}, {999});
    const ir::ValueId rops[] = {st0, doubled};
    b.emit(l2::Op::ret, {}, rops);
    const auto fn = b.finish({l2::Type::i32});
    auto mc = wasm::compile_function(fn);
    check(mc.has_value(), mc ? "ok" : mc.error());
    std::uint64_t total_locals = 0;
    if (mc) {
      for (const auto& run : mc->locals) total_locals += run.count;
    }
    check(total_locals < 20u,
          std::format("dead-local reuse compresses >120k SSA values to <20 locals (got {})", total_locals));
  }
}

void test_negative_errors() {
  // 1. Reject unlegalized i128.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i128};
    const auto bb0 = b.begin_block(p0);
    const ir::ValueId rops[] = {b.param(bb0, 0), b.param(bb0, 1)};
    b.emit(l2::Op::ret, {}, rops);
    const auto res = wasm::compile_function(b.finish({l2::Type::i128}));
    check(!res.has_value(), "compile_function rejects i128");
  }
  // 2. Reject unlegalized f128 & f80.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state, l2::Type::f128};
    const auto bb0 = b.begin_block(p0);
    const ir::ValueId rops[] = {b.param(bb0, 0), b.param(bb0, 1)};
    b.emit(l2::Op::ret, {}, rops);
    check(!wasm::compile_function(b.finish({l2::Type::f128})).has_value(), "compile_function rejects f128");
  }
  {
    l2::Builder b;
    b.set_pointer_bytes(8);
    const l2::Type p0[] = {l2::Type::state, l2::Type::f80};
    const auto bb0 = b.begin_block(p0);
    const ir::ValueId rops[] = {b.param(bb0, 0), b.param(bb0, 1)};
    b.emit(l2::Op::ret, {}, rops);
    check(!wasm::compile_function(b.finish({l2::Type::f80})).has_value(), "compile_function rejects f80");
  }
  // 3. Reject non-Wasm ops: va_start, int3.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state, l2::Type::ptr};
    const auto bb0 = b.begin_block(p0);
    const auto st1 = b.value(l2::Op::va_start, l2::Type::state, {b.param(bb0, 0), b.param(bb0, 1)});
    b.emit(l2::Op::ret, {}, one(st1));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects va_start");
  }
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const auto st1 = b.value(l2::Op::int3, l2::Type::state, {b.param(bb0, 0)});
    b.emit(l2::Op::ret, {}, one(st1));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects int3");
  }
  // 4. Reject call_ind with non-ptr callee.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i32};
    const auto bb0 = b.begin_block(p0);
    const l2::Type cres[] = {l2::Type::state};
    const ir::ValueId cops[] = {b.param(bb0, 0), b.param(bb0, 1)};
    const std::uint64_t cimms[] = {0, 0, 0};
    const auto cn = b.emit(l2::Op::call_ind, cres, cops, cimms);
    const auto st1 = ir::ValueId(b.peek().node(cn).res0);
    b.emit(l2::Op::ret, {}, one(st1));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects non-ptr call_ind callee");
  }
  // 5. Reject non-power-of-two alloca alignment.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const auto st0 = b.param(bb0, 0);
    (void)b.value(l2::Op::alloca, l2::Type::ptr, {}, {16, 12, 0});
    b.emit(l2::Op::ret, {}, one(st0));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects non-pow2 alloca align");
  }
  // 6. Reject assemble mismatches: non-Wasm arch, pointer_bytes mismatch, duplicate definitions.
  {
    const auto u32 = build_noalloc_unit(obj::target::wasm32);
    check(!wasm::codegen(u32, obj::target::x86_64_linux).has_value(), "codegen rejects non-Wasm arch");
    check(!wasm::codegen(u32, obj::target::wasm64).has_value(), "assemble rejects pointer_bytes vs arch mismatch");

    auto dup = u32;
    dup.functions.push_back(dup.functions[0]);
    check(!wasm::codegen(dup, obj::target::wasm32).has_value(), "assemble rejects duplicate function definition");
  }
  // 7. Reject init_func targeting non-void function or malformed relocs.
  {
    auto u = build_noalloc_unit(obj::target::wasm32);
    wasm::DataDef bad_init;
    bad_init.kind = wasm::DataKind::init_func;
    bad_init.relocs.push_back({0, u.functions[0].entity, 0, true});
    u.data.push_back(std::move(bad_init));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects non-void init_func target");
  }
  {
    auto u = build_noalloc_unit(obj::target::wasm32);
    wasm::DataDef bad_init;
    bad_init.kind = wasm::DataKind::init_func;
    bad_init.relocs.push_back({0, u.functions[0].entity, 4, true});
    u.data.push_back(std::move(bad_init));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects init_func with non-zero addend");
  }
  {
    auto u = build_noalloc_unit(obj::target::wasm32);
    wasm::DataDef bad_init;
    bad_init.kind = wasm::DataKind::init_func;
    bad_init.relocs.push_back({0, u.functions[0].entity, 0, false});
    u.data.push_back(std::move(bad_init));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects init_func with function_target=false");
  }
  // 8. Reject CodeReloc uint32_t offset wraparound (no OOB heap write / crash!).
  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const bool is_64 = (arch == obj::target::wasm64);
    wasm::MachineCode mc;
    mc.pointer_bytes = is_64 ? 8u : 4u;
    mc.expr = {0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x0B};
    mc.relocs.push_back({0xFFFF'FFFCu, wasm::RelocKind::function_index_leb, eid(1), 0, 0});
    wasm::CompiledFunction cf{eid(1), std::move(mc)};
    wasm::Symbol s{eid(1), "f", obj::binding::global};
    check(!wasm::assemble("oob.o", {&cf, 1}, {}, {&s, 1}, arch).has_value(),
          "assemble rejects uint32_t wraparound CodeReloc::offset");
  }
  // 9. Reject wasm64 alloca alignment == 1ULL << 63 (no -INT64_MIN UB!) and oversized frame_size.
  {
    l2::Builder b;
    b.set_pointer_bytes(8);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    (void)b.value(l2::Op::alloca, l2::Type::ptr, {}, {1, 1ULL << 63, 0});
    b.emit(l2::Op::ret, {}, one(b.param(bb0, 0)));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects wasm64 alloca align 2^63");
  }
  {
    l2::Builder b;
    b.set_pointer_bytes(8);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    (void)b.value(l2::Op::alloca, l2::Type::ptr, {}, {0x8000'0000'0000'0000ULL, 16, 0});
    b.emit(l2::Op::ret, {}, one(b.param(bb0, 0)));
    check(!wasm::compile_function(b.finish({})).has_value(), "compile_function rejects wasm64 frame_size > INT64_MAX");
  }
  // 10. Reject DataKind::bss with non-empty relocs or non-empty bytes, and DataDef::size > UINT32_MAX.
  {
    wasm::Unit u;
    u.name = "bad_bss.o";
    wasm::DataDef d;
    d.entity = eid(501);
    d.kind = wasm::DataKind::bss;
    d.align = 4;
    d.size = 4;
    d.relocs.push_back({0, eid(502), 0, false});
    u.data.push_back(std::move(d));
    u.symbols.push_back({eid(501), "bss_reloc", obj::binding::global});
    u.symbols.push_back({eid(502), "ext_d", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects DataKind::bss with relocs");
  }
  {
    wasm::Unit u;
    u.name = "bad_bss_bytes.o";
    wasm::DataDef d;
    d.entity = eid(503);
    d.kind = wasm::DataKind::bss;
    d.align = 4;
    d.size = 4;
    d.bytes = {1, 2, 3, 4};
    u.data.push_back(std::move(d));
    u.symbols.push_back({eid(503), "bss_bytes", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects DataKind::bss with bytes");
  }
  {
    wasm::Unit u;
    u.name = "huge_data.o";
    wasm::DataDef d;
    d.entity = eid(504);
    d.kind = wasm::DataKind::bss;
    d.align = 4;
    d.size = (std::uint64_t{1} << 32) + 4u;
    u.data.push_back(std::move(d));
    u.symbols.push_back({eid(504), "huge_bss", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm64).has_value(), "assemble rejects DataDef::size > UINT32_MAX");
  }
  // 11. Reject DataDef export_name collisions and local export_name collisions.
  {
    wasm::Unit u;
    u.name = "data_exp_collide.o";
    wasm::DataDef d1;
    d1.entity = eid(510);
    d1.kind = wasm::DataKind::data;
    d1.align = 4;
    d1.bytes = {1, 0, 0, 0};
    wasm::DataDef d2 = d1;
    d2.entity = eid(511);
    u.data.push_back(d1);
    u.data.push_back(d2);
    wasm::Symbol s1{eid(510), "d_one", obj::binding::global};
    s1.export_name = "d_two";
    wasm::Symbol s2{eid(511), "d_two", obj::binding::global};
    u.symbols.push_back(std::move(s1));
    u.symbols.push_back(std::move(s2));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects DataDef export_name collision");
  }
  {
    wasm::Unit u;
    u.name = "loc_exp_collide.o";
    u.functions.push_back({eid(512), make_const_i32_fn(4, 1)});
    u.functions.push_back({eid(513), make_const_i32_fn(4, 2)});
    wasm::Symbol s1{eid(512), "same_pub", obj::binding::local};
    s1.export_name = "same_pub";
    wasm::Symbol s2{eid(513), "same_pub", obj::binding::local};
    s2.export_name = "same_pub";
    u.symbols.push_back(std::move(s1));
    u.symbols.push_back(std::move(s2));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(), "assemble rejects colliding local export_name == name");
  }
  // 12. Reject conflicting import_module and conflicting import_name on undefined function.
  for (const bool test_mod : {true, false}) {
    constexpr auto e_c = eid(520), e_u1 = eid(521), e_u2 = eid(522);
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const l2::Type cres[] = {l2::Type::state};
    const std::uint64_t c1[] = {static_cast<std::uint64_t>(e_u1), 0, 0, 0};
    const auto n1 = b.emit(l2::Op::call, cres, one(b.param(bb0, 0)), c1);
    const auto st1 = ir::ValueId(b.peek().node(n1).res0);
    const std::uint64_t c2[] = {static_cast<std::uint64_t>(e_u2), 0, 0, 0};
    const auto n2 = b.emit(l2::Op::call, cres, one(st1), c2);
    b.emit(l2::Op::ret, {}, one(ir::ValueId(b.peek().node(n2).res0)));
    wasm::Unit u;
    u.name = "imp_conflict.o";
    u.functions.push_back({e_c, b.finish({})});
    u.symbols.push_back({e_c, "caller", obj::binding::global});
    wasm::Symbol s1{e_u1, "ext_f", obj::binding::global};
    wasm::Symbol s2{e_u2, "ext_f", obj::binding::global};
    if (test_mod) {
      s1.import_module = "modA";
      s2.import_module = "modB";
    } else {
      s1.import_name = "impA";
      s2.import_name = "impB";
    }
    u.symbols.push_back(std::move(s1));
    u.symbols.push_back(std::move(s2));
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          test_mod ? "assemble rejects conflicting import_module" : "assemble rejects conflicting import_name");
  }
  // 13. Reject non-zero addend on table_index_sleb, table_index_sleb64, and DataReloc(function_target=true).
  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const bool is_64 = (arch == obj::target::wasm64);
    wasm::MachineCode mc;
    mc.pointer_bytes = is_64 ? 8u : 4u;
    mc.expr.assign(is_64 ? 12u : 7u, 0x01);
    mc.expr.back() = 0x0B;
    mc.relocs.push_back({0u, is_64 ? wasm::RelocKind::table_index_sleb64 : wasm::RelocKind::table_index_sleb,
                         eid(530), 4, 0});
    wasm::CompiledFunction cf{eid(530), std::move(mc)};
    wasm::Symbol s{eid(530), "fn_t", obj::binding::global};
    check(!wasm::assemble("tbl_addend.o", {&cf, 1}, {}, {&s, 1}, arch).has_value(),
          "assemble rejects non-zero addend on table_index_sleb/sleb64");
  }
  {
    wasm::Unit u = build_noalloc_unit(obj::target::wasm32);
    wasm::DataDef d;
    d.entity = eid(531);
    d.kind = wasm::DataKind::data_const;
    d.align = 4;
    d.bytes = {0, 0, 0, 0};
    d.relocs.push_back({0, u.functions[0].entity, 4, true});
    u.data.push_back(std::move(d));
    u.symbols.push_back({eid(531), "bad_fn_slot", obj::binding::local});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          "assemble rejects non-zero addend on DataReloc(function_target=true)");
  }
  // 14. Reject mismatched direct-call signature against same-TU defined function (same EntityId & cross-entity).
  for (const bool same_entity : {true, false}) {
    constexpr auto e_def = eid(540), e_caller = eid(541), e_ref = eid(542);
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const l2::Type cres[] = {l2::Type::state, l2::Type::i64};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(same_entity ? e_def : e_ref), 0, 0, 0};
    const auto cn = b.emit(l2::Op::call, cres, one(b.param(bb0, 0)), cimms);
    const ir::ValueId rops[] = {ir::ValueId(b.peek().node(cn).res0), ir::ValueId(b.peek().node(cn).res0 + 1)};
    b.emit(l2::Op::ret, {}, rops);
    wasm::Unit u;
    u.name = "sig_mismatch.o";
    u.functions.push_back({e_def, make_const_i32_fn(4, 1)});
    u.functions.push_back({e_caller, b.finish({l2::Type::i64})});
    u.symbols.push_back({e_def, "def_fn", obj::binding::global});
    u.symbols.push_back({e_caller, "bad_caller", obj::binding::global});
    if (!same_entity) u.symbols.push_back({e_ref, "def_fn", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          same_entity ? "assemble rejects mismatched direct call signature (same EntityId)"
                      : "assemble rejects mismatched direct call signature (cross-entity)");
  }
  // 15. Reject unsorted f.function_symbols in compile_function.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    b.emit(l2::Op::ret, {}, one(b.param(bb0, 0)));
    auto fn = b.finish({});
    fn.function_symbols = {eid(20), eid(10)};
    check(!wasm::compile_function(fn).has_value(), "compile_function rejects unsorted function_symbols");
  }
  // 16. Reject cross-kind collisions: func ref -> data export_name, and data ref -> func alias wrapper.
  {
    constexpr auto e_d = eid(550), e_c = eid(551), e_ref = eid(552);
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const l2::Type cres[] = {l2::Type::state};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(e_ref), 0, 0, 0};
    const auto cn = b.emit(l2::Op::call, cres, one(b.param(bb0, 0)), cimms);
    b.emit(l2::Op::ret, {}, one(ir::ValueId(b.peek().node(cn).res0)));
    wasm::Unit u;
    u.name = "xkind_fn_to_data_exp.o";
    u.functions.push_back({e_c, b.finish({})});
    wasm::DataDef d;
    d.entity = e_d;
    d.kind = wasm::DataKind::data;
    d.align = 4;
    d.bytes = {1, 0, 0, 0};
    u.data.push_back(std::move(d));
    wasm::Symbol sd{e_d, "d_orig", obj::binding::global};
    sd.export_name = "d_pub";
    u.symbols.push_back(std::move(sd));
    u.symbols.push_back({e_c, "caller", obj::binding::global});
    u.symbols.push_back({e_ref, "d_pub", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          "assemble rejects function reference matching data export_name");
  }
  {
    constexpr auto e_f = eid(553), e_c = eid(554), e_ref = eid(555);
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const auto p = b.value(l2::Op::symbol, l2::Type::ptr, {}, {static_cast<std::uint64_t>(e_ref)});
    const auto v = b.value(l2::Op::load, l2::Type::i32, {b.param(bb0, 0), p}, {0});
    const ir::ValueId rops[] = {b.param(bb0, 0), v};
    b.emit(l2::Op::ret, {}, rops);
    wasm::Unit u;
    u.name = "xkind_data_to_fn_alias.o";
    u.functions.push_back({e_f, make_const_i32_fn(4, 1), false, {}, {"fn_alias_sym"}});
    u.functions.push_back({e_c, b.finish({l2::Type::i32})});
    u.symbols.push_back({e_f, "fn_orig", obj::binding::global});
    u.symbols.push_back({e_c, "reader", obj::binding::global});
    u.symbols.push_back({e_ref, "fn_alias_sym", obj::binding::global});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          "assemble rejects data reference matching function alias wrapper");
  }
  // 17. Reject mismatched direct-call signature against global and local function alias wrappers.
  for (const bool is_local : {false, true}) {
    constexpr auto e_def = eid(560), e_caller = eid(561), e_ref = eid(562);
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type p0[] = {l2::Type::state};
    const auto bb0 = b.begin_block(p0);
    const l2::Type cres[] = {l2::Type::state, l2::Type::i64};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(e_ref), 0, 0, 0};
    const auto cn = b.emit(l2::Op::call, cres, one(b.param(bb0, 0)), cimms);
    const ir::ValueId rops[] = {ir::ValueId(b.peek().node(cn).res0), ir::ValueId(b.peek().node(cn).res0 + 1)};
    b.emit(l2::Op::ret, {}, rops);
    wasm::Unit u;
    u.name = "alias_sig_mismatch.o";
    u.functions.push_back({e_def, make_const_i32_fn(4, 1), false, {}, {"my_alias_sym"}});
    u.functions.push_back({e_caller, b.finish({l2::Type::i64})});
    const auto bind = is_local ? obj::binding::local : obj::binding::global;
    u.symbols.push_back({e_def, "def_fn", bind});
    u.symbols.push_back({e_caller, "bad_caller", obj::binding::global});
    u.symbols.push_back({e_ref, "my_alias_sym", bind});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          is_local ? "assemble rejects mismatched call signature to local alias wrapper"
                   : "assemble rejects mismatched call signature to global alias wrapper");
  }
  // 18. Reject virtual_data_offset overflow on wasm32.
  {
    wasm::Unit u;
    u.name = "vdo_overflow.o";
    wasm::DataDef d1;
    d1.entity = eid(570);
    d1.kind = wasm::DataKind::data;
    d1.align = 1;
    d1.bytes = {1};
    wasm::DataDef d2;
    d2.entity = eid(571);
    d2.kind = wasm::DataKind::data;
    d2.align = 0x8000'0000u;
    d2.bytes = {2};
    u.data.push_back(std::move(d1));
    u.data.push_back(std::move(d2));
    u.symbols.push_back({eid(570), "d_a", obj::binding::local});
    u.symbols.push_back({eid(571), "d_b", obj::binding::local});
    check(!wasm::codegen(u, obj::target::wasm32).has_value(),
          "assemble rejects virtual_data_offset exceeding wasm32 range");
  }
  // 19. Reject 10-byte wasm64 CodeReloc offset wraparound.
  {
    wasm::MachineCode mc;
    mc.pointer_bytes = 8;
    mc.expr.assign(16, 0x01);
    mc.expr.back() = 0x0B;
    mc.relocs.push_back({0xFFFF'FFF8u, wasm::RelocKind::table_index_sleb64, eid(580), 0, 0});
    wasm::CompiledFunction cf{eid(580), std::move(mc)};
    wasm::Symbol s{eid(580), "f64", obj::binding::global};
    check(!wasm::assemble("oob64.o", {&cf, 1}, {}, {&s, 1}, obj::target::wasm64).has_value(),
          "assemble rejects 10-byte wasm64 uint32_t wraparound CodeReloc::offset");
  }
  // 20. 0-arg int main() ABI: __original_main + __main_void alias + 2-arg main(i32, P) -> i32 thunk.
  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const bool is_64 = (arch == obj::target::wasm64);
    const std::uint8_t pb = is_64 ? 8 : 4;
    const auto ptr_vt = is_64 ? obj::wasm::val_type::i64() : obj::wasm::val_type::i32();
    wasm::Unit u;
    u.name = is_64 ? "main_abi_64.o" : "main_abi_32.o";
    wasm::FunctionDef fd;
    fd.entity = eid(590);
    fd.body = make_const_i32_fn(pb, 42);
    fd.aliases = {"__main_void"};
    fd.main_argc_argv_wrapper = true;
    u.functions.push_back(std::move(fd));
    u.symbols.push_back({eid(590), "__original_main", obj::binding::global});
    auto o = wasm::codegen(u, arch);
    check(o.has_value() && o->wasm && o->wasm->linking,
          is_64 ? "main_argc_argv_wrapper assembles cleanly on wasm64"
                : "main_argc_argv_wrapper assembles cleanly on wasm32");
    if (o && o->wasm && o->wasm->linking) {
      const auto& m = *o->wasm;
      std::optional<std::uint32_t> orig_f, void_f, main_f;
      for (const auto& sym : m.linking->symbols) {
        if (sym.kind != obj::wasm::symbol_kind::function || sym.is_undefined()) continue;
        if (sym.name == "__original_main") orig_f = sym.index;
        else if (sym.name == "__main_void") void_f = sym.index;
        else if (sym.name == "main") main_f = sym.index;
      }
      check(orig_f && void_f && main_f, "0-arg main emits __original_main, __main_void, and main symbols");
      if (orig_f && void_f && main_f) {
        std::uint32_t n_imp = 0;
        for (const auto& imp : m.imports)
          if (imp.kind == obj::wasm::external_kind::func) ++n_imp;
        const auto& orig_ty = m.types[m.functions[*orig_f - n_imp]];
        const auto& void_ty = m.types[m.functions[*void_f - n_imp]];
        const auto& main_ty = m.types[m.functions[*main_f - n_imp]];
        check(orig_ty == obj::wasm::func_type{{}, {obj::wasm::val_type::i32()}}, "__original_main has () -> i32");
        check(void_ty == obj::wasm::func_type{{}, {obj::wasm::val_type::i32()}}, "__main_void has () -> i32");
        check(main_ty == obj::wasm::func_type{{obj::wasm::val_type::i32(), ptr_vt}, {obj::wasm::val_type::i32()}},
              "main forwarding thunk has (i32, P) -> i32");
      }
    }
  }
  // 21. __attribute__((export_name("main"))) on 0-arg int main() exports the 2-arg (i32, P) -> i32 thunk.
  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const bool is_64 = (arch == obj::target::wasm64);
    const std::uint8_t pb = is_64 ? 8 : 4;
    const auto ptr_vt = is_64 ? obj::wasm::val_type::i64() : obj::wasm::val_type::i32();
    wasm::Unit u;
    u.name = is_64 ? "main_export_64.o" : "main_export_32.o";
    wasm::FunctionDef fd;
    fd.entity = eid(591);
    fd.body = make_const_i32_fn(pb, 7);
    fd.aliases = {"__main_void"};
    fd.main_argc_argv_wrapper = true;
    u.functions.push_back(std::move(fd));
    wasm::Symbol s{eid(591), "__original_main", obj::binding::global};
    s.export_name = "main";
    u.symbols.push_back(std::move(s));
    auto o = wasm::codegen(u, arch);
    check(o.has_value() && o->wasm && o->wasm->linking,
          is_64 ? "export_name(\"main\") on 0-arg main assembles cleanly on wasm64"
                : "export_name(\"main\") on 0-arg main assembles cleanly on wasm32");
    if (o && o->wasm && o->wasm->linking) {
      const auto& m = *o->wasm;
      std::optional<std::uint32_t> main_f;
      bool main_exported = false;
      bool main_no_strip = false;
      for (const auto& sym : m.linking->symbols) {
        if (sym.kind != obj::wasm::symbol_kind::function || sym.is_undefined()) continue;
        if (sym.name == "main") {
          main_f = sym.index;
          main_exported = sym.is_exported();
          main_no_strip = sym.is_no_strip();
        }
      }
      check(main_f.has_value() && main_exported && main_no_strip,
            "export_name(\"main\") marks 2-arg main thunk exported and no_strip");
      if (main_f) {
        std::uint32_t n_imp = 0;
        for (const auto& imp : m.imports)
          if (imp.kind == obj::wasm::external_kind::func) ++n_imp;
        const auto& main_ty = m.types[m.functions[*main_f - n_imp]];
        check(main_ty == obj::wasm::func_type{{obj::wasm::val_type::i32(), ptr_vt}, {obj::wasm::val_type::i32()}},
              "export_name(\"main\") on 0-arg main keeps (i32, P) -> i32 signature");
      }
    }
  }
  // 22. [BUG-T5-I3-A1] Function export_name != name coexists with same-TU data symbol of that name,
  //     and duplicate export_names on distinct functions in the same TU are rejected.
  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const std::uint8_t pb = (arch == obj::target::wasm64) ? 8 : 4;
    {
      wasm::Unit u;
      u.name = "exp_data_coexist.o";
      u.functions.push_back({eid(592), make_const_i32_fn(pb, 47)});
      wasm::Symbol sf{eid(592), "foo", obj::binding::global};
      sf.export_name = "bar";
      u.symbols.push_back(std::move(sf));
      wasm::DataDef d;
      d.entity = eid(593);
      d.kind = wasm::DataKind::data;
      d.align = 4;
      d.bytes = {42, 0, 0, 0};
      u.data.push_back(std::move(d));
      u.symbols.push_back({eid(593), "bar", obj::binding::global});
      auto o = wasm::codegen(u, arch);
      check(o.has_value() && o->wasm && o->wasm->linking,
            "BUG-T5-I3-A1: export_name('bar') on fn 'foo' coexists with same-TU data 'bar'");
      if (o && o->wasm && o->wasm->linking) {
        int func_bar = 0, data_bar = 0, func_foo = 0;
        for (const auto& sym : o->wasm->linking->symbols) {
          if (sym.name == "bar" && sym.kind == obj::wasm::symbol_kind::function) ++func_bar;
          if (sym.name == "bar" && sym.kind == obj::wasm::symbol_kind::data) ++data_bar;
          if (sym.name == "foo" && sym.kind == obj::wasm::symbol_kind::function && sym.is_exported()) ++func_foo;
        }
        check(func_bar == 0 && data_bar == 1 && func_foo == 1,
              "BUG-T5-I3-A1: symtab keeps data 'bar' and exported func 'foo' with zero func 'bar'");
        check(o->wasm->exports.size() == 1 && o->wasm->exports[0].name == "bar",
              "BUG-T5-I3-A1: Export section maps func 'foo' -> 'bar'");
      }
    }
    {
      wasm::Unit u;
      u.name = "dup_export_name.o";
      u.functions.push_back({eid(594), make_const_i32_fn(pb, 1)});
      u.functions.push_back({eid(595), make_const_i32_fn(pb, 2)});
      wasm::Symbol s1{eid(594), "fn_a", obj::binding::global};
      s1.export_name = "dup_exp";
      wasm::Symbol s2{eid(595), "fn_b", obj::binding::global};
      s2.export_name = "dup_exp";
      u.symbols.push_back(std::move(s1));
      u.symbols.push_back(std::move(s2));
      check(!wasm::codegen(u, arch).has_value(),
            "BUG-T5-I3-A1: duplicate export_name on two functions in same TU rejected");
    }
  }

  // 13. [BUG-T5-A1] Caller sext_mask bits >= 32 emit i32.extend8_s (0xC0) / i32.extend16_s (0xC1)
  //     for both direct call and indirect call_ind (wasm32 and wasm64).
  for (const std::uint8_t pb : {std::uint8_t{4}, std::uint8_t{8}}) {
    constexpr auto e_callee = eid(521);

    l2::Builder b;
    b.set_pointer_bytes(pb);
    const l2::Type p0[] = {l2::Type::state, l2::Type::i8, l2::Type::i16, l2::Type::ptr};
    const auto bb0 = b.begin_block(p0);
    const auto st0 = b.param(bb0, 0);
    const auto arg_c = b.param(bb0, 1);
    const auto arg_s = b.param(bb0, 2);
    const auto fp = b.param(bb0, 3);
    const auto zero64 = b.value(l2::Op::const_, l2::Type::i64, {}, {0});

    std::vector<ir::ValueId> call_ops;
    call_ops.push_back(st0);
    for (int i = 0; i < 32; ++i) call_ops.push_back(zero64);
    call_ops.push_back(arg_c);  // L2 arg index 32
    call_ops.push_back(arg_s);  // L2 arg index 33

    constexpr std::uint64_t sext_mask = (std::uint64_t{1} << 32) | (std::uint64_t{1} << 33);
    const l2::Type cres[] = {l2::Type::state, l2::Type::i32};
    const std::uint64_t cimms[] = {static_cast<std::uint64_t>(e_callee), sext_mask, 0, 0};
    const auto cn1 = b.emit(l2::Op::call, cres, call_ops, cimms);
    const auto st1 = ir::ValueId(b.peek().node(cn1).res0);
    const auto r1 = ir::ValueId(b.peek().node(cn1).res0 + 1);

    std::vector<ir::ValueId> ind_ops;
    ind_ops.push_back(st1);
    ind_ops.push_back(fp);
    for (int i = 0; i < 32; ++i) ind_ops.push_back(zero64);
    ind_ops.push_back(arg_c);
    ind_ops.push_back(arg_s);
    const std::uint64_t ind_imms[] = {sext_mask, 0, 0};
    const auto cn2 = b.emit(l2::Op::call_ind, cres, ind_ops, ind_imms);
    const auto st2 = ir::ValueId(b.peek().node(cn2).res0);
    const auto r2 = ir::ValueId(b.peek().node(cn2).res0 + 1);

    const auto sum = b.value(l2::Op::add, l2::Type::i32, {r1, r2});
    const ir::ValueId rops[] = {st2, sum};
    b.emit(l2::Op::ret, {}, rops);
    auto fn = b.finish({l2::Type::i32});
    auto mc = wasm::compile_function(fn);
    check(mc.has_value(), mc ? "ok" : mc.error());
    if (mc) {
      const auto ext8_count = std::ranges::count(mc->expr, std::uint8_t{0xC0});
      const auto ext16_count = std::ranges::count(mc->expr, std::uint8_t{0xC1});
      check(ext8_count == 2 && ext16_count == 2,
            std::format("sext_mask bits 32/33 emit 2x i32.extend8_s and 2x i32.extend16_s (got {}, {})",
                        ext8_count, ext16_count));
    }
  }
}

void emit_oracle_artifacts(const std::filesystem::path& out_dir) {
  std::filesystem::create_directories(out_dir);

  for (const obj::target arch : {obj::target::wasm32, obj::target::wasm64}) {
    const std::string pfx = (arch == obj::target::wasm64) ? "w64" : "w32";

    // Core unit: .o + link::wasm .wasm
    {
      const auto u = build_core_unit(arch);
      auto o = wasm::codegen(u, arch);
      check(o.has_value(), o ? "ok" : o.error().message);
      auto obj_bytes = obj::wasm::write_object(*o);
      check(obj_bytes.has_value(), obj_bytes ? "ok" : obj_bytes.error());
      write_bytes_file(out_dir / (pfx + "_core.o"), *obj_bytes);

      link_wasm::options opts;
      opts.no_entry = true;
      opts.exports = {"aliased_fn"};
      const obj::object objs[] = {*o};
      auto wasm_bytes = link_wasm::link(objs, opts);
      check(wasm_bytes.has_value(), wasm_bytes ? "ok" : wasm_bytes.error());
      write_bytes_file(out_dir / (pfx + "_core.native.wasm"), *wasm_bytes);
    }

    // COMDAT pair: a.o + b.o + link::wasm .wasm
    {
      auto [ua, ub] = build_comdat_pair(arch);
      auto oa = wasm::codegen(ua, arch);
      auto ob = wasm::codegen(ub, arch);
      check(oa.has_value(), oa ? "ok" : oa.error().message);
      check(ob.has_value(), ob ? "ok" : ob.error().message);
      auto bytes_a = obj::wasm::write_object(*oa);
      auto bytes_b = obj::wasm::write_object(*ob);
      check(bytes_a.has_value(), bytes_a ? "ok" : bytes_a.error());
      check(bytes_b.has_value(), bytes_b ? "ok" : bytes_b.error());
      write_bytes_file(out_dir / (pfx + "_comdat_a.o"), *bytes_a);
      write_bytes_file(out_dir / (pfx + "_comdat_b.o"), *bytes_b);

      link_wasm::options opts;
      opts.no_entry = true;
      const obj::object objs[] = {*oa, *ob};
      auto wasm_bytes = link_wasm::link(objs, opts);
      check(wasm_bytes.has_value(), wasm_bytes ? "ok" : wasm_bytes.error());
      write_bytes_file(out_dir / (pfx + "_comdat.native.wasm"), *wasm_bytes);
    }

    // No-alloca unit: .o + link::wasm .wasm
    {
      const auto u = build_noalloc_unit(arch);
      auto o = wasm::codegen(u, arch);
      check(o.has_value(), o ? "ok" : o.error().message);
      auto bytes = obj::wasm::write_object(*o);
      check(bytes.has_value(), bytes ? "ok" : bytes.error());
      write_bytes_file(out_dir / (pfx + "_noalloc.o"), *bytes);

      link_wasm::options opts;
      opts.no_entry = true;
      const obj::object objs[] = {*o};
      auto wasm_bytes = link_wasm::link(objs, opts);
      check(wasm_bytes.has_value(), wasm_bytes ? "ok" : wasm_bytes.error());
      write_bytes_file(out_dir / (pfx + "_noalloc.native.wasm"), *wasm_bytes);
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::string_view(argv[1]) == "--emit-oracle") {
    emit_oracle_artifacts(std::filesystem::path(argv[2]));
    return ycxx::unit::result("wasm_oracle_emit");
  }

  test_in_process_suite(obj::target::wasm32);
  test_in_process_suite(obj::target::wasm64);
  test_negative_errors();
  return ycxx::unit::result("wasm");
}
