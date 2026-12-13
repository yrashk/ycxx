// Unit tests for L2 pointer-width generalization, Wasm legalize/lower, and Wasm C++ ABI (#2670).
import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.hash;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.ir.legalize;
import ycxx.ir.lower;
import ycxx.obj;
import ycxx.obj.wasm;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace engine = ycxx::engine;
namespace ir = ycxx::ir;
namespace l2 = ycxx::l2;
namespace obj = ycxx::obj;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
namespace sema = ycxx::sema;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};

void pointer_width_verify() {
  static_assert(l2::bits(l2::Type::ptr, 4) == 32);
  static_assert(l2::bits(l2::Type::ptr, 8) == 64);
  static_assert(l2::bytes(l2::Type::ptr, 4) == 4);
  static_assert(l2::bytes(l2::Type::ptr, 8) == 8);
  static_assert(l2::ptr_int(4) == l2::Type::i32);
  static_assert(l2::ptr_int(8) == l2::Type::i64);

  // Verify obj::reloc_width() for all 4 Wasm relocation kinds.
  static_assert(obj::reloc_width(obj::reloc_kind::wasm_memory_addr_i32) == 4);
  static_assert(obj::reloc_width(obj::reloc_kind::wasm_table_index_i32) == 4);
  static_assert(obj::reloc_width(obj::reloc_kind::wasm_memory_addr_i64) == 8);
  static_assert(obj::reloc_width(obj::reloc_kind::wasm_table_index_i64) == 8);

  // Valid 32-bit pointer ops.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type params[] = {l2::Type::state, l2::Type::ptr};
    const ir::BlockId entry = b.begin_block(params);
    const ir::ValueId st = b.param(entry, 0), p = b.param(entry, 1);
    const ir::ValueId off = b.value(l2::Op::const_, l2::Type::i32, {}, {16});
    const ir::ValueId p2 = b.value(l2::Op::ptradd, l2::Type::ptr, {p, off});
    const ir::ValueId i = b.value(l2::Op::ptr2int, l2::Type::i32, {p2});
    const ir::ValueId p3 = b.value(l2::Op::int2ptr, l2::Type::ptr, {i});
    const ir::ValueId ret_ops[] = {st, p3};
    b.emit(l2::Op::ret, {}, ret_ops);
    const l2::Function f = b.finish({l2::Type::ptr});
    check(f.pointer_bytes == 4, "pointer_bytes == 4");
    auto v = l2::verify(f);
    check(v.has_value(), v ? "ok" : v.error());
  }

  // Rejects i64 offset on 32-bit ptradd.
  {
    l2::Builder b;
    b.set_pointer_bytes(4);
    const l2::Type params[] = {l2::Type::state, l2::Type::ptr};
    const ir::BlockId entry = b.begin_block(params);
    const ir::ValueId st = b.param(entry, 0), p = b.param(entry, 1);
    const ir::ValueId off = b.value(l2::Op::const_, l2::Type::i64, {}, {16});
    const ir::ValueId p2 = b.value(l2::Op::ptradd, l2::Type::ptr, {p, off});
    const ir::ValueId ret_ops[] = {st, p2};
    b.emit(l2::Op::ret, {}, ret_ops);
    const l2::Function f = b.finish({l2::Type::ptr});
    auto v = l2::verify(f);
    check(!v && v.error().contains("i32"), "32-bit ptradd rejects i64 offset");
  }

  // Rejects i32 ptr2int on 64-bit function.
  {
    l2::Builder b;
    b.set_pointer_bytes(8);
    const l2::Type params[] = {l2::Type::state, l2::Type::ptr};
    const ir::BlockId entry = b.begin_block(params);
    const ir::ValueId st = b.param(entry, 0), p = b.param(entry, 1);
    const ir::ValueId i = b.value(l2::Op::ptr2int, l2::Type::i32, {p});
    const ir::ValueId ret_ops[] = {st, i};
    b.emit(l2::Op::ret, {}, ret_ops);
    const l2::Function f = b.finish({l2::Type::i32});
    auto v = l2::verify(f);
    check(!v && v.error().contains("i64"), "64-bit ptr2int rejects i32");
  }

  // Rejects bogus pointer_bytes (neither 4 nor 8).
  {
    l2::Builder b;
    b.set_pointer_bytes(2);
    const l2::Type params[] = {l2::Type::state};
    const ir::BlockId entry = b.begin_block(params);
    const ir::ValueId ret_ops[] = {b.param(entry, 0)};
    b.emit(l2::Op::ret, {}, ret_ops);
    const l2::Function f = b.finish({});
    auto v = l2::verify(f);
    check(!v && v.error().contains("pointer_bytes"), "rejects pointer_bytes == 2");
  }
}

void wasm_legalize_128bit() {
  // Test f128 and i128 legalization on wasm32 (pointer_bytes = 4, split_f128 = true, indirect_128_returns = true).
  l2::Builder b;
  b.set_pointer_bytes(4);
  const l2::Type params[] = {l2::Type::state, l2::Type::ptr, l2::Type::ptr, l2::Type::i64, l2::Type::i64};
  const ir::BlockId entry = b.begin_block(params);
  const ir::ValueId st0 = b.param(entry, 0);
  const ir::ValueId out_f = b.param(entry, 1);
  const ir::ValueId out_i = b.param(entry, 2);
  const ir::ValueId lo = b.param(entry, 3);
  const ir::ValueId hi = b.param(entry, 4);
  const ir::ValueId a_f = b.value(l2::Op::pair, l2::Type::f128, {lo, hi});
  const ir::ValueId b_f = b.value(l2::Op::fneg, l2::Type::f128, {a_f});
  const ir::ValueId c_f = b.value(l2::Op::fadd, l2::Type::f128, {a_f, b_f});
  const ir::ValueId eq = b.value(l2::Op::fcmp, l2::Type::i1, {c_f, a_f}, {std::to_underlying(ir::Pred::eq)});
  const ir::ValueId sel_f = b.value(l2::Op::select, l2::Type::f128, {eq, c_f, b_f});
  const ir::ValueId a_i = b.value(l2::Op::pair, l2::Type::i128, {lo, hi});
  const ir::ValueId q_i = b.value(l2::Op::sdiv, l2::Type::i128, {a_i, a_i});
  const l2::Type st_res[] = {l2::Type::state};
  const ir::ValueId sf_ops[] = {st0, out_f, sel_f};
  const std::uint64_t alias[] = {0};
  const ir::ValueId st1 = b.peek().result(b.emit(l2::Op::store, st_res, sf_ops, alias));
  const ir::ValueId si_ops[] = {st1, out_i, q_i};
  const ir::ValueId st2 = b.peek().result(b.emit(l2::Op::store, st_res, si_ops, alias));
  const ir::ValueId ret_ops[] = {st2};
  b.emit(l2::Op::ret, {}, ret_ops);
  l2::Function f = b.finish({});
  f.function_symbols = {ast::EntityId(7)};
  check(l2::verify(f).has_value(), "pre-legalize wasm32 f128+i128 verifies");

  ir::Int128Support sup{};
  sup.split_f128 = true;
  sup.indirect_128_returns = true;
  auto legal = ir::legalize(std::move(f), sup, [](ir::Runtime r) {
    return ast::EntityId(1000u + std::to_underlying(r));
  });
  check(legal.has_value(), legal ? "legalized" : legal.error().message);
  if (!legal) return;
  check(legal->pointer_bytes == 4, "legalize preserves pointer_bytes == 4");
  check(legal->function_symbols == std::vector<ast::EntityId>{ast::EntityId(7)}, "legalize preserves function_symbols");
  auto v = l2::verify(*legal);
  check(v.has_value(), v ? "post-legalize verifies" : v.error());
  for (const l2::Value& val : legal->values)
    check(val.type != l2::Type::i128 && val.type != l2::Type::f128, "zero residual i128/f128 values after wasm legalize");
  // Verify indirect sret calls (indirect == 1, void return) were emitted for __addtf3 and __divti3.
  int sret_calls = 0;
  for (const l2::Node& nd : legal->nodes) {
    if (nd.op == l2::Op::call) {
      const auto imms = legal->imms_of(ir::NodeId(std::uint32_t(&nd - legal->nodes.data())));
      if (imms[3] == 1) {
        ++sret_calls;
        check(nd.nres == 1, "wasm 128-bit runtime helper returns void (state only)");
      }
    }
  }
  check(sret_calls == 2, std::format("expected 2 sret runtime calls (__addtf3, __divti3), got {}", sret_calls));

  // Unreachable function with zero i128/f128 values but i128/f128 in `f.results` must not bypass legalize.
  for (l2::Type bad_ret : {l2::Type::i128, l2::Type::f128}) {
    l2::Builder ub;
    ub.set_pointer_bytes(4);
    const l2::Type up[] = {l2::Type::state};
    (void)ub.begin_block(up);
    ub.emit(l2::Op::unreachable, {}, {});
    l2::Function uf = ub.finish({bad_ret});
    auto res = ir::legalize(std::move(uf), sup, [](ir::Runtime r) {
      return ast::EntityId(1000u + std::to_underlying(r));
    });
    check(!res.has_value(), "legalize rejects unreachable function with unlegalized 128-bit result");
  }
}

void wasm_varargs_bitint_singleton_align() {
  // Verify a `_BitInt(65..128)`-shaped singleton (`size=16, align=8, wasm_singleton=i128`) keeps
  // 8-byte alignment in the Wasm varargs buffer (NOT forced to 16), while small-int singletons
  // (`i8`/`i16`) promote to 4-byte, 4-byte-aligned zero-extended `i32` slots.
  constexpr ast::QualType ty_i32{1};
  constexpr ast::QualType ty_schar_rec{2};
  constexpr ast::QualType ty_ptr_schar_rec{3};
  constexpr ast::QualType ty_short_rec{4};
  constexpr ast::QualType ty_ptr_short_rec{5};
  constexpr ast::QualType ty_bi65_rec{6};
  constexpr ast::QualType ty_ptr_bi65_rec{7};

  struct BitIntLayout {
    ir::TypeLayout type(ast::QualType t) const {
      using enum ir::TypeKind;
      if (t == ty_i32) return {integer, 4, 4, true, {}};
      if (t == ty_schar_rec) {
        ir::TypeLayout l{record, 1, 1, false, {}, true};
        l.wasm_singleton = l2::Type::i8;
        return l;
      }
      if (t == ty_ptr_schar_rec) return {pointer, 4, 4, false, ty_schar_rec};
      if (t == ty_short_rec) {
        ir::TypeLayout l{record, 2, 2, false, {}, true};
        l.wasm_singleton = l2::Type::i16;
        return l;
      }
      if (t == ty_ptr_short_rec) return {pointer, 4, 4, false, ty_short_rec};
      if (t == ty_bi65_rec) {
        ir::TypeLayout l{record, 16, 8, false, {}, true};
        l.wasm_singleton = l2::Type::i128;
        return l;
      }
      if (t == ty_ptr_bi65_rec) return {pointer, 4, 4, false, ty_bi65_rec};
      return {};
    }
    ir::SubObject step(ast::QualType, ir::PathStep) const { return {}; }
    ir::ConstValue constant(ast::ConstId) const { return {}; }
  };

  ir::Builder b;
  const ir::Ty params[] = {ir::Ty::state(), ir::Ty::of(ty_i32), ir::Ty::of(ty_ptr_schar_rec),
                           ir::Ty::of(ty_ptr_short_rec), ir::Ty::of(ty_ptr_bi65_rec)};
  const ir::BlockId entry = b.add_block(params);
  const ir::ValueId st0 = b.param(entry, 0);
  const ir::ValueId n = b.param(entry, 1);
  const ir::ValueId p_sc = b.param(entry, 2);
  const ir::ValueId p_sh = b.param(entry, 3);
  const ir::ValueId p_bi = b.param(entry, 4);
  // Variadic call: 1 named arg (`n`), 3 ellipsis byval args (`p_sc`, `p_sh`, `p_bi`).
  const ir::Ty call_res[] = {ir::Ty::state(), ir::Ty::of(ty_i32)};
  const ir::ValueId call_ops[] = {st0, n, p_sc, p_sh, p_bi};
  const std::uint64_t call_imms[] = {std::uint64_t(ast::EntityId(99)), 3, (1u << 1) | (1u << 2) | (1u << 3), 0};
  const ir::NodeId cn = b.emit(entry, ir::Op::call, ir::bit(ir::Flag::variadic), call_res, call_ops, call_imms, {});
  const ir::ValueId ret_ops[] = {b.result(cn, 0), b.result(cn, 1)};
  b.emit(entry, ir::Op::ret, 0, {}, ret_ops, {}, {});
  auto built = b.finish();
  check(built.has_value(), built ? "built" : built.error());
  if (!built) return;
  ir::Function f = std::move(built->function);

  ir::LowerConfig cfg{};
  cfg.pointer_bytes = 4;
  cfg.wasm_abi = true;
  cfg.binary128 = true;
  auto lowered = ir::lower(f, ast::EntityId(1), BitIntLayout{}, cfg);
  check(lowered.has_value(), lowered ? "bitint varargs lowered" : lowered.error().message);
  if (!lowered) return;
  check(l2::verify(*lowered).has_value(), "bitint varargs L2 verifies");

  // Find the varargs buffer alloca: 4 (schar->i32 at +0) + 4 (short->i32 at +4) + 16 (bi65 at +8) = 24B, align 8!
  bool found_buf = false;
  int zext_count = 0;
  std::vector<std::pair<l2::Type, std::int64_t>> buf_stores;
  ir::ValueId buf_val = ir::ValueId(ir::none);
  std::map<std::uint32_t, std::int64_t> const_i32;
  std::map<std::uint32_t, std::int64_t> ptr_offset;
  for (std::uint32_t i = 0; i < lowered->nodes.size(); ++i) {
    const ir::NodeId nid{i};
    const l2::Node& nd = lowered->node(nid);
    const auto imms = lowered->imms_of(nid);
    const auto ops = lowered->operands_of(nid);
    if (nd.op == l2::Op::const_ && nd.nres == 1) {
      const ir::ValueId v = lowered->result(nid, 0);
      if (lowered->type(v) == l2::Type::i32) const_i32[ir::raw(v)] = std::int64_t(imms[0]);
    } else if (nd.op == l2::Op::alloca && nd.nres == 1 && imms[0] == 24 && imms[1] == 8) {
      found_buf = true;
      buf_val = lowered->result(nid, 0);
      ptr_offset[ir::raw(buf_val)] = 0;
    } else if (nd.op == l2::Op::zext && nd.nres == 1 && lowered->type(lowered->result(nid, 0)) == l2::Type::i32) {
      ++zext_count;
    } else if (nd.op == l2::Op::ptradd && nd.nres == 1) {
      if (auto base = ptr_offset.find(ir::raw(ops[0])); base != ptr_offset.end())
        if (auto off = const_i32.find(ir::raw(ops[1])); off != const_i32.end())
          ptr_offset[ir::raw(lowered->result(nid, 0))] = base->second + off->second;
    } else if (nd.op == l2::Op::store && ops.size() == 3) {
      if (auto off = ptr_offset.find(ir::raw(ops[1])); off != ptr_offset.end())
        buf_stores.emplace_back(lowered->type(ops[2]), off->second);
    }
  }
  check(found_buf, "varargs buffer alloca is 24 bytes with 8-byte alignment (BitInt align 8 preserved)");
  check(zext_count == 2, std::format("expected 2 zext->i32 for schar/short singletons, got {}", zext_count));
  const std::vector<std::pair<l2::Type, std::int64_t>> expected_stores = {
      {l2::Type::i32, 0}, {l2::Type::i32, 4}, {l2::Type::i128, 8}};
  check(buf_stores == expected_stores, "varargs buffer stores i32@0, i32@4, i128@8");
}

void l2body_hash_and_serialize() {
  auto make = [](std::uint8_t ptr_bytes, std::vector<ast::EntityId> fsyms) {
    l2::Builder b;
    b.set_pointer_bytes(ptr_bytes);
    const l2::Type params[] = {l2::Type::state};
    const ir::BlockId entry = b.begin_block(params);
    const ir::ValueId ret_ops[] = {b.param(entry, 0)};
    b.emit(l2::Op::ret, {}, ret_ops);
    l2::Function f = b.finish({});
    f.function_symbols = std::move(fsyms);
    return pl::L2Body{std::move(f)};
  };
  const pl::L2Body b64 = make(8, {});
  const pl::L2Body b32 = make(4, {});
  const pl::L2Body b32_fn = make(4, {ast::EntityId(42)});
  const auto hash_of = [](const pl::L2Body& body) {
    ycxx::Hasher h;
    pl::hash_into(h, body);
    return h.finish();
  };
  check(hash_of(b64) != hash_of(b32), "L2Body hash distinguishes pointer_bytes 4 vs 8");
  check(hash_of(b32) != hash_of(b32_fn), "L2Body hash distinguishes function_symbols");

  engine::Sink sink;
  engine::serialize(sink, b32_fn);
  engine::Source src(sink.bytes());
  const pl::L2Body rt = engine::deserialize<pl::L2Body>(src);
  check(!src.failed() && src.done(), "L2Body deserialize succeeds");
  check(rt.f.pointer_bytes == 4, "L2Body round-trip preserves pointer_bytes");
  check(rt.f.function_symbols == b32_fn.f.function_symbols, "L2Body round-trip preserves function_symbols");
  check(rt.f == b32_fn.f, "L2Body round-trip exact equality");
}

struct LoweredUnit {
  std::unique_ptr<pl::Session> session = std::make_unique<pl::Session>();
  std::map<std::string, l2::Function> functions;
  std::map<std::string, pl::Entity> entities;
  std::vector<std::pair<pl::Entity, l2::Function>> thunks;
};

LoweredUnit lower_source(const ast::Target& target, std::string source,
                         ast::Compatibility compat = ast::Compatibility::clang) {
  LoweredUnit out;
  pp::Config cfg;
  cfg.target = &target;
  cfg.compatibility = compat;
  out.session->set_source(tu, "wasm_test.cpp", std::move(source), "wasm_test.o", {}, cfg);
  const pl::TranslationUnit& unit = out.session->get<pl::TuUnit>(tu);
  check(!unit.front_failed, "frontend succeeded");
  for (const pl::Entity& e : unit.entities) {
    if (!e.asm_label.empty()) out.entities[e.asm_label] = e;
    else out.entities[e.name] = e;
  }
  for (const pl::FunctionDef& f : unit.functions) {
    const pl::Lowered& l = out.session->get<pl::Lower>({tu, f.entity});
    if (l.error) check(false, std::format("lower error: {}", l.error->message));
    if (!l.body) continue;
    auto v = l2::verify(l.body->f);
    check(v.has_value(), v ? "l2::verify ok" : std::format("l2::verify failed: {}", v.error()));
    check(l.body->f.pointer_bytes == target.pointer_size, "lowered pointer_bytes matches target");
    for (const l2::Value& val : l.body->f.values)
      check(val.type != l2::Type::i128 && val.type != l2::Type::f128, "no residual i128/f128 in wasm L2");
    auto e = std::ranges::find(unit.entities, f.entity, &pl::Entity::id);
    if (e != unit.entities.end()) {
      if (e->special == pl::Special::this_adjusting_entry) {
        out.thunks.emplace_back(*e, l.body->f);
        continue;
      }
      std::string key = !e->asm_label.empty() ? e->asm_label : e->name;
      if (e->special == pl::Special::constructor) key += "::C1";
      else if (e->special == pl::Special::base_object_constructor) key += "::C2";
      else if (e->special == pl::Special::destructor) key += "::D1";
      else if (e->special == pl::Special::base_object_destructor) key += "::D2";
      else if (e->special == pl::Special::deleting_destructor) key += "::D0";
      out.functions[key] = l.body->f;
    }
  }
  return out;
}

std::vector<l2::Type> value_params(const l2::Function& f) {
  std::vector<l2::Type> out;
  for (ir::ValueId p : f.params_of(ir::BlockId(0))) {
    const l2::Type t = f.type(p);
    if (t != l2::Type::state) out.push_back(t);
  }
  return out;
}

void wasm_abi_records_and_128(const ast::Target& target) {
  const std::string src = R"(
struct Empty {};
struct alignas(8) EmptyOA {};
struct EmptyNua { [[no_unique_address]] Empty e; };
struct EmptyBF { int : 0; };
struct NonEmptyWrap { Empty e; };
struct SingleInt { int x; };
struct SingleSChar { signed char c; };
struct SingleShort { short s; };
struct SingleBool { bool b; };
struct SingleBF { int x : 5; };
struct SingleNuaInt { [[no_unique_address]] Empty e; int x; };
struct SingleArr { int a[1]; };
struct Arr2 { int a[2]; };
struct EboInt : Empty { int x; };
struct WrapSingle { SingleInt s; };
struct WrapDMP { int SingleInt::*p; };
struct NonTriv {
  int x;
  NonTriv(int v) : x(v) {}
  NonTriv(const NonTriv& o) : x(o.x) {}
};
struct SingleOverAligned { alignas(8) int x; };
struct Single128 { __int128 x; };
struct SingleLD { long double x; };
struct Pair { int a; int b; };
union U1 { int a; };
union U2 { int a; float b; };
union UnionWithNua { [[no_unique_address]] Empty e; int x; };
union UnionWithEmpty { Empty e; int x; };

extern "C" {
  Empty take_empty(Empty e, int k) { return e; }
  EmptyOA take_empty_oa(EmptyOA e) { return e; }
  EmptyNua take_empty_nua(EmptyNua e) { return e; }
  EmptyBF take_empty_bf(EmptyBF e) { return e; }
  NonEmptyWrap take_nonempty_wrap(NonEmptyWrap w) { return w; }
  SingleInt take_single_int(SingleInt s) { return s; }
  SingleSChar take_single_schar(SingleSChar s) { return s; }
  SingleShort take_single_short(SingleShort s) { return s; }
  SingleBool take_single_bool(SingleBool s) { return s; }
  SingleBF take_single_bf(SingleBF s) { return s; }
  SingleNuaInt take_single_nua_int(SingleNuaInt s) { return s; }
  SingleArr take_single_arr(SingleArr s) { return s; }
  Arr2 take_arr2(Arr2 a) { return a; }
  EboInt take_ebo_int(EboInt s) { return s; }
  WrapSingle take_wrap_single(WrapSingle s) { return s; }
  WrapDMP take_wrap_dmp(WrapDMP d) { return d; }
  NonTriv take_non_triv(NonTriv n) { return n; }
  SingleOverAligned take_over_aligned(SingleOverAligned s) { return s; }
  Single128 take_single_128(Single128 s) { return s; }
  SingleLD take_single_ld(SingleLD s) { return s; }
  Pair take_pair(Pair p) { return p; }
  U1 take_u1(U1 u) { return u; }
  U2 take_u2(U2 u) { return u; }
  UnionWithNua take_union_nua(UnionWithNua u) { return u; }
  UnionWithEmpty take_union_empty(UnionWithEmpty u) { return u; }
  __int128 add128(__int128 a, __int128 b) { return a + b; }
  long double addld(long double a, long double b) { return a + b; }

  // Non-void functions with no reachable Op::ret must still emit their declared Wasm result type.
  int die_int() { while (true) {} }
  double die_double() { while (true) {} }
  SingleInt die_single() { while (true) {} }
  SingleSChar die_schar() { while (true) {} }
  Pair die_pair() { while (true) {} }
  __int128 die_128() { while (true) {} }

  int sum_va(int n, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, n);
    int a = __builtin_va_arg(ap, int);
    long long b = __builtin_va_arg(ap, long long);
    __int128 c = __builtin_va_arg(ap, __int128);
    long double d = __builtin_va_arg(ap, long double);
    __builtin_va_end(ap);
    return n + a + (int)b + (int)c + (int)d;
  }
  int call_va() {
    Pair p{1, 2};
    Empty e{};
    SingleInt s{7};
    SingleSChar sc{-3};
    SingleShort sh{-5};
    return sum_va(4, 1, 2LL, (__int128)3, 4.0L, e, s, sc, sh, p);
  }
  int call_va_small_singletons() {
    SingleSChar sc{-3};
    SingleShort sh{-5};
    return sum_va(2, sc, sh);
  }
  int (*fn_ptr_test())(int, ...) { return &sum_va; }
}
)";
  auto u = lower_source(target, src);
  using T = l2::Type;
  const T pi = l2::ptr_int(target.pointer_size);
  auto expect_sig = [&](std::string_view name, std::vector<T> params, std::vector<T> results, std::uint32_t sret = 0) {
    auto it = u.functions.find(std::string(name));
    check(it != u.functions.end(), std::format("{}: missing function {}", target.triple, name));
    if (it == u.functions.end()) return;
    check(value_params(it->second) == params, std::format("{}: {} params mismatch", target.triple, name));
    check(it->second.results == results, std::format("{}: {} results mismatch", target.triple, name));
    check(it->second.indirect_result == sret, std::format("{}: {} indirect_result mismatch", target.triple, name));
  };

  expect_sig("take_empty", {T::i32}, {});
  expect_sig("take_empty_oa", {}, {});
  expect_sig("take_empty_nua", {}, {});
  expect_sig("take_empty_bf", {}, {});
  expect_sig("take_nonempty_wrap", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_single_int", {T::i32}, {T::i32});
  expect_sig("take_single_schar", {T::i8}, {T::i32});
  expect_sig("take_single_short", {T::i16}, {T::i32});
  expect_sig("take_single_bool", {T::i8}, {T::i32});
  expect_sig("take_single_bf", {T::i32}, {T::i32});
  expect_sig("take_single_nua_int", {T::i32}, {T::i32});
  expect_sig("take_single_arr", {T::i32}, {T::i32});
  expect_sig("take_arr2", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_ebo_int", {T::i32}, {T::i32});
  expect_sig("take_wrap_single", {T::i32}, {T::i32});
  expect_sig("take_wrap_dmp", {pi}, {pi});
  expect_sig("take_non_triv", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_over_aligned", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_single_128", {T::ptr, T::i64, T::i64}, {}, 1);
  expect_sig("take_single_ld", {T::ptr, T::i64, T::i64}, {}, 1);
  expect_sig("take_pair", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_u1", {T::i32}, {T::i32});
  expect_sig("take_u2", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_union_nua", {T::i32}, {T::i32});
  expect_sig("take_union_empty", {T::ptr, T::ptr}, {}, 1);
  expect_sig("add128", {T::ptr, T::i64, T::i64, T::i64, T::i64}, {}, 1);
  expect_sig("addld", {T::ptr, T::i64, T::i64, T::i64, T::i64}, {}, 1);
  expect_sig("die_int", {}, {T::i32});
  expect_sig("die_double", {}, {T::f64});
  expect_sig("die_single", {}, {T::i32});
  expect_sig("die_schar", {}, {T::i32});
  expect_sig("die_pair", {T::ptr}, {}, 1);
  expect_sig("die_128", {T::ptr}, {}, 1);
  expect_sig("sum_va", {T::i32, T::ptr}, {T::i32});
  expect_sig("call_va", {}, {T::i32});
  expect_sig("call_va_small_singletons", {}, {T::i32});

  // Verify `call_va_small_singletons` allocates an 8-byte, 4-byte-aligned varargs buffer
  // and stores zero-extended `i32` values at offsets 0 and 4.
  {
    const l2::Function& vf = u.functions.at("call_va_small_singletons");
    bool has_8b_buf = false;
    int zext_count = 0;
    for (std::uint32_t i = 0; i < vf.nodes.size(); ++i) {
      const ir::NodeId nid{i};
      const l2::Node& nd = vf.node(nid);
      const auto imms = vf.imms_of(nid);
      if (nd.op == l2::Op::alloca && imms[0] == 8 && imms[1] == 4) has_8b_buf = true;
      if (nd.op == l2::Op::zext && nd.nres == 1 && vf.type(vf.result(nid, 0)) == T::i32) ++zext_count;
    }
    check(has_8b_buf, std::format("{}: SingleSChar+SingleShort varargs buffer is 8B/align4", target.triple));
    check(zext_count >= 2, std::format("{}: SingleSChar+SingleShort zero-extended to i32", target.triple));
  }

  // Check function_symbols tracks func_addr (`&sum_va`).
  check(!u.functions.at("fn_ptr_test").function_symbols.empty(),
        std::format("{}: fn_ptr_test records function_symbols", target.triple));
}

void wasm_cxx_abi(const ast::Target& target) {
  // 1. C1/C2/D1/D2 + D1 thunks return `this`, D0 + D0 thunks return void,
  //    __cxa_atexit uses void(void*) wrapper, single-threaded static local guard uses inline byte check,
  //    and PMFs (virtual, non-virtual, MI, ternary, comma, ctor/operator=, local & static aggregates) lower cleanly.
  const std::string src = R"(
struct Obj {
  int v;
  Obj(int x) : v(x) {}
  ~Obj() { v = 0; }
};

struct SubObj : virtual Obj {
  SubObj(int x) : Obj(x) {}
  ~SubObj() {}
};

int static_local_test(int x) {
  static Obj s(x);
  return s.v;
}

Obj global_obj(7);

struct Base1 {
  int a = 1;
  virtual int f(int x) { return a + x; }
  virtual ~Base1() {}
};
struct Base2 {
  int b = 2;
  virtual int g(int x) { return b + x; }
  int h(int x) { return b * x; }
  virtual ~Base2() {}
};
struct Derived : Base1, Base2 {
  int c = 3;
  int f(int x) override { return a + c + x; }
  int g(int x) override { return b + c + x; }
  ~Derived() override {}
};

using Base2Pmf = int (Base2::*)(int);
using DerivedPmf = int (Derived::*)(int);

struct Holder {
  Base2Pmf p;
  Holder() : p(nullptr) {}
  Holder(Base2Pmf fn) : p(fn) {}
  Holder& operator=(Base2Pmf fn) {
    p = fn;
    return *this;
  }
};

struct PairArg { int a; int b; };
struct VarCtor {
  int k;
  VarCtor(int n, ...) : k(n) {}
};

Base2Pmf g_pmf_nv = &Base2::h;
Base2Pmf g_pmf_v = &Base2::g;
Base2Pmf g_pmf_null = nullptr;
static Holder g_holder_pmf = { &Base2::g };
static Base2Pmf g_pmf_tbl[2] = { &Base2::g, &Base2::h };

DerivedPmf pass_pmf(DerivedPmf p) { return p; }

int test_pmf(Derived& d, Derived* dp, bool use_virt) {
  // Prvalue ternary, comma, bound call on prvalue ternary, ctor taking PMF, operator=(PMF),
  // variadic ctor with record arg, and local zero-init of struct/array containing PMFs.
  Base2Pmf bp = use_virt ? &Base2::g : &Base2::h;
  Base2Pmf bp_comma = (0, &Base2::g);
  DerivedPmf dp_conv = bp;
  DerivedPmf p2 = pass_pmf(dp_conv);
  DerivedPmf null_p = g_pmf_null;
  bool ok = (bool)p2 && (p2 != null_p) && !(bool)null_p && (bool)bp_comma;
  int r1 = (d.*p2)(10);
  int r2 = (dp->*bp)(20);
  int r3 = (d.*(use_virt ? &Base2::g : &Base2::h))(30);
  Holder h(&Base2::g);
  h = &Base2::h;
  Holder lh{};
  Base2Pmf larr[2]{};
  VarCtor vc(1, PairArg{1, 2});
  int r4 = (d.*h.p)(40) + ((bool)lh.p ? 1 : 0) + ((bool)larr[0] ? 1 : 0) +
           ((bool)g_holder_pmf.p ? 1 : 0) + ((bool)g_pmf_tbl[1] ? 1 : 0) + vc.k;
  return ok ? (r1 + r2 + r3 + r4) : -1;
}

int main(int argc, char** argv) {
  Derived d;
  SubObj so(argc);
  return static_local_test(argc) + test_pmf(d, &d, argv != nullptr) + so.v;
}
)";
  auto u = lower_source(target, src);
  using T = l2::Type;

  auto find_fn = [&](std::string_view name) -> const l2::Function* {
    auto it = u.functions.find(std::string(name));
    if (it != u.functions.end()) return &it->second;
    std::string have;
    for (const auto& [k, _] : u.functions) have += k + " ";
    check(false, std::format("{}: missing function '{}' (have: {})", target.triple, name, have));
    return nullptr;
  };

  // C1/C2 and D1/D2 return ptr (`this`), while deleting destructor D0 returns void.
  if (const auto* f = find_fn("Obj::C1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: Obj::C1 returns ptr", target.triple));
  if (const auto* f = find_fn("SubObj::C2"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: SubObj::C2 returns ptr", target.triple));
  if (const auto* f = find_fn("~Obj::D1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: ~Obj::D1 returns ptr", target.triple));
  if (const auto* f = find_fn("~SubObj::D2"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: ~SubObj::D2 returns ptr", target.triple));
  if (const auto* f = find_fn("~Base1::D1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: ~Base1::D1 returns ptr", target.triple));
  if (const auto* f = find_fn("~Base1::D0"))
    check(f->results.empty(), std::format("{}: ~Base1::D0 returns void", target.triple));

  // Verify Derived's D1 this-adjusting thunk returns ptr while its D0 this-adjusting thunk returns void.
  {
    const pl::TranslationUnit& unit = u.session->get<pl::TuUnit>(tu);
    bool found_d1_thunk = false, found_d0_thunk = false;
    for (const auto& [ent, fn] : u.thunks) {
      auto target_ent = std::ranges::find(unit.entities, ent.scope, &pl::Entity::id);
      if (target_ent == unit.entities.end()) continue;
      if (target_ent->special == pl::Special::destructor) {
        found_d1_thunk = true;
        check(fn.results == std::vector<T>{T::ptr}, std::format("{}: D1 thunk returns ptr", target.triple));
      } else if (target_ent->special == pl::Special::deleting_destructor) {
        found_d0_thunk = true;
        check(fn.results.empty(), std::format("{}: D0 thunk returns void", target.triple));
      }
    }
    check(found_d1_thunk, std::format("{}: Derived D1 this-adjusting thunk present", target.triple));
    check(found_d0_thunk, std::format("{}: Derived D0 this-adjusting thunk present", target.triple));
  }

  // Verify static local guard variable width (`4` bytes on wasm32, `8` bytes on wasm64).
  {
    const pl::TranslationUnit& unit = u.session->get<pl::TuUnit>(tu);
    bool found_guard = false;
    for (const pl::Entity& e : unit.entities) {
      if (!e.guard) continue;
      found_guard = true;
      auto b = ast::builtin_of(u.session->interners(), u.session->interners().types.canon(e.type));
      check(b.has_value(), "guard variable has builtin integer type");
      if (b) {
        const std::uint64_t sz = target[*b].size;
        check(sz == target.pointer_size,
              std::format("{}: static local guard width is {} (expected {})", target.triple, sz, target.pointer_size));
      }
    }
    check(found_guard, std::format("{}: static local guard variable present", target.triple));
  }

  // Verify synthesized __cxx_atexit_dtor wrapper exists, returns void (not ptr!), and carries
  // Special::wasm_atexit_wrapper rather than a non-deterministic EntityId in its name/asm_label.
  bool found_wrapper = false;
  for (const auto& [name, fn] : u.functions) {
    if (name == "__cxx_atexit_dtor") {
      found_wrapper = true;
      check(value_params(fn) == std::vector<T>{T::ptr}, "atexit wrapper takes (ptr)");
      check(fn.results.empty(), "atexit wrapper returns void");
    }
  }
  check(found_wrapper, std::format("{}: synthesized __cxx_atexit_dtor wrapper present", target.triple));
  {
    const pl::TranslationUnit& unit = u.session->get<pl::TuUnit>(tu);
    bool found_special = false;
    for (const auto& e : unit.entities) {
      if (e.special == pl::Special::wasm_atexit_wrapper) {
        found_special = true;
        check(e.name == "__cxx_atexit_dtor", "atexit wrapper entity name has no EntityId suffix");
        check(e.asm_label.empty(), "atexit wrapper leaves symbol naming to back.cppm mangler");
      }
    }
    check(found_special, std::format("{}: Special::wasm_atexit_wrapper entity present", target.triple));
  }

  // Verify zero __cxa_guard_acquire / __cxa_guard_release symbols on single-threaded Wasm.
  check(!u.entities.contains("__cxa_guard_acquire"), "no __cxa_guard_acquire on single-threaded Wasm");
  check(!u.entities.contains("__cxa_guard_release"), "no __cxa_guard_release on single-threaded Wasm");

  // Verify PMF by-value function signature: `(sret ptr, byval ptr) -> ()`.
  if (const auto* pmf_fn = find_fn("pass_pmf")) {
    check(value_params(*pmf_fn) == std::vector<T>{T::ptr, T::ptr}, "pass_pmf takes (sret ptr, arg ptr)");
    check(pmf_fn->results.empty(), "pass_pmf returns void via sret");
    check(pmf_fn->indirect_result == 1, "pass_pmf indirect_result == 1");
  }

  // Verify `main(int, char**)` mangles to `__main_argc_argv`, while `main()` mangles to `main`.
  {
    const pl::TranslationUnit& unit = u.session->get<pl::TuUnit>(tu);
    auto main_ent = std::ranges::find(unit.entities, unit.main, &pl::Entity::id);
    check(main_ent != unit.entities.end(), "main entity found");
    pl::ClassNames names = [](ast::EntityId) { return pl::ClassName{}; };
    auto sym = pl::symbol_name(u.session->interners(), main_ent->name, main_ent->type, true, main_ent->lang, names,
                               main_ent->scope, false, nullptr, false, {}, {}, ast::Compatibility::clang, target);
    check(sym && *sym == "__main_argc_argv",
          std::format("{}: main(int, char**) mangled to {}", target.triple, sym ? *sym : sym.error()));
  }
  {
    auto u0 = lower_source(target, "int main() { return 0; }");
    const pl::TranslationUnit& unit = u0.session->get<pl::TuUnit>(tu);
    auto main_ent = std::ranges::find(unit.entities, unit.main, &pl::Entity::id);
    pl::ClassNames names = [](ast::EntityId) { return pl::ClassName{}; };
    auto sym = pl::symbol_name(u0.session->interners(), main_ent->name, main_ent->type, true, main_ent->lang, names,
                               main_ent->scope, false, nullptr, false, {}, {}, ast::Compatibility::clang, target);
    check(sym && *sym == "__original_main",
          std::format("{}: main() mangled to {}", target.triple, sym ? *sym : sym.error()));
  }
}

void wasm_static_pmf_and_rtti_objects(const ast::Target& target) {
  namespace ow = ycxx::obj::wasm;
  const std::uint8_t ps = target.pointer_size;
  const ow::reloc_type want_table =
      ps == 4 ? ow::reloc_type::table_index_i32 : ow::reloc_type::table_index_i64;
  const ow::reloc_type want_mem =
      ps == 4 ? ow::reloc_type::memory_addr_i32 : ow::reloc_type::memory_addr_i64;

  // 1. Static PMF globals, static struct containing PMF, and static array of PMFs (no function bodies
  //    so Tu::run exercises initial_bytes / place_value end-to-end into a real Wasm relocatable .o).
  {
    const std::string src = R"(
struct Base2 {
  int b;
  virtual int v0(int);
  virtual int g(int);
  int h(int);
};
using Base2Pmf = int (Base2::*)(int);
struct Holder {
  Base2Pmf p;
};
Base2Pmf g_pmf_nv = &Base2::h;
Base2Pmf g_pmf_v = &Base2::g;
Base2Pmf g_pmf_null;
Holder g_holder_zero;
Base2Pmf g_tbl_zero[2];
int* g_data_ptr = nullptr;
int g_data_val = 42;
int* g_data_ref = &g_data_val;
)";
    pl::Session s;
    pp::Config cfg;
    cfg.target = &target;
    cfg.compatibility = ast::Compatibility::clang;
    s.set_source(tu, "static_pmf.cpp", src, "static_pmf.o", {}, cfg);
    const pl::TuValue& built = s.get<pl::Tu>(pl::Tu::Key{tu});
    check(built.errors.empty(), built.errors.empty() ? "static PMF Tu ok" : built.errors.front().detail());
    check(built.object.has_value() && built.object->wasm.has_value() && built.object->wasm->linking.has_value(),
          std::format("{}: static PMF Wasm object built", target.triple));
    if (built.object && built.object->wasm && built.object->wasm->linking) {
      const ow::module& m = *built.object->wasm;
      const auto spans = ow::compute_data_layout(m);
      const ow::reloc_section* data_relocs = nullptr;
      for (const auto& rs : m.relocs)
        if (rs.name == "DATA") data_relocs = &rs;

      auto find_sym = [&](std::string_view name) -> const ow::symbol_info* {
        for (const ow::symbol_info& sym : m.linking->symbols)
          if (ow::symbol_display_name(m, sym) == name && !sym.is_undefined() && sym.kind == ow::symbol_kind::data)
            return &sym;
        return nullptr;
      };
      auto read_word = [&](const ow::symbol_info& sym, std::uint64_t rel_off) -> std::uint64_t {
        const auto& bytes = m.data[sym.segment].bytes;
        const std::uint64_t off = sym.offset + rel_off;
        std::uint64_t v = 0;
        for (std::uint8_t i = 0; i < ps; ++i) v |= std::uint64_t(bytes[off + i]) << (8 * i);
        return v;
      };
      auto find_reloc = [&](const ow::symbol_info& sym, std::uint64_t rel_off) -> const ow::relocation* {
        if (!data_relocs) return nullptr;
        const std::uint32_t abs_off = spans[sym.segment].bytes_offset + sym.offset + std::uint32_t(rel_off);
        for (const ow::relocation& r : data_relocs->entries)
          if (r.offset == abs_off) return &r;
        return nullptr;
      };

      // g_pmf_nv: reloc at +0 with R_WASM_TABLE_INDEX_I32/I64, adj == 0.
      const auto* sym_nv = find_sym("g_pmf_nv");
      check(sym_nv != nullptr, "g_pmf_nv defined");
      if (sym_nv) {
        const auto* rel = find_reloc(*sym_nv, 0);
        check(rel && rel->type == want_table, std::format("{}: g_pmf_nv uses R_WASM_TABLE_INDEX", target.triple));
        check(read_word(*sym_nv, ps) == 0, "g_pmf_nv adj == 0");
      }
      // g_pmf_v: slot 1 -> byte offset ps, adj == 1, NO relocation.
      const auto* sym_v = find_sym("g_pmf_v");
      check(sym_v != nullptr, "g_pmf_v defined");
      if (sym_v) {
        check(!find_reloc(*sym_v, 0), "g_pmf_v has no relocation");
        check(read_word(*sym_v, 0) == ps, "g_pmf_v ptr == 1 * pointer_size");
        check(read_word(*sym_v, ps) == 1, "g_pmf_v adj == 1");
      }
      // g_pmf_null, g_holder_zero, g_tbl_zero: zero-filled (.bss) with no errors.
      const auto* sym_null = find_sym("g_pmf_null");
      check(sym_null != nullptr, "g_pmf_null defined");
      if (sym_null) check(sym_null->size == std::uint64_t(2) * ps, "g_pmf_null size == 2 * pointer_size");
      const auto* sym_hz = find_sym("g_holder_zero");
      check(sym_hz != nullptr, "g_holder_zero (struct containing PMF) defined");
      if (sym_hz) check(sym_hz->size == std::uint64_t(2) * ps, "g_holder_zero size == 2 * pointer_size");
      const auto* sym_tz = find_sym("g_tbl_zero");
      check(sym_tz != nullptr, "g_tbl_zero (array of PMFs) defined");
      if (sym_tz) check(sym_tz->size == std::uint64_t(4) * ps, "g_tbl_zero size == 4 * pointer_size");
      // g_data_ref: data pointer uses R_WASM_MEMORY_ADDR_I32/I64 (NOT table index).
      const auto* sym_dref = find_sym("g_data_ref");
      check(sym_dref != nullptr, "g_data_ref defined");
      if (sym_dref) {
        const auto* rel = find_reloc(*sym_dref, 0);
        check(rel && rel->type == want_mem, std::format("{}: g_data_ref uses R_WASM_MEMORY_ADDR", target.triple));
      }
    }
  }

  // 2. 4B/8B RTTI / __vmi_class_type_info size `(2 * ptr_size + 8) + 2 * ptr_size * n_bases`
  //    and vtable `wasm_table_index` vs RTTI `wasm_memory_addr` relocations.
  {
    struct EmptyConstants : pl::Constants {
      std::optional<StringObject> string_object(ast::ConstId) const override { return std::nullopt; }
      std::optional<Address> address(ast::ConstId) const override { return std::nullopt; }
      ast::ConstId address_of(ast::ConstId) override { return ast::ConstId::none; }
    } consts;
    ast::Interners in;
    sema::World world{in, target};
    pl::TranslationUnit unit;
    unit.name = "rtti_vmi.o";
    const ast::QualType void_t = ast::builtin(in, ast::Builtin::void_);
    const ast::QualType fn_t = in.intern_type(ast::TFunction{
        void_t, in.intern_seq(std::span<const ast::QualType>{}), ast::ConstId::none, false,
        ast::Cv::none, ast::RefQual::none, ast::LangLinkage::c});
    auto make_cls = [&](std::string_view name) {
      return world.entities.entity({sema::EntityKind::class_, in.names.intern(name), void_t,
                                    ast::LangLinkage::cxx, ast::Linkage::external, {}, ast::EntityId::none});
    };
    const ast::EntityId derived_cls = make_cls("Derived");
    const ast::EntityId base1_cls = make_cls("Base1");
    const ast::EntityId base2_cls = make_cls("Base2");
    const ast::EntityId vtable_id = in.entities.add<ast::EntityId>(ast::seed("vmi vtable"));
    const ast::EntityId slot_fn_id = in.entities.add<ast::EntityId>(ast::seed("vmi slot fn"));
    auto add_ent = [&](ast::EntityId id, std::string name, ast::QualType type, bool is_fn = false,
                       ast::LangLinkage lang = ast::LangLinkage::cxx, ast::EntityId scope = ast::EntityId::none,
                       pl::Special sp = pl::Special::none) {
      pl::Entity e{};
      e.id = id;
      e.name = std::move(name);
      e.type = type;
      e.is_function = is_fn;
      e.lang = lang;
      e.scope = scope;
      e.special = sp;
      unit.entities.push_back(std::move(e));
    };
    add_ent(vtable_id, "Derived", void_t, false, ast::LangLinkage::cxx, derived_cls, pl::Special::virtual_table);
    add_ent(slot_fn_id, "vfn", fn_t, true, ast::LangLinkage::c);
    add_ent(derived_cls, "Derived", void_t);
    add_ent(base1_cls, "Base1", void_t);
    add_ent(base2_cls, "Base2", void_t);
    pl::DynamicTable dt{};
    dt.entity = vtable_id;
    dt.cls = derived_cls;
    dt.slots = {slot_fn_id};
    dt.vmi = true;
    dt.vmi_flags = 0;
    dt.vmi_bases = {{base1_cls, 2}, {base2_cls, 2 | (8 << 8)}};
    unit.dynamic_tables.push_back(std::move(dt));

    pl::UnitStore units;
    pl::Universe univ{&in, &consts, &target, &world, &units, &world, &world, &world, &world, &world, &world};
    pl::Bind bind(univ);
    engine::Db db;
    const obj::target arch = target.pointer_size == 4 ? obj::target::wasm32 : obj::target::wasm64;
    db.set<pl::CostModelIn>(arch, {});
    db.set<pl::OptCacheSnapshot>(arch, {});
    db.set<pl::OptLevel>(arch, 0);
    db.set<pl::TuSourceIn>(tu, {unit.name, std::nullopt, unit});
    const pl::TuValue& rtti_val = db.get<pl::Tu>(pl::Tu::Key{tu});
    check(rtti_val.errors.empty(), rtti_val.errors.empty() ? "VMI RTTI compiled" : rtti_val.errors.front().detail());
    if (rtti_val.object && rtti_val.object->wasm && rtti_val.object->wasm->linking) {
      const ow::module& m = *rtti_val.object->wasm;
      const auto spans = ow::compute_data_layout(m);
      const ow::reloc_section* data_relocs = nullptr;
      for (const auto& rs : m.relocs)
        if (rs.name == "DATA") data_relocs = &rs;
      bool checked_vti = false, checked_vtv = false;
      for (const ow::symbol_info& sym : m.linking->symbols) {
        if (sym.is_undefined() || sym.kind != ow::symbol_kind::data) continue;
        const std::string_view sname = ow::symbol_display_name(m, sym);
        const std::uint32_t base = spans[sym.segment].bytes_offset + sym.offset;
        if (sname == "_ZTI7Derived") {
          checked_vti = true;
          const std::uint64_t expected_size = (2 * std::uint64_t(ps) + 8) + 2 * std::uint64_t(ps) * 2;
          check(sym.size == expected_size,
                std::format("{}: _ZTI7Derived size {} == {}", target.triple, sym.size, expected_size));
          int mem_relocs = 0;
          if (data_relocs) {
            for (const ow::relocation& r : data_relocs->entries) {
              if (r.offset < base || r.offset >= base + expected_size) continue;
              check(r.type == want_mem, std::format("{}: _ZTI7Derived uses R_WASM_MEMORY_ADDR", target.triple));
              ++mem_relocs;
            }
          }
          check(mem_relocs == 4, std::format("{}: _ZTI7Derived has 4 RTTI relocs (vmi_vtable, name, 2 bases), got {}",
                                             target.triple, mem_relocs));
        } else if (sname == "_ZTV7Derived") {
          checked_vtv = true;
          check(sym.size == 3 * std::uint64_t(ps),
                std::format("{}: _ZTV7Derived size == 3 * pointer_size", target.triple));
          bool saw_rtti_mem = false, saw_slot_table = false;
          if (data_relocs) {
            for (const ow::relocation& r : data_relocs->entries) {
              if (r.offset == base + ps && r.type == want_mem) saw_rtti_mem = true;
              if (r.offset == base + 2 * ps && r.type == want_table) saw_slot_table = true;
            }
          }
          check(saw_rtti_mem, std::format("{}: vtable RTTI slot uses R_WASM_MEMORY_ADDR", target.triple));
          check(saw_slot_table, std::format("{}: vtable fn slot uses R_WASM_TABLE_INDEX", target.triple));
        }
      }
      check(checked_vti, std::format("{}: _ZTI7Derived emitted", target.triple));
      check(checked_vtv, std::format("{}: _ZTV7Derived emitted", target.triple));
    }
  }
}

void wasm_pmf_sema_negative(const ast::Target& target) {
  auto expect_front_fail = [&](std::string_view label, std::string src) {
    pl::Session s;
    pp::Config cfg;
    cfg.target = &target;
    cfg.compatibility = ast::Compatibility::clang;
    s.set_source(tu, "neg_pmf.cpp", std::move(src), "neg_pmf.o", {}, cfg);
    const pl::TranslationUnit& unit = s.get<pl::TuUnit>(tu);
    check(unit.front_failed, std::format("{}: expected front-end rejection for {}", target.triple, label));
  };

  // [conv.mem]/2: direct virtual base conversion must be rejected.
  expect_front_fail("direct virtual base PMF conversion", R"(
struct VB { int f(int x) { return x; } };
struct D : virtual VB {};
int (D::*bad)(int) = &VB::f;
)");

  // [conv.mem]/2: base of a virtual base conversion must be rejected.
  expect_front_fail("base-of-virtual-base PMF conversion", R"(
struct B { int f(int x) { return x; } };
struct VB : B {};
struct D : virtual VB {};
int (D::*bad)(int) = &B::f;
)");

  // [conv.mem]/2: inaccessible (private) base conversion must be rejected.
  expect_front_fail("private base PMF conversion", R"(
struct B { int f(int x) { return x; } };
struct D : private B {};
int (D::*bad)(int) = &B::f;
)");
}

void wasm_varargs_scoped_enums(const ast::Target& target) {
  using T = l2::Type;
  const T pi = l2::ptr_int(target.pointer_size);
  const std::string src = R"(
enum class E8 : signed char { a = -3 };
enum class EU8 : unsigned char { a = 250 };
enum class E16 : short { a = -5 };
enum class EBool : bool { f, t };

extern "C" int sink(int, ...);

extern "C" int call_scoped_enum_literals() {
  return sink(0, E8::a, EU8::a, E16::a, EBool::t, 77);
}

extern "C" int call_scoped_enum_params(E8 a, EU8 b, E16 c, EBool d) {
  return sink(0, a, b, c, d, 77);
}
)";
  auto u = lower_source(target, src);

  auto verify_enum_va_fn = [&](std::string_view fn_name) {
    auto it = u.functions.find(std::string(fn_name));
    check(it != u.functions.end(), std::format("{}: missing {}", target.triple, fn_name));
    if (it == u.functions.end()) return;
    const l2::Function& vf = it->second;

    bool found_20b_buf = false;
    std::map<std::uint32_t, std::int64_t> const_pi;
    std::map<std::uint32_t, std::int64_t> ptr_offset;
    std::map<std::uint32_t, std::pair<l2::Op, l2::Type>> def_op;
    struct StoredSlot {
      std::int64_t offset;
      l2::Type type;
      l2::Op op;
      l2::Type src_type;
    };
    std::vector<StoredSlot> stores;

    for (std::uint32_t i = 0; i < vf.nodes.size(); ++i) {
      const ir::NodeId nid{i};
      const l2::Node& nd = vf.node(nid);
      const auto imms = vf.imms_of(nid);
      const auto ops = vf.operands_of(nid);
      if (nd.nres == 1) {
        const ir::ValueId r = vf.result(nid, 0);
        const l2::Type src_t = ops.empty() ? l2::Type::state : vf.type(ops[0]);
        def_op[ir::raw(r)] = {nd.op, src_t};
        if (nd.op == l2::Op::const_ && vf.type(r) == pi) const_pi[ir::raw(r)] = std::int64_t(imms[0]);
      }
      if (nd.op == l2::Op::alloca && nd.nres == 1 && imms[0] == 20 && imms[1] == 4) {
        found_20b_buf = true;
        ptr_offset[ir::raw(vf.result(nid, 0))] = 0;
      } else if (nd.op == l2::Op::ptradd && nd.nres == 1) {
        if (auto base = ptr_offset.find(ir::raw(ops[0])); base != ptr_offset.end())
          if (auto off = const_pi.find(ir::raw(ops[1])); off != const_pi.end())
            ptr_offset[ir::raw(vf.result(nid, 0))] = base->second + off->second;
      } else if (nd.op == l2::Op::store && ops.size() == 3) {
        if (auto off = ptr_offset.find(ir::raw(ops[1])); off != ptr_offset.end()) {
          auto d = def_op.find(ir::raw(ops[2]));
          stores.push_back({off->second, vf.type(ops[2]), d != def_op.end() ? d->second.first : l2::Op::const_,
                            d != def_op.end() ? d->second.second : l2::Type::state});
        }
      }
    }

    check(found_20b_buf, std::format("{}: {}: 20B/align-4 varargs buffer alloca", target.triple, fn_name));
    check(stores.size() == 5, std::format("{}: {}: expected 5 varargs stores, got {}", target.triple, fn_name, stores.size()));
    if (stores.size() != 5) return;
    // Offset 0: E8 (signed char) -> sext i8 -> i32.
    check(stores[0].offset == 0 && stores[0].type == T::i32 && stores[0].op == l2::Op::sext && stores[0].src_type == T::i8,
          std::format("{}: {}: slot 0 (E8) is sext i8->i32 at +0", target.triple, fn_name));
    // Offset 4: EU8 (unsigned char) -> zext i8 -> i32.
    check(stores[1].offset == 4 && stores[1].type == T::i32 && stores[1].op == l2::Op::zext && stores[1].src_type == T::i8,
          std::format("{}: {}: slot 1 (EU8) is zext i8->i32 at +4", target.triple, fn_name));
    // Offset 8: E16 (short) -> sext i16 -> i32.
    check(stores[2].offset == 8 && stores[2].type == T::i32 && stores[2].op == l2::Op::sext && stores[2].src_type == T::i16,
          std::format("{}: {}: slot 2 (E16) is sext i16->i32 at +8", target.triple, fn_name));
    // Offset 12: EBool (bool) -> zext i1 -> i32.
    check(stores[3].offset == 12 && stores[3].type == T::i32 && stores[3].op == l2::Op::zext && stores[3].src_type == T::i1,
          std::format("{}: {}: slot 3 (EBool) is zext i1->i32 at +12", target.triple, fn_name));
    // Offset 16: trailing int (77) -> i32.
    check(stores[4].offset == 16 && stores[4].type == T::i32,
          std::format("{}: {}: slot 4 (int) is i32 at +16", target.triple, fn_name));
  };

  verify_enum_va_fn("call_scoped_enum_literals");
  verify_enum_va_fn("call_scoped_enum_params");

  // Defense-in-depth: synthetic L1 Op::va_arg for narrow scalar (i8/i16/i1) aligns to 4 and steps by 4.
  constexpr ast::QualType ty_ptr_va{1};
  constexpr ast::QualType ty_i8{2};
  constexpr ast::QualType ty_i16{3};
  constexpr ast::QualType ty_bool{4};
  struct NarrowVaLayout {
    std::uint8_t ps;
    ir::TypeLayout type(ast::QualType t) const {
      using enum ir::TypeKind;
      if (t == ty_ptr_va) return {pointer, ps, ps, false, {}};
      if (t == ty_i8) return {integer, 1, 1, true, {}};
      if (t == ty_i16) return {integer, 2, 2, true, {}};
      if (t == ty_bool) return {boolean, 1, 1, false, {}};
      return {};
    }
    ir::SubObject step(ast::QualType, ir::PathStep) const { return {}; }
    ir::ConstValue constant(ast::ConstId) const { return {}; }
  };
  ir::Builder b;
  const ir::Ty params[] = {ir::Ty::state(), ir::Ty::of(ty_ptr_va)};
  const ir::BlockId entry = b.add_block(params);
  ir::ValueId st = b.param(entry, 0);
  const ir::ValueId ap = b.param(entry, 1);
  for (ast::QualType qt : {ty_i8, ty_i16, ty_bool}) {
    const ir::Ty res[] = {ir::Ty::state(), ir::Ty::of(qt)};
    const ir::ValueId ops[] = {st, ap};
    const ir::NodeId vn = b.emit(entry, ir::Op::va_arg, 0, res, ops, {}, {});
    st = b.result(vn, 0);
  }
  const ir::ValueId ret_ops[] = {st};
  b.emit(entry, ir::Op::ret, 0, {}, ret_ops, {}, {});
  auto built = b.finish();
  check(built.has_value(), built ? "narrow va_arg L1 built" : built.error());
  if (!built) return;
  ir::LowerConfig cfg{};
  cfg.pointer_bytes = target.pointer_size;
  cfg.wasm_abi = true;
  cfg.binary128 = true;
  auto lowered = ir::lower(built->function, ast::EntityId(1), NarrowVaLayout{target.pointer_size}, cfg);
  check(lowered.has_value(), lowered ? "narrow va_arg lowered" : lowered.error().message);
  if (!lowered) return;
  check(l2::verify(*lowered).has_value(), "narrow va_arg L2 verifies");
  int step4_count = 0;
  for (std::uint32_t i = 0; i < lowered->nodes.size(); ++i) {
    const ir::NodeId nid{i};
    const l2::Node& nd = lowered->node(nid);
    if (nd.op == l2::Op::ptradd && nd.nres == 1) {
      const ir::ValueId step_v = lowered->operands_of(nid)[1];
      for (std::uint32_t j = 0; j < lowered->nodes.size(); ++j) {
        const ir::NodeId jid{j};
        const l2::Node& jnd = lowered->node(jid);
        if (jnd.op == l2::Op::const_ && jnd.nres == 1 && lowered->result(jid, 0) == step_v &&
            lowered->imms_of(jid)[0] == 4)
          ++step4_count;
      }
    }
  }
  check(step4_count == 3, std::format("{}: narrow va_arg emits 3 ptradd+4 steps, got {}", target.triple, step4_count));
}

void wasm_pmf_selection_and_default_source(const ast::Target& target) {
  // Part A: Full L1->L2 lowering for non-value trap arms, comma, nested ternary, aggregate init,
  // return statement, and DefaultArg/DefaultSourceContext (__builtin_LINE()) through pmf_words
  // under base_to_derived conversion.
  {
    const std::string src = R"(
struct Base1 { int a = 1; };
struct Base2 {
  int b = 2;
  virtual int g(int x) { return b + x; }
  int h(int x) { return b * x; }
};
struct Derived : Base1, Base2 {
  int c = 3;
};
using Base2Pmf = int (Base2::*)(int);
using DerivedPmf = int (Derived::*)(int);
struct PmfHolder { Base2Pmf fn; };

extern "C" int record_line(int line);

Base2Pmf ret_trap_arm(bool cond) {
  return cond ? &Base2::g : (__builtin_trap(), &Base2::h);
}

int local_agg_nested_comma_pmf(Derived& d, bool c1, bool c2) {
  Base2Pmf p1 = c1 ? &Base2::g : (c2 ? &Base2::h : (__builtin_trap(), &Base2::g));
  PmfHolder h = { c1 ? &Base2::g : (__builtin_trap(), &Base2::h) };
  Base2Pmf p2 = (__builtin_trap(), &Base2::g);
  return (d.*p1)(1) + (d.*h.fn)(2) + (d.*p2)(3);
}

#line 100
int call_with_default_pmf(Derived& d, DerivedPmf p = (record_line(__builtin_LINE()), &Base2::g)) {
  return (d.*p)(1);
}

int invoke_default_pmf(Derived& d) {
#line 777
  return call_with_default_pmf(d);
}
)";
    auto u = lower_source(target, src);
    check(u.functions.contains("ret_trap_arm"), std::format("{}: ret_trap_arm lowered", target.triple));
    check(u.functions.contains("local_agg_nested_comma_pmf"),
          std::format("{}: local_agg_nested_comma_pmf lowered", target.triple));
    auto it = u.functions.find("invoke_default_pmf");
    check(it != u.functions.end(), std::format("{}: invoke_default_pmf lowered", target.triple));
    if (it != u.functions.end()) {
      // Verify `__builtin_LINE()` inside the default PMF argument (wrapped in `base_to_derived`
      // conversion -> `pmf_words` -> `DefaultSourceContext`) evaluates to caller line 777, not 100.
      const l2::Function& fn = it->second;
      bool saw_caller_line = false;
      bool saw_decl_line = false;
      for (std::uint32_t i = 0; i < fn.nodes.size(); ++i) {
        const ir::NodeId nid{i};
        const l2::Node& nd = fn.node(nid);
        if (nd.op == l2::Op::const_ && nd.nres == 1 && fn.type(fn.result(nid, 0)) == l2::Type::i32) {
          const std::uint64_t val = fn.imms_of(nid)[0];
          if (val == 777) saw_caller_line = true;
          if (val == 100) saw_decl_line = true;
        }
      }
      check(saw_caller_line, std::format("{}: pmf_words preserves DefaultSourceContext caller line 777", target.triple));
      check(!saw_decl_line, std::format("{}: pmf_words does not leak default-arg declaration line 100", target.triple));
    }
  }

  // Part B: IRGen verification for all 5 `throw 1` Wasm PMF initializer forms (local var, return,
  // aggregate initializer `{ ... }`, nested ternary, and comma `(throw 1, &Base2::g)`).
  // Previously rejected by `class_selection` / `selecting_initializer_` before reaching `pmf_words`.
  {
    const std::string src = R"(
struct Base2 {
  int b = 2;
  virtual int g(int x) { return b + x; }
  int h(int x) { return b * x; }
};
using Base2Pmf = int (Base2::*)(int);
struct PmfHolder { Base2Pmf fn; };

int local_throw(Base2& b, bool cond) {
  Base2Pmf p = cond ? &Base2::g : throw 1;
  return (b.*p)(1);
}

Base2Pmf return_throw(bool cond) {
  return cond ? &Base2::g : throw 1;
}

int agg_throw(Base2& b, bool cond) {
  PmfHolder h = { cond ? &Base2::g : throw 1 };
  return (b.*h.fn)(2);
}

int nested_throw(Base2& b, bool c1, bool c2) {
  Base2Pmf p = c1 ? &Base2::g : (c2 ? &Base2::h : throw 1);
  return (b.*p)(3);
}

int comma_throw(Base2& b) {
  Base2Pmf p = (throw 1, &Base2::g);
  return (b.*p)(4);
}
)";
    pl::Session s;
    pp::Config cfg;
    cfg.target = &target;
    cfg.compatibility = ast::Compatibility::clang;
    s.set_source(tu, "pmf_throw.cpp", src, "pmf_throw.o", {}, cfg);
    const pl::TranslationUnit& unit = s.get<pl::TuUnit>(tu);
    check(!unit.front_failed, std::format("{}: pmf_throw frontend succeeded", target.triple));
    int checked_fns = 0;
    for (const pl::FunctionDef& f : unit.functions) {
      auto e = std::ranges::find(unit.entities, f.entity, &pl::Entity::id);
      if (e == unit.entities.end()) continue;
      if (e->name != "local_throw" && e->name != "return_throw" && e->name != "agg_throw" &&
          e->name != "nested_throw" && e->name != "comma_throw")
        continue;
      ++checked_fns;
      const pl::FunctionIrValue& ig = s.get<pl::FunctionIr>({tu, f.entity});
      check(!ig.error && ig.body.has_value(),
            std::format("{}: FunctionIr {} failed: {}", target.triple, e->name, ig.error ? ig.error->message : "no body"));
      if (ig.body) {
        const bool has_throw = std::ranges::any_of(ig.body->nodes, [](const ir::Node& nd) {
          return nd.op == ir::Op::throw_;
        });
        check(has_throw, std::format("{}: IrGen {} emitted ir::Op::throw_", target.triple, e->name));
      }
    }
    check(checked_fns == 5, std::format("{}: checked all 5 throw PMF functions, got {}", target.triple, checked_fns));
  }
}

}  // namespace

int main() {
  pointer_width_verify();
  wasm_legalize_128bit();
  wasm_varargs_bitint_singleton_align();
  l2body_hash_and_serialize();
  wasm_abi_records_and_128(ast::wasm32_unknown);
  wasm_abi_records_and_128(ast::wasm64_unknown);
  wasm_varargs_scoped_enums(ast::wasm32_unknown);
  wasm_varargs_scoped_enums(ast::wasm64_unknown);
  wasm_cxx_abi(ast::wasm32_unknown);
  wasm_cxx_abi(ast::wasm64_unknown);
  wasm_pmf_selection_and_default_source(ast::wasm32_unknown);
  wasm_pmf_selection_and_default_source(ast::wasm64_unknown);
  wasm_static_pmf_and_rtti_objects(ast::wasm32_unknown);
  wasm_static_pmf_and_rtti_objects(ast::wasm64_unknown);
  wasm_pmf_sema_negative(ast::wasm32_unknown);
  wasm_pmf_sema_negative(ast::wasm64_unknown);
  return ycxx::unit::result("l2_wasm");
}
