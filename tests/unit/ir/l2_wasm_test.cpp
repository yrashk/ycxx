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
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace engine = ycxx::engine;
namespace ir = ycxx::ir;
namespace l2 = ycxx::l2;
namespace obj = ycxx::obj;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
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
struct SingleBool { bool b; };
struct SingleBF { int x : 5; };
struct SingleNuaInt { [[no_unique_address]] Empty e; int x; };
struct SingleOverAligned { alignas(8) int x; };
struct Single128 { __int128 x; };
struct SingleLD { long double x; };
struct Pair { int a; int b; };
union U1 { int a; };
union U2 { int a; float b; };

extern "C" {
  Empty take_empty(Empty e, int k) { return e; }
  EmptyOA take_empty_oa(EmptyOA e) { return e; }
  EmptyNua take_empty_nua(EmptyNua e) { return e; }
  EmptyBF take_empty_bf(EmptyBF e) { return e; }
  NonEmptyWrap take_nonempty_wrap(NonEmptyWrap w) { return w; }
  SingleInt take_single_int(SingleInt s) { return s; }
  SingleSChar take_single_schar(SingleSChar s) { return s; }
  SingleBool take_single_bool(SingleBool s) { return s; }
  SingleBF take_single_bf(SingleBF s) { return s; }
  SingleNuaInt take_single_nua_int(SingleNuaInt s) { return s; }
  SingleOverAligned take_over_aligned(SingleOverAligned s) { return s; }
  Single128 take_single_128(Single128 s) { return s; }
  SingleLD take_single_ld(SingleLD s) { return s; }
  Pair take_pair(Pair p) { return p; }
  U1 take_u1(U1 u) { return u; }
  U2 take_u2(U2 u) { return u; }
  __int128 add128(__int128 a, __int128 b) { return a + b; }
  long double addld(long double a, long double b) { return a + b; }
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
    return sum_va(4, 1, 2LL, (__int128)3, 4.0L, e, s, p);
  }
  int (*fn_ptr_test())(int, ...) { return &sum_va; }
}
)";
  auto u = lower_source(target, src);
  using T = l2::Type;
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
  expect_sig("take_single_bool", {T::i8}, {T::i32});
  expect_sig("take_single_bf", {T::i32}, {T::i32});
  expect_sig("take_single_nua_int", {T::i32}, {T::i32});
  expect_sig("take_over_aligned", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_single_128", {T::ptr, T::i64, T::i64}, {}, 1);
  expect_sig("take_single_ld", {T::ptr, T::i64, T::i64}, {}, 1);
  expect_sig("take_pair", {T::ptr, T::ptr}, {}, 1);
  expect_sig("take_u1", {T::i32}, {T::i32});
  expect_sig("take_u2", {T::ptr, T::ptr}, {}, 1);
  expect_sig("add128", {T::ptr, T::i64, T::i64, T::i64, T::i64}, {}, 1);
  expect_sig("addld", {T::ptr, T::i64, T::i64, T::i64, T::i64}, {}, 1);
  expect_sig("sum_va", {T::i32, T::ptr}, {T::i32});
  expect_sig("call_va", {}, {T::i32});

  // Check function_symbols tracks func_addr (`&sum_va`).
  check(!u.functions.at("fn_ptr_test").function_symbols.empty(),
        std::format("{}: fn_ptr_test records function_symbols", target.triple));
}

void wasm_cxx_abi(const ast::Target& target) {
  // 1. C1/C2/D1/D2 return `this`, D0 returns void, __cxa_atexit uses void(void*) wrapper,
  //    single-threaded static local guard uses inline byte check (zero __cxa_guard_* calls),
  //    and PMFs (virtual, non-virtual, multiple inheritance, null, bool, eq, by-value) lower cleanly.
  const std::string src = R"(
struct Obj {
  int v;
  Obj(int x) : v(x) {}
  ~Obj() { v = 0; }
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
};

using Base2Pmf = int (Base2::*)(int);
using DerivedPmf = int (Derived::*)(int);

Base2Pmf g_pmf_nv = &Base2::h;
Base2Pmf g_pmf_v = &Base2::g;
Base2Pmf g_pmf_null = nullptr;

DerivedPmf pass_pmf(DerivedPmf p) { return p; }

int test_pmf(Derived& d, Derived* dp, bool use_virt) {
  Base2Pmf bp = use_virt ? g_pmf_v : g_pmf_nv;
  DerivedPmf dp_conv = bp;
  DerivedPmf p2 = pass_pmf(dp_conv);
  DerivedPmf null_p = g_pmf_null;
  bool ok = (bool)p2 && (p2 != null_p) && !(bool)null_p;
  int r1 = (d.*p2)(10);
  int r2 = (dp->*bp)(20);
  return ok ? (r1 + r2) : -1;
}

int main(int argc, char** argv) {
  Derived d;
  return static_local_test(argc) + test_pmf(d, &d, argv != nullptr);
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

  // C1 and D1 return ptr (`this`), while deleting destructor D0 returns void.
  if (const auto* f = find_fn("Obj::C1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: Obj::C1 returns ptr", target.triple));
  if (const auto* f = find_fn("~Obj::D1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: ~Obj::D1 returns ptr", target.triple));
  if (const auto* f = find_fn("~Base1::D1"))
    check(f->results == std::vector<T>{T::ptr}, std::format("{}: ~Base1::D1 returns ptr", target.triple));
  if (const auto* f = find_fn("~Base1::D0"))
    check(f->results.empty(), std::format("{}: ~Base1::D0 returns void", target.triple));

  // Verify synthesized __cxx_atexit_dtor wrapper exists and returns void (not ptr!).
  bool found_wrapper = false;
  for (const auto& [name, fn] : u.functions) {
    if (name.starts_with("__cxx_atexit_dtor.")) {
      found_wrapper = true;
      check(value_params(fn) == std::vector<T>{T::ptr}, "atexit wrapper takes (ptr)");
      check(fn.results.empty(), "atexit wrapper returns void");
    }
  }
  check(found_wrapper, std::format("{}: synthesized __cxx_atexit_dtor wrapper present", target.triple));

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
    check(sym && *sym == "main",
          std::format("{}: main() mangled to {}", target.triple, sym ? *sym : sym.error()));
  }
}

}  // namespace

int main() {
  pointer_width_verify();
  wasm_legalize_128bit();
  l2body_hash_and_serialize();
  wasm_abi_records_and_128(ast::wasm32_unknown);
  wasm_abi_records_and_128(ast::wasm64_unknown);
  wasm_cxx_abi(ast::wasm32_unknown);
  wasm_cxx_abi(ast::wasm64_unknown);
  return ycxx::unit::result("l2_wasm");
}
