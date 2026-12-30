// `lower`, L1 to L2 (#26, the α subset): golden L2 for C-like bodies written in L1's text form,
// `l2::verify` on every result, and an error naming the node for what the subset leaves out.
import std;
import ycxx.ir;
import ycxx.ir.l2;
import ycxx.ir.legalize;
import ycxx.ir.lower;
import ycxx.unit;
import ycxx.unit.codegen;
import ycxx.unit.tail_chain;

using ycxx::unit::check;
namespace ir = ycxx::ir;
namespace l2 = ycxx::l2;

namespace {

std::expected<std::string, std::string> lower_text(std::string_view text) {
  auto fs = ir::parse(text);
  if (!fs) return std::unexpected(std::format("line {}: {}", fs.error().line, fs.error().message));
  std::string out;
  for (const auto& f : *fs) {
    if (auto v = ir::verify(f.body); !v) return std::unexpected("L1: " + v.error());
    auto l = ir::lower(f.body, f.name, ycxx::unit::TestLayout{});
    if (!l) return std::unexpected(std::format("node {}: {}", ir::raw(l.error().node), l.error().message));
    if (auto v = l2::verify(*l); !v) return std::unexpected("L2: " + v.error());
    out += l2::print(f.name, *l);
  }
  return out;
}

void golden(std::string_view what, std::string_view l1, std::string_view want) {
  auto got = lower_text(l1);
  if (!got) {
    check(false, std::format("{}: {}", what, got.error()));
    return;
  }
  check(*got == want, std::format("{}: lowers to\n{}\nwant\n{}", what, *got, want));
}

void fails(std::string_view what, std::string_view l1, std::string_view message) {
  auto got = lower_text(l1);
  check(!got && got.error().contains(message),
        std::format("{}: fails with `{}`, got {}", what, message, got ? *got : got.error()));
}

void test_shift_preconditions() {
  static_assert(ir::l1_format_version >= 2);
  constexpr std::string_view strict = R"(
func @2 {
^0(%s: !state, %value: T1, %amount: T14):
  %shifted: T1 = shl nsw nonnegative_lhs %value, %amount
  ret %s, %shifted
}
)";
  auto parsed = ir::parse(strict);
  if (parsed && parsed->size() == 1) {
    const auto& f = parsed->front();
    auto printed = ir::parse(ir::print(f.name, f.body));
    check(printed && printed->size() == 1 && printed->front().body == f.body, "strict shift survives L1 text round trip");
    std::string ordinary(strict);
    constexpr std::string_view flag = "nonnegative_lhs ";
    ordinary.erase(strict.find(flag), flag.size());
    auto plain = ir::parse(ordinary);
    check(plain && plain->size() == 1 && ir::fingerprint(plain->front().body) != ir::fingerprint(f.body),
          "the left-operand precondition participates in L1 identity");
  }
  golden("both original shift preconditions feed the actual shifted count", strict,
         R"(func @2 {
^0(%0: !state, %1: i32, %2: i64):
  %3: i32 = trunc %2
  %4: i64 = const [32]
  %5: i1 = icmp %2, %4 [ult]
  %6: i32 = const [0]
  %7: i1 = icmp %1, %6 [sge]
  %8: i1 = and %5, %7
  %9: i32 = const [32]
  %10: i32 = select %8, %3, %9
  %11: i32 = shl nsw %1, %10
  ret %0, %11
}
)");
}

void test_scalars() {
  // int fact(int n) { return n <= 1 ? 1 : n * fact(n - 1); }, as branches.
  golden("fact", R"(
func @2 {
^0(%s: !state, %n: T1):
  %one: T1 = const [#1]
  %c: T2 = icmp %n, %one [sle]
  cond_br %c ^1, ^2
^1:
  ret %s, %one
^2:
  %m: T1 = sub nsw %n, %one
  %s3: !state, %r: T1 = call %s, %m [@2, 0, 0, 0]
  %p: T1 = mul nsw %n, %r
  ret %s3, %p
}
)",
         R"(func @2 {
^0(%0: !state, %1: i32):
  %2: i32 = const [1]
  %3: i1 = icmp %1, %2 [sle]
  cond_br %3 ^2, ^1
^1:
  %4: i32 = sub nsw %1, %2
  %5: !state, %6: i32 = call %0, %4 [@2, 1, 0, 0]
  %7: i32 = mul nsw %1, %6
  ret %5, %7
^2:
  ret %0, %2
}
)");

  // Narrow parameters and arguments keep their width, and the call records which arguments are
  // signed (the mask after the callee); a narrow result is returned extended to 32 bits and
  // truncated by the caller; a bool is zero-extended.
  golden("narrow", R"(
func @3 {
^0(%s: !state, %c: T5, %b: T2, %u: T10):
  %w: T1 = iconv %c
  %x: T4 = iconv %u
  %s1: !state, %r: T5 = call %s, %c, %b [@4, 0, 0, 0]
  %t: T2 = tobool %w
  %v: T13 = iconv %x
  ret %s1, %t
}
)",
         R"(func @3 {
^0(%0: !state, %1: i8, %2: i1, %3: i8):
  %4: i32 = zext %3
  %5: i16 = trunc %4
  %6: !state, %7: i32 = call %0, %1, %2 [@4, 1, 0, 0]
  %8: i8 = trunc %7
  %9: i32 = sext %1
  %10: i32 = const [0]
  %11: i1 = icmp %9, %10 [ne]
  %12: i32 = zext %11
  ret %6, %12
}
)");
}

void test_memory() {
  // Locals: alloc, erroneous initialization as zero stores, paths as byte offsets, bool as a byte.
  golden("locals", R"(
func @5 {
^0(%s0: !state, %v: T1, %f: T2):
  %s1: !state, %p: T12 = alloc %s0 [T11, automatic, erroneous]
  %s2: !state, %q: T16 = alloc %s1 [T2, automatic, indeterminate]
  %s3: !state = obj.begin %s2, %p [T11]
  %s4: !state = store %s3, %p, %v [T1, /f0]
  %w: T3 = iconv %v
  %s5: !state = store %s4, %p, %w [T3, /f1]
  %s6: !state = store %s5, %q, %f [T2, /]
  %x: T3 = load %s6, %p [T3, /f1]
  %g: T2 = load %s6, %q [T2, /]
  %s7: !state = obj.end %s6, %p
  %y: T1 = iconv %x
  ret %s7, %y
}
)",
         R"(func @5 {
^0(%0: !state, %1: i32, %2: i1):
  %3: ptr = alloca [16, 8, 0]
  %4: i64 = const [0]
  %5: !state = store %0, %3, %4 [T11]
  %6: i64 = const [8]
  %7: ptr = ptradd %3, %6
  %8: i64 = const [0]
  %9: !state = store %5, %7, %8 [T11]
  %10: ptr = alloca [1, 1, 1]
  %11: !state = store %9, %3, %1 [T1]
  %12: i64 = sext %1
  %13: i64 = const [8]
  %14: ptr = ptradd %3, %13
  %15: !state = store %11, %14, %12 [T3]
  %16: i8 = zext %2
  %17: !state = store %15, %10, %16 [T2]
  %18: i64 = const [8]
  %19: ptr = ptradd %3, %18
  %20: i64 = load %17, %19 [T3]
  %21: i8 = load %17, %10 [T2]
  %22: i1 = trunc %21
  %23: i32 = trunc %20
  ret %17, %23
}
)");

  // Globals, string literals and pointer arithmetic.
  golden("pointers", R"(
func @6 {
^0(%s: !state, %i: T1):
  %g: T9 = global [@100]
  %p: T6 = ptr_member %g [T6, /e0]
  %q: T6 = ptr_add %p, %i [T5]
  %c: T5 = load %s, %q [T5, /]
  %d: T3 = ptr_diff %q, %p [T5]
  %n: T7 = ptr_add %g, %i [T1]
  %e: T2 = ptr_cmp %p, %q [lt]
  %z: T2 = tobool %p
  %s1: !state, %r: T1 = call %s, %p [@101, 0, 0, 0]
  ret %s1, %r
}
)",
         R"(func @6 {
^0(%0: !state, %1: i32):
  %2: ptr = symbol [@100]
  %3: i64 = sext %1
  %4: ptr = ptradd %2, %3
  %5: i64 = ptr2int %4
  %6: i64 = ptr2int %2
  %7: i64 = sub nsw %5, %6
  %8: i64 = sext %1
  %9: i64 = const [4]
  %10: i64 = mul nsw %8, %9
  %11: ptr = ptradd %2, %10
  %12: i1 = icmp %2, %4 [ult]
  %13: ptr = const [0]
  %14: i1 = icmp %2, %13 [ne]
  %15: i8 = load %0, %4 [T5]
  %16: !state, %17: i32 = call %0, %2 [@101, 0, 0, 0]
  ret %16, %17
}
)");
}

void test_control() {
  // Block arguments carry loop state; `consteval_br` takes its runtime edge and the consteval
  // block is dropped; `is_const_eval` is false.
  golden("loop", R"(
func @7 {
^0(%s: !state, %n: T1):
  %z: T1 = const [#0]
  consteval_br ^9, ^1(%z, %z)
^9:
  unreachable
^1(%i: T1, %acc: T1):
  %c: T2 = icmp %i, %n [sle]
  cond_br %c ^2, ^3(%acc)
^2:
  %acc2: T1 = add nsw %acc, %i
  %one: T1 = const [#1]
  %i2: T1 = add nsw %i, %one
  %k: T2 = is_const_eval
  br ^1(%i2, %acc2)
^3(%r: T1):
  ret %s, %r
}
)",
         R"(func @7 {
^0(%0: !state, %1: i32):
  %2: i32 = const [0]
  br ^1(%2, %2)
^1(%3: i32, %4: i32):
  %5: i1 = icmp %3, %1 [sle]
  cond_br %5 ^3, ^2(%4)
^2(%6: i32):
  ret %0, %6
^3:
  %7: i1 = const [0]
  %8: i32 = const [1]
  %9: i32 = add nsw %3, %8
  %10: i32 = add nsw %4, %3
  br ^1(%9, %10)
}
)");
}

enum class InvokeGraph { valid, extra_landing_edge, normal_parameter_on_unwind, normal_computation_on_unwind };

l2::Function invoke_graph(InvokeGraph variant) {
  using enum l2::Type;
  using l2::Op;
  using Edge = l2::Builder::SuccArgs;

  l2::Builder b;
  constexpr ir::BlockId call_block{1}, normal_block{2}, landing_block{3}, handler_block{4}, ordinary_block{5};
  const l2::Type inputs[] = {state, i32, i1, ptr, i64};
  const l2::Type normal_types[] = {state, i32};
  const l2::Type landing_types[] = {state, ptr, i64};
  const l2::Type handler_types[] = {state};

  auto entry = b.begin_block(inputs);
  const ir::ValueId condition[] = {b.param(entry, 2)};
  const Edge branches[] = {{call_block, {b.param(entry, 0), b.param(entry, 1)}},
                           {ordinary_block, {b.param(entry, 0), b.param(entry, 3), b.param(entry, 4)}}};
  b.emit(Op::cond_br, {}, condition, {}, 0, branches);

  auto call = b.begin_block(normal_types);
  const ir::ValueId operands[] = {b.param(call, 0), b.param(call, 1)};
  const std::uint64_t imms[] = {7, 1, 0, 0};
  const Edge exits[] = {{normal_block, {}}, {landing_block, {}}};
  b.emit(Op::invoke, {}, operands, imms, 0, exits);

  auto normal = b.begin_block(normal_types);
  auto result = b.param(normal, 1);
  auto zero = b.value(Op::const_, i32, {}, {0});
  auto computed = b.value(Op::add, i32, {result, zero});
  const ir::ValueId succeeded[] = {b.param(normal, 0), computed};
  b.emit(Op::ret, {}, succeeded);

  auto landing = b.begin_block(landing_types);
  const Edge handle[] = {{handler_block, {b.param(landing, 0)}}};
  b.emit(Op::br, {}, {}, {}, 0, handle);

  auto handler = b.begin_block(handler_types);
  // Both normal definitions precede this block in the builder, but the unwind path bypasses them.
  auto recovered = b.value(Op::const_, i32, {}, {47});
  if (variant == InvokeGraph::normal_parameter_on_unwind) recovered = result;
  else if (variant == InvokeGraph::normal_computation_on_unwind) recovered = computed;
  const ir::ValueId handled[] = {b.param(handler, 0), recovered};
  b.emit(Op::ret, {}, handled);

  auto ordinary = b.begin_block(landing_types);
  if (variant == InvokeGraph::extra_landing_edge) {
    const Edge extra[] = {{landing_block, {b.param(ordinary, 0), b.param(ordinary, 1), b.param(ordinary, 2)}}};
    b.emit(Op::br, {}, {}, {}, 0, extra);
  } else {
    const ir::ValueId bypassed[] = {b.param(ordinary, 0), b.value(Op::const_, i32, {}, {59})};
    b.emit(Op::ret, {}, bypassed);
  }
  return b.finish({i32});
}

void test_invoke_verification() {
  auto valid = l2::verify(invoke_graph(InvokeGraph::valid));
  check(valid.has_value(), valid ? "verify invoke with exclusive normal and unwind entries" : valid.error());
  check(!l2::verify(invoke_graph(InvokeGraph::extra_landing_edge)),
        "reject a reachable ordinary edge with correctly typed arguments into the landing block");
  check(!l2::verify(invoke_graph(InvokeGraph::normal_parameter_on_unwind)),
        "reject using the normal block parameter on the unwind path");
  check(!l2::verify(invoke_graph(InvokeGraph::normal_computation_on_unwind)),
        "reject using a value computed in the normal block on the unwind path");
}

enum class UnwindGraph { valid, no_call, shared_landing, result_on_unwind, landing_arguments };

// Block 0 calls @7 and ends in `unwind_br` to a normal return and a landing pad that resumes.
l2::Function unwind_graph(UnwindGraph variant) {
  using enum l2::Type;
  using l2::Op;
  using Edge = l2::Builder::SuccArgs;

  l2::Builder b;
  constexpr ir::BlockId normal_block{1}, landing_block{2};
  const l2::Type inputs[] = {state, i32};
  const l2::Type landing_types[] = {state, ptr, i64};

  auto entry = b.begin_block(inputs);
  const ir::ValueId arguments[] = {b.param(entry, 0), b.param(entry, 1)};
  const std::uint64_t imms[] = {7, 0, 0, 0};
  const l2::Type results[] = {state, i32};
  ir::ValueId state_after = b.param(entry, 0), result = b.param(entry, 1);
  if (variant != UnwindGraph::no_call) {
    const auto call = b.emit(Op::call, results, arguments, imms);
    state_after = b.peek().result(call);
    result = b.peek().result(call, 1);
  }
  const auto doubled = b.value(Op::add, i32, {result, result});
  std::vector<ir::ValueId> landing_args;
  if (variant == UnwindGraph::landing_arguments) landing_args = {state_after, b.value(Op::const_, ptr, {}, {0}),
                                                                 b.value(Op::const_, i64, {}, {0})};
  const Edge exits[] = {{normal_block, {state_after, doubled}}, {landing_block, landing_args}};
  const std::uint64_t chain[] = {0};  // no handler chain: a cleanup
  b.emit(Op::unwind_br, {}, {}, chain, 0, exits);

  const l2::Type normal_types[] = {state, i32};
  auto normal = b.begin_block(normal_types);
  const ir::ValueId returned[] = {b.param(normal, 0), b.param(normal, 1)};
  b.emit(Op::ret, {}, returned);

  auto landing = b.begin_block(landing_types);
  const ir::ValueId header[] = {b.param(landing, 0), b.param(landing, 1)};
  const std::uint64_t resume[] = {9, 0, 0, 0};
  const l2::Type resumed[] = {state};
  b.emit(Op::call, resumed, header, resume);
  if (variant == UnwindGraph::result_on_unwind) {
    const ir::ValueId leaked[] = {b.param(landing, 0), doubled};
    b.emit(Op::ret, {}, leaked);
  } else if (variant == UnwindGraph::shared_landing) {
    const Edge again[] = {{landing_block, {b.param(landing, 0), b.param(landing, 1), b.param(landing, 2)}}};
    b.emit(Op::br, {}, {}, {}, 0, again);
  } else {
    b.emit(Op::unreachable, {}, {}, {}, 0, {});
  }
  return b.finish({i32});
}

void test_unwind_br_verification() {
  auto valid = l2::verify(unwind_graph(UnwindGraph::valid));
  check(valid.has_value(), valid ? "verify a call that unwinds to its own landing pad" : valid.error());
  check(!l2::verify(unwind_graph(UnwindGraph::no_call)), "reject unwind_br in a block without a call");
  check(!l2::verify(unwind_graph(UnwindGraph::shared_landing)), "reject a landing pad with a second predecessor");
  check(!l2::verify(unwind_graph(UnwindGraph::result_on_unwind)),
        "reject a value computed after the call on the unwind path");
  check(!l2::verify(unwind_graph(UnwindGraph::landing_arguments)), "reject explicit arguments to a landing pad");
}

void test_errors() {
  fails("dynamic", "func @1 {\n^0(%s: !state):\n  %s1: !state, %p: T7 = alloc %s [T1, dynamic, zero]\n  ret %s1\n}",
        "dynamic storage is not in the α subset");
  fails("aggregate load", "func @1 {\n^0(%s: !state, %p: T12):\n  %x: T11 = load %s, %p [T11, /]\n  ret %s\n}",
        "not a scalar type");
  fails("switch", "func @1 {\n^0(%s: !state, %v: T1):\n  switch %v [(#1)] ^1, ^1\n^1:\n  ret %s\n}",
        "`switch` is not in the α subset");
  // #2050: exception storage needs the unit's throw runtime and a class layout it can hold.
  fails("exception storage", "func @1 {\n^0(%s: !state):\n  %s1: !state, %p: T7 = exc.alloc %s [T1]\n"
        "  %s2: !state = exc.free %s1, %p\n  ret %s2\n}", "this class exception object is not supported yet");
  fails("in-place throw", "func @1 {\n^0(%s: !state, %p: T7):\n  throw in_place %s, %p [T1]\n}",
        "`throw` is not in the α subset");
}

// #1172: `lower` writes `i128` for every target, and `legalize` expands what the target lacks.
constexpr ir::EntityId first_runtime{900};

std::optional<l2::Function> lower_one(std::string_view text) {
  auto fs = ir::parse(text);
  if (!fs) return std::nullopt;
  auto l = ir::lower((*fs)[0].body, (*fs)[0].name, ycxx::unit::TestLayout{});
  if (!l) return std::nullopt;
  return std::move(*l);
}
std::string legalized(std::string_view text, const ir::Int128Support& target) {
  auto l = lower_one(text);
  if (!l) return "does not lower";
  auto out = ir::legalize(std::move(*l), target, [](ir::Runtime r) {
    return ir::EntityId(ir::raw(first_runtime) + std::uint32_t(std::to_underlying(r)));
  });
  if (!out) return out.error().message;
  if (auto v = l2::verify(*out); !v) return "L2: " + v.error();
  return l2::print(ir::EntityId(1), *out);
}
void golden_legal(std::string_view what, std::string_view l1, const ir::Int128Support& target, std::string_view want) {
  const std::string got = legalized(l1, target);
  check(got == want, std::format("{}: legalizes to\n{}\nwant\n{}", what, got, want));
}

void test_int128() {
  constexpr std::string_view add = R"(
func @1 {
^0(%s: !state, %p: T23, %q: T23):
  %a: T22 = load %s, %p [T22, /]
  %b: T22 = load %s, %q [T22, /]
  %c: T22 = add nsw %a, %b
  %d: T22 = sdiv %c, %b
  %s1: !state = store %s, %p, %d [T22, /]
  ret %s1
}
)";
  // `lower` is the same for every target.
  golden("i128", add, R"(func @1 {
^0(%0: !state, %1: ptr, %2: ptr):
  %3: i128 = load %0, %1 [T22]
  %4: i128 = load %0, %2 [T22]
  %5: i128 = add nsw %3, %4
  %6: i128 = sdiv %5, %4
  %7: !state = store %0, %1, %6 [T22]
  ret %7
}
)");
  // A target with 64-bit registers: halves, a carry, and the runtime's division in the state chain.
  golden_legal("i128, 64-bit target", add, ir::Int128Support{}, R"(func @1 {
^0(%0: !state, %1: ptr, %2: ptr):
  %3: i64 = load %0, %1 [T22]
  %4: i64 = const [8]
  %5: ptr = ptradd %1, %4
  %6: i64 = load %0, %5 [T22]
  %7: i64 = load %0, %2 [T22]
  %8: i64 = const [8]
  %9: ptr = ptradd %2, %8
  %10: i64 = load %0, %9 [T22]
  %11: i64 = add %3, %7
  %12: i1 = icmp %11, %3 [ult]
  %13: i64 = zext %12
  %14: i64 = add %6, %10
  %15: i64 = add %14, %13
  %16: !state, %17: i64, %18: i64 = call %0, %11, %15, %7, %10 [@900, 0, 0, 0]
  %19: !state = store %16, %1, %17 [T22]
  %20: i64 = const [8]
  %21: ptr = ptradd %1, %20
  %22: !state = store %19, %21, %18 [T22]
  ret %22
}
)");
  // A target with 128-bit registers, addition and memory access, but no division: what it has is
  // untouched, and the division takes its operands apart and joins its result.
  ir::Int128Support native{.values = true};
  for (l2::Op op : {l2::Op::add, l2::Op::load, l2::Op::store}) native.ops.set(std::to_underlying(op));
  golden_legal("i128, native", add, native, R"(func @1 {
^0(%0: !state, %1: ptr, %2: ptr):
  %3: i128 = load %0, %1 [T22]
  %4: i128 = load %0, %2 [T22]
  %5: i128 = add nsw %3, %4
  %6: i64 = trunc %5
  %7: i64 = high %5
  %8: i64 = trunc %4
  %9: i64 = high %4
  %10: !state, %11: i64, %12: i64 = call %0, %6, %7, %8, %9 [@900, 0, 0, 0]
  %13: i128 = pair %11, %12
  %14: !state = store %10, %1, %13 [T22]
  ret %14
}
)");
  // With everything native, nothing changes.
  ir::Int128Support all{.values = true};
  all.ops.set();
  if (auto l = lower_one(add))
    check(legalized(add, all) == l2::print(ir::EntityId(1), *l), "i128, all native: legalizes to itself");

  // Block arguments: two each without 128-bit registers, whole with them.
  constexpr std::string_view join = R"(
func @1 {
^0(%s: !state, %p: T23, %c: T2):
  %a: T22 = load %s, %p [T22, /]
  cond_br %c ^1(%s, %a), ^2(%s)
^1(%s1: !state, %x: T22):
  %s2: !state = store %s1, %p, %x [T22, /]
  ret %s2
^2(%s3: !state):
  %k: T22 = const [#2130706944]
  br ^1(%s3, %k)
}
)";
  check(legalized(join, ir::Int128Support{}).contains("(%") && !legalized(join, ir::Int128Support{}).contains("i128"),
        "i128 block argument: no i128 is left for a 64-bit target");
  check(legalized(join, ir::Int128Support{}).contains("const [1]"), "a constant's high half is kept");
  check(legalized(join, native).contains("i128)"), "i128 block argument: whole for a 128-bit target");

  // A 128-bit parameter, argument and result pass in two words (both psABIs), whatever the
  // arithmetic the target has.
  golden("i128 call", R"(
func @1 {
^0(%s: !state, %a: T22, %n: T3):
  %s1: !state, %r: T22 = call %s, %n, %a [@1, 0, 0, 0]
  ret %s1, %r
}
)",
         R"(func @1 {
^0(%0: !state, %1: i64, %2: i64, %3: i64):
  %4: i128 = pair %1, %2
  %5: i64 = trunc %4
  %6: i64 = high %4
  %7: !state, %8: i64, %9: i64 = call %0, %3, %5, %6 [@1, 1, 0, 0]
  %10: i128 = pair %8, %9
  %11: i64 = trunc %10
  %12: i64 = high %10
  ret %7, %11, %12
}
)");
}

// #4654. A zero type handle is a real type, even in a function that
// also spills an incoming argument as physical bytes.
void test_zero_type_alias() {
  check(!l2::alias_type(0), "physical byte access has no type");
  for (auto type : {ir::QualType{0}, ir::QualType{248}, ir::QualType{0xffffffffu}})
    check(l2::alias_type(l2::typed_alias(type)) == type, "the entire type handle survives alias encoding");

  struct Layout : ycxx::unit::TestLayout {
    bool record;
    ir::TypeLayout type(ir::QualType t) const {
      if (ir::raw(t) == 7) return {ir::TypeKind::pointer, 8, 8, false, ir::QualType{0}};
      if (ir::raw(t) != 0) return TestLayout::type(t);
      if (!record) return TestLayout::type(ir::QualType{1});
      ir::TypeLayout layout{ir::TypeKind::record, 8, 8, false, {}};
      layout.data = 8;
      layout.trivial_calls = true;
      return layout;
    }
  };
  auto functions = ir::parse(R"(
func @1 {
^0(%s: !state, %src: T7, %dst: T7):
  %v: T0 = load %s, %src [T0, /]
  %out: !state = store %s, %dst, %v [T0, /]
  ret %out
}
func @2 {
^0(%s: !state, %src: T7, %dst: T7):
  %out: !state = copy %s, %dst, %src [T0]
  ret %out
}
)");
  check(functions && functions->size() == 2, "parse the scalar and record uses of T0");
  if (!functions || functions->size() != 2) return;
  functions->back().body.byval_params = 1;
  for (const auto& f : *functions) {
    const bool record = f.body.byval_params != 0;
    check(ir::verify(f.body).has_value(), "T0 memory operations verify before lowering");
    const auto lowered = ir::lower(f.body, f.name, Layout{{}, record});
    check(lowered.has_value(), lowered ? "ok" : lowered.error().message);
    if (!lowered) continue;
    const auto verified = l2::verify(*lowered);
    check(verified.has_value(), verified ? "ok" : verified.error());
    if (!verified) continue;
    const auto dst = lowered->params_of(ir::BlockId{0}).back();
    bool read = false, written = false, spilled = false;
    for (std::uint32_t i = 0; i < lowered->nodes.size(); ++i) {
      const ir::NodeId id{i};
      const auto op = lowered->node(id).op;
      if (op != l2::Op::load && op != l2::Op::store) continue;
      const auto alias = lowered->imms_of(id).front();
      if (op == l2::Op::store && lowered->operands_of(id)[1] != dst) {
        check(alias == 0, "the argument register spill is a physical access");
        spilled = true;
      } else {
        check(l2::alias_type(alias) == ir::QualType{0}, "typed loads and stores keep T0");
        read |= op == l2::Op::load;
        written |= op == l2::Op::store;
      }
    }
    const auto text = l2::print(f.name, *lowered);
    check(read && written && spilled == record && text.contains("[T0]") && text.contains("[byte]") == record, text);
  }
}

void test_bulk_memory() {
  struct BulkLayout {
    std::uint8_t ptr_bytes = 8;
    ir::TypeLayout type(ir::QualType t) const {
      switch (ir::raw(t)) {
        case 1: return {ir::TypeKind::integer, 4, 4, true};
        case 2: return {ir::TypeKind::boolean, 1, 1, false};
        case 3: return {ir::TypeKind::pointer, ptr_bytes, ptr_bytes, false, ir::QualType(4)};
        case 4: {  // 20,000-byte 1-byte-aligned record/array
          ir::TypeLayout l{ir::TypeKind::record, 20000, 1, false};
          l.data = 20000;
          return l;
        }
        case 5: {  // 10,503-byte 4-byte-aligned record with 3-byte tail
          ir::TypeLayout l{ir::TypeKind::record, 10503, 4, false};
          l.data = 10503;
          return l;
        }
        default: return {ir::TypeKind::integer, 1, 1, false};
      }
    }
    ir::SubObject step(ir::QualType, ir::PathStep) const { return {}; }
    ir::ConstValue constant(ir::ConstId) const { return 0; }
  };

  constexpr std::string_view src = R"(
func @1 {
^0(%s: !state, %dst: T3, %src: T3, %c: T2):
  %s1: !state, %buf: T3 = alloc %s [T4, automatic, zero]
  %s2: !state = copy %s1, %dst, %src [T5]
  cond_br %c ^1(%s2), ^2(%s2)
^1(%sa: !state):
  %s3: !state = copy %sa, %buf, %src [T4]
  ret %s3
^2(%sb: !state):
  ret %sb
}
)";
  auto fs = ir::parse(src);
  check(fs.has_value(), "bulk L1 parses");
  if (!fs) return;
  const auto& f = fs->front();
  check(ir::verify(f.body).has_value(), "bulk L1 verifies");

  // WebAssembly (wasm32 & wasm64): emits wasm_memory_fill / wasm_memory_copy with bounded nodes.
  for (std::uint8_t pb : {std::uint8_t{4}, std::uint8_t{8}}) {
    ir::LowerConfig cfg{};
    cfg.pointer_bytes = pb;
    cfg.wasm_abi = true;
    auto lowered = ir::lower(f.body, f.name, BulkLayout{pb}, cfg);
    check(lowered.has_value(), lowered ? "ok" : lowered.error().message);
    if (!lowered) continue;
    auto verified = l2::verify(*lowered);
    check(verified.has_value(), verified ? "ok" : verified.error());
    check(lowered->nodes.size() < 32u,
          std::format("wasm{} bulk lowering stays compact ({} nodes)", pb * 8, lowered->nodes.size()));
    check(std::ranges::contains(lowered->nodes, l2::Op::wasm_memory_fill, &l2::Node::op),
          "wasm bulk zero emits wasm_memory_fill");
    check(std::ranges::contains(lowered->nodes, l2::Op::wasm_memory_copy, &l2::Node::op),
          "wasm bulk copy emits wasm_memory_copy");
  }

  // Native 64-bit: emits compact counted L2 loops (no external libc calls) and patches block targets.
  {
    ir::LowerConfig cfg{};
    cfg.pointer_bytes = 8;
    cfg.wasm_abi = false;
    auto lowered = ir::lower(f.body, f.name, BulkLayout{8}, cfg);
    check(lowered.has_value(), lowered ? "ok" : lowered.error().message);
    if (lowered) {
      auto verified = l2::verify(*lowered);
      check(verified.has_value(), verified ? "ok" : verified.error());
      check(lowered->nodes.size() < 80u,
            std::format("native bulk lowering stays compact ({} nodes)", lowered->nodes.size()));
      check(!std::ranges::contains(lowered->nodes, l2::Op::call, &l2::Node::op),
            "native bulk lowering emits zero external calls");
      check(!std::ranges::contains(lowered->nodes, l2::Op::wasm_memory_fill, &l2::Node::op),
            "native bulk lowering does not emit wasm_memory_fill");
      check(!std::ranges::contains(lowered->nodes, l2::Op::wasm_memory_copy, &l2::Node::op),
            "native bulk lowering does not emit wasm_memory_copy");
    }
  }
}

// AAPCS64 §§6.8–6.9 round up the register allocation. The caller's source object
// can still end partway through the last word (#4629).
void test_aarch64_record_loads() {
  struct RecordLayout : ycxx::unit::TestLayout {
    std::uint32_t bytes;
    ir::TypeLayout type(ir::QualType t) const {
      if (ir::raw(t) != 11) return TestLayout::type(t);
      ir::TypeLayout layout{ir::TypeKind::record, bytes, bytes % 4 == 0 ? 4u : 1u, false, {}};
      layout.trivial_calls = true;
      return layout;
    }
  };
  auto fs = ir::parse(R"(
func @54 {
^0(%s: !state, %p: T12):
  %c: !state = call %s, %p [@55, 0, 1, 0]
  ret %c
}
func @56 {
^0(%s: !state, %p: T12):
  %c: !state = call %s, %p [@57, 0, 0, 0]
  ret %c
}
)");
  check(fs && fs->size() == 2, "AArch64 record argument and result parse");
  if (!fs || fs->size() != 2) return;
  // @57 initializes the result object through its address before @56 returns it.
  fs->back().body.result_param = 1;

  using enum l2::Type;
  using Read = std::pair<std::uint64_t, l2::Type>;
  const std::map<std::uint32_t, std::vector<Read>> cases{
      {3, {{0, i16}, {2, i8}}},
      {4, {{0, i32}}},
      {7, {{0, i32}, {4, i16}, {6, i8}}},
      {8, {{0, i64}}},
      {11, {{0, i64}, {8, i16}, {10, i8}}},
      {12, {{0, i64}, {8, i32}}},
      {16, {{0, i64}, {8, i64}}},
  };
  for (const auto& f : *fs) {
    const bool result = f.body.result_param == 1;
    check(ir::verify(f.body).has_value(), "AArch64 record L1 verifies");
    for (bool linux_abi : {false, true}) {
      ir::LowerConfig cfg{};
      cfg.aapcs64_even_registers = linux_abi;
      cfg.eight_byte_stack_slots = linux_abi;
      for (const auto& [bytes, expected] : cases) {
        const auto label = std::format("arm64 {} {}-byte {}", linux_abi ? "Linux" : "Darwin", bytes,
                                       result ? "result" : "argument");
        auto lowered = ir::lower(f.body, f.name, RecordLayout{{}, bytes}, cfg);
        check(lowered.has_value(), lowered ? label : label + ": " + lowered.error().message);
        if (!lowered) continue;
        const auto& fn = *lowered;
        auto verified = l2::verify(fn);
        check(verified.has_value(), verified ? label : label + ": " + verified.error());
        if (!verified) continue;

        // Follow constant pointer additions from the argument or the local result slot.
        // Count every load, including any whose value is discarded during packing.
        std::map<ir::ValueId, std::uint64_t> offsets, constants;
        if (!result) offsets[fn.params_of(ir::BlockId(0))[1]] = 0;
        std::vector<Read> reads;
        for (std::uint32_t i = 0; i < fn.nodes.size(); ++i) {
          const ir::NodeId id{i};
          const auto op = fn.node(id).op;
          const auto args = fn.operands_of(id);
          if (op == l2::Op::const_) constants[fn.result(id, 0)] = fn.imms_of(id)[0];
          if (result && op == l2::Op::alloca) offsets[fn.result(id, 0)] = 0;
          if (op == l2::Op::ptradd && offsets.contains(args[0]) && constants.contains(args[1]))
            offsets[fn.result(id, 0)] = offsets.at(args[0]) + constants.at(args[1]);
          if (op == l2::Op::load) {
            check(offsets.contains(args[1]), label + ": load from known record address");
            if (offsets.contains(args[1])) reads.emplace_back(offsets.at(args[1]), fn.type(fn.result(id, 0)));
          }
        }
        std::ranges::sort(reads);
        check(reads == expected, label + ": exact load offsets and widths\n" + l2::print(f.name, fn));
      }
    }
  }
}

// AAPCS64 §6.8. The 32 source arguments can fill the entire L2 sign mask (#4637).
void test_aarch64_argument_words() {
  struct Layout : ycxx::unit::TestLayout {
    std::uint8_t floats;
    ir::TypeLayout type(ir::QualType t) const {
      if (ir::raw(t) != 11 || !floats) return TestLayout::type(t);
      ir::TypeLayout record{ir::TypeKind::record, 4u * floats, 4, false, {}};
      record.hfa = floats;
      record.hfa_bytes = 4;
      return record;
    }
  };
  for (bool indirect : {false, true}) {
    auto run = [&](std::string args, std::uint32_t byval, std::uint8_t floats, unsigned words, std::uint64_t sext) {
      const auto label = std::format("arm64 {} with {} words", indirect ? "call_ind" : "call", words);
      auto fs = ir::parse(std::format(R"(
func @58 {{
^0(%s: !state, %p: T12, %u: T4, %h: T13, %w: T22, %fp: T18):
  %c: !state = {}{} [{}0, {}, 0]
  ret %c
}}
)", indirect ? "call_ind %s, %fp" : "call %s", args, indirect ? "" : "@59, ", byval));
      check(fs && fs->size() == 1, label + ": parses");
      if (!fs || fs->size() != 1) return;
      const auto& f = fs->front();
      check(ir::verify(f.body).has_value(), label + ": L1 verifies");
      auto fn = ir::lower(f.body, f.name, Layout{{}, floats});
      if (words > 64) {
        check(!fn && fn.error().message.contains("more than 64"), label + ": rejects overflow");
        return;
      }
      check(fn.has_value(), fn ? label : label + ": " + fn.error().message);
      if (!fn) return;
      check(l2::verify(*fn).has_value(), label + ": L2 verifies");
      for (std::uint32_t i = 0; i < fn->nodes.size(); ++i) {
        const ir::NodeId id{i};
        if (fn->node(id).op != (indirect ? l2::Op::call_ind : l2::Op::call)) continue;
        check(fn->operands_of(id).size() == words + (indirect ? 2 : 1), label + ": argument count");
        check(fn->imms_of(id)[indirect ? 0 : 1] == sext, label + ": sign mask");
        return;
      }
      check(false, label + ": missing call");
    };
    std::string scalars, records, wide;
    for (int i = 0; i < 30; ++i) {
      scalars += ", %u";
      records += ", %p";
      wide += ", %w";
    }
    run(", %p" + scalars + ", %h", 1, 0, 33, std::uint64_t{1} << 32);
    run(records + ", %p, %p", 0xffffffffu, 0, 64, 0);
    // Thirty two-word integers and an HFA put the signed short at index 63 or 64.
    run(wide + ", %p, %h", 1u << 30, 3, 64, std::uint64_t{1} << 63);
    run(wide + ", %p, %h", 1u << 30, 4, 65, 0);
  }
}

void test_wasm_sext_over32() {
  // 16 __int128 args (T22, expanded to 32 i64 L2 params) + signed char (T5, at L2 index 32)
  // + short (T13, at L2 index 33), tested for both direct call and indirect call_ind on wasm32/wasm64.
  constexpr std::string_view l1_text = R"(
func @50 {
^0(%s: !state, %w: T22, %c: T5, %h: T13, %fp: T18):
  %s1: !state, %r1: T1 = call %s, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %c, %h [@51, 0, 0, 0]
  %s2: !state, %r2: T1 = call_ind %s1, %fp, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %w, %c, %h [0, 0, 0]
  %sum: T1 = add %r1, %r2
  ret %s2, %sum
}
)";
  auto fs = ir::parse(l1_text);
  check(fs.has_value(), "wasm sext>=32 L1 parses");
  if (!fs) return;
  const auto& f = (*fs)[0];
  check(ir::verify(f.body).has_value(), "wasm sext>=32 L1 verifies");

  for (std::uint8_t pb : {std::uint8_t{4}, std::uint8_t{8}}) {
    ir::LowerConfig cfg{};
    cfg.pointer_bytes = pb;
    cfg.wasm_abi = true;
    auto lowered = ir::lower(f.body, f.name, ycxx::unit::TestLayout{}, cfg);
    check(lowered.has_value(), lowered ? "ok" : lowered.error().message);
    if (!lowered) continue;
    check(l2::verify(*lowered).has_value(), "wasm sext>=32 L2 verifies");

    constexpr std::uint64_t expected_mask = (std::uint64_t{1} << 32) | (std::uint64_t{1} << 33);
    bool saw_call = false;
    bool saw_call_ind = false;
    for (std::size_t ni = 0; ni < lowered->nodes.size(); ++ni) {
      const ir::NodeId nid = static_cast<ir::NodeId>(ni);
      const auto& nd = lowered->nodes[ni];
      if (nd.op == l2::Op::call) {
        saw_call = true;
        check(lowered->imms_of(nid)[1] == expected_mask,
              std::format("wasm{} direct call sets sext bits 32 & 33 (got {:#x})", pb * 8, lowered->imms_of(nid)[1]));
      } else if (nd.op == l2::Op::call_ind) {
        saw_call_ind = true;
        check(lowered->imms_of(nid)[0] == expected_mask,
              std::format("wasm{} indirect call_ind sets sext bits 32 & 33 (got {:#x})", pb * 8, lowered->imms_of(nid)[0]));
      }
    }
    check(saw_call && saw_call_ind, "wasm sext>=32 lowered both call and call_ind");
  }

  // [BUG-T5-A2] Wasm ABI rejects layout_uncertain records cleanly instead of silently emitting a
  // mismatched ABI, while unwrapping under-aligned (align=1) wasm_singleton records directly.
  struct WasmPackedLayout {
    std::uint8_t pb = 4;
    bool uncertain = false;
    ir::TypeLayout type(ir::QualType t) const {
      using enum ir::TypeKind;
      switch (ir::raw(t)) {
        case 1: return {integer, 4, 4, true, {}};
        case 30: {
          ir::TypeLayout l{record, 8, 1, false, {}};
          l.trivial_calls = true;
          l.layout_uncertain = uncertain;
          l.wasm_singleton = uncertain ? l2::Type::state : l2::Type::i64;
          return l;
        }
        case 31: return {pointer, pb, pb, false, ir::QualType(30)};
        default: return {};
      }
    }
    ir::SubObject step(ir::QualType, ir::PathStep) const { return {}; }
    ir::ConstValue constant(ir::ConstId c) const { return std::int32_t(ir::raw(c)); }
  };
  constexpr std::string_view rec_l1 = R"(
func @52 {
^0(%s: !state, %p: T31):
  %s1: !state = call %s, %p [@53, 0, 1, 0]
  ret %s1
}
)";
  auto rfs = ir::parse(rec_l1);
  check(rfs.has_value(), "wasm packed L1 parses");
  if (rfs) {
    for (std::uint8_t pb : {std::uint8_t{4}, std::uint8_t{8}}) {
      ir::LowerConfig cfg{};
      cfg.pointer_bytes = pb;
      cfg.wasm_abi = true;
      auto bad = ir::lower((*rfs)[0].body, (*rfs)[0].name, WasmPackedLayout{pb, true}, cfg);
      check(!bad && bad.error().message.contains("unsupported aggregate parameter layout"),
            "wasm rejects layout_uncertain record parameter cleanly");
      auto ok = ir::lower((*rfs)[0].body, (*rfs)[0].name, WasmPackedLayout{pb, false}, cfg);
      check(ok.has_value() && l2::verify(*ok).has_value(),
            "wasm lowers under-aligned (align=1) singleton record directly as i64");
    }
  }
}

// `tail_call_ind` (#318, coroutine symmetric transfer) ends a function that returns nothing, and
// calls a pointer with one pointer argument.
void test_tail_call_verification() {
  const l2::Function chain = ycxx::unit::tail_chain();
  auto valid = l2::verify(chain);
  check(valid.has_value(), valid ? "verify a tail call" : valid.error());
  const std::string text = l2::print(ir::EntityId(1), chain);
  check(text.contains("tail_call_ind "), "print a tail call:\n" + text);

  auto variant = [](l2::Type argument, std::vector<l2::Type> results) {
    using enum l2::Type;
    l2::Builder b;
    const l2::Type inputs[] = {state, ptr, argument};
    auto entry = b.begin_block(inputs);
    const ir::ValueId jump[] = {b.param(entry, 0), b.param(entry, 1), b.param(entry, 2)};
    b.emit(l2::Op::tail_call_ind, {}, jump);
    return l2::verify(b.finish(std::move(results)));
  };
  auto mistyped = variant(l2::Type::i64, {});
  check(!mistyped && mistyped.error().contains("both ptr"), "reject a tail call with an integer argument");
  auto returning = variant(l2::Type::ptr, {l2::Type::i32});
  check(!returning && returning.error().contains("returns nothing"), "reject a tail call in a function with a result");
}


// A coroutine's one L1 body splits into its ramp and its resume and destroy functions, @90 and
// @91 here (#318, docs/design/coroutines.md): the frame's header, its promise at 16, the suspend
// index after it, the values that live across a suspension in slots, and a dispatch on the index.
std::expected<std::string, std::string> lower_coroutine_text(std::string_view text) {
  auto fs = ir::parse(text);
  if (!fs) return std::unexpected(std::format("line {}: {}", fs.error().line, fs.error().message));
  const auto& f = fs->front();
  if (auto v = ir::verify(f.body); !v) return std::unexpected("L1: " + v.error());
  if (!ir::is_coroutine(f.body)) return std::unexpected("not a coroutine");
  auto l = ir::lower_coroutine(f.body, f.name, {ir::EntityId(90), ir::EntityId(91)}, ycxx::unit::TestLayout{});
  if (!l) return std::unexpected(std::format("node {}: {}", ir::raw(l.error().node), l.error().message));
  std::string out;
  for (auto [name, piece] : {std::pair{f.name, &l->ramp}, std::pair{ir::EntityId(90), &l->resume},
                             std::pair{ir::EntityId(91), &l->destroy}}) {
    if (auto v = l2::verify(*piece); !v) return std::unexpected(std::format("L2 @{}: {}", ir::raw(name), v.error()));
    out += l2::print(name, *piece);
  }
  return out;
}

// int counter(int a): the promise (an int) starts at a; each resumption adds one and suspends, and
// the second suspension is the final one. @21 allocates and @22 frees the frame.
constexpr std::string_view counter_l1 = R"(
func @4 {
^0(%s: !state, %a: T1):
  %n: T14 = coro.size
  %s1: !state, %m: T6 = call %s, %n [@21, 0, 0, 0]
  %s2: !state, %p: T7 = alloc %s1 [T1, automatic, indeterminate]
  %s3: !state = coro.begin %s2, %m, %p
  %s4: !state = store %s3, %p, %a [T1, /]
  %one: T1 = const [#1]
  coro.start %s4 ^body, ^ramp
^ramp(%r: !state):
  ret %r
^body(%b: !state):
  %b1: !state = coro.save %b [1, 0]
  coro.suspend %b1 [1] ^resumed, ^destroyed
^resumed(%c: !state):
  %x: T1 = load %c, %p [T1, /]
  %y: T1 = add nsw %x, %one
  %c1: !state = store %c, %p, %y [T1, /]
  %c2: !state = coro.save %c1 [2, 1]
  coro.suspend %c2 [2] ^unreachable, ^destroyed
^unreachable(%u: !state):
  unreachable
^destroyed(%d: !state):
  %f: T6 = coro.frame
  %d1: !state = call %d, %f [@22, 0, 0, 0]
  coro.end %d1
}
)";

void test_coroutines() {
  // The ramp stores %one, which the body uses, before it starts the body. The resume function
  // dispatches on the index: 0 starts the body, 1 resumes after the first suspension, and the
  // final suspend point (2) cannot be resumed. Both destroy targets are the same block.
  auto got = lower_coroutine_text(counter_l1);
  check(got.has_value(), got ? "" : "counter: " + got.error());
  constexpr std::string_view want = R"(func @4 {
^0(%0: !state, %1: i32):
  %2: i32 = const [1]
  %3: i64 = const [32]
  %4: !state, %5: ptr = call %0, %3 [@21, 0, 0, 0]
  %6: i64 = const [16]
  %7: ptr = ptradd %5, %6
  %8: ptr = symbol [@90]
  %9: !state = store %4, %5, %8 [byte]
  %10: ptr = symbol [@91]
  %11: i64 = const [8]
  %12: ptr = ptradd %5, %11
  %13: !state = store %9, %12, %10 [byte]
  %14: i32 = const [0]
  %15: i64 = const [20]
  %16: ptr = ptradd %5, %15
  %17: !state = store %13, %16, %14 [byte]
  %18: !state = store %17, %7, %1 [T1]
  %19: i64 = const [24]
  %20: ptr = ptradd %5, %19
  %21: !state = store %18, %20, %2 [byte]
  %22: !state = call %21, %5 [@90, 0, 0, 0]
  br ^1(%22)
^1(%23: !state):
  ret %23
}
func @90 {
^0(%0: !state, %1: ptr):
  %2: i64 = const [20]
  %3: ptr = ptradd %1, %2
  %4: i32 = load %0, %3 [byte]
  %5: i32 = const [1]
  %6: i1 = icmp %4, %5 [ult]
  cond_br %6 ^2(%0), ^1(%0)
^1(%7: !state):
  %8: i32 = const [2]
  %9: i1 = icmp %4, %8 [ult]
  cond_br %9 ^3(%7), ^4(%7)
^2(%10: !state):
  %11: i32 = const [1]
  %12: i64 = const [20]
  %13: ptr = ptradd %1, %12
  %14: !state = store %10, %13, %11 [byte]
  ret %14
^3(%15: !state):
  %16: i64 = const [16]
  %17: ptr = ptradd %1, %16
  %18: i64 = const [24]
  %19: ptr = ptradd %1, %18
  %20: i32 = load %15, %19 [byte]
  %21: i32 = load %15, %17 [T1]
  %22: i32 = add nsw %21, %20
  %23: !state = store %15, %17, %22 [T1]
  %24: i32 = const [2]
  %25: i64 = const [20]
  %26: ptr = ptradd %1, %25
  %27: !state = store %23, %26, %24 [byte]
  %28: ptr = const [0]
  %29: !state = store %27, %1, %28 [byte]
  ret %29
^4(%30: !state):
  unreachable
}
func @91 {
^0(%0: !state, %1: ptr):
  %2: i64 = const [20]
  %3: ptr = ptradd %1, %2
  %4: i32 = load %0, %3 [byte]
  %5: i32 = const [2]
  %6: i1 = icmp %4, %5 [ult]
  cond_br %6 ^1(%0), ^1(%0)
^1(%7: !state):
  %8: !state = call %7, %1 [@22, 0, 0, 0]
  ret %8
}
)";
  if (got) check(*got == want, std::format("counter: lowers to\n{}\nwant\n{}", *got, want));

  // Each of the save window's rules (D5), and the ramp's, on a variant of the counter.
  auto variant = [](std::string_view from, std::string_view to) {
    std::string text(counter_l1);
    const auto at = text.find(from);
    check(at != std::string::npos, std::format("variant: `{}` is in the counter", from));
    if (at != std::string::npos) text.replace(at, from.size(), to);
    return text;
  };
  auto rejects = [](std::string_view what, const std::string& l1, std::string_view message) {
    auto r = lower_coroutine_text(l1);
    check(!r && r.error().contains(message), std::format("{}: fails with `{}`, got {}", what, message, r ? *r : r.error()));
  };
  // The frame comes from `operator new(std::size_t)`, aligned to 16: a promise aligned to 64
  // would sit misaligned, so it is diagnosed until the frame is realigned (#3911).
  rejects("a promise aligned above the frame's allocation",
          variant("alloc %s1 [T1, automatic, indeterminate]", "alloc %s1 [T25, automatic, indeterminate]"),
          "a coroutine frame object aligned to 64 bytes is not supported yet");
  rejects("a store after coro.save",
          variant("  %c2: !state = coro.save %c1 [2, 1]\n  coro.suspend %c2",
                  "  %c2: !state = coro.save %c1 [2, 1]\n  %c3: !state = store %c2, %p, %y [T1, /]\n  coro.suspend %c3"),
          "the frame is written after `coro.save`");
  rejects("a load after the await_suspend call",
          variant("  %c2: !state = coro.save %c1 [2, 1]\n  coro.suspend %c2",
                  "  %c2: !state = coro.save %c1 [2, 1]\n  %c3: !state, %r1: T1 = call %c2, %y [@23, 0, 0, 0]\n"
                  "  %z: T1 = load %c3, %p [T1, /]\n  coro.suspend %c3"),
          "the frame is read after the `await_suspend` call");
  {
    // A result of the window's state; a pure value the builder may schedule before `coro.save`.
    std::string window = variant("  %b1: !state = coro.save %b [1, 0]\n  coro.suspend %b1",
                                 "  %b1: !state = coro.save %b [1, 0]\n  %b2: !state, %k: T1 = call %b1 [@23, 0, 0, 0]\n"
                                 "  coro.suspend %b2");
    const std::string_view add = "add nsw %x, %one";
    window.replace(window.find(add), add.size(), "add nsw %x, %k");
    rejects("a value of the window used after the suspension", window,
            "a value defined after `coro.save` is used after the suspend point");
  }
  rejects("the ramp after coro.start",
          variant("^ramp(%r: !state):\n  ret %r", "^ramp(%r: !state):\n  %v: T1 = load %r, %p [T1, /]\n  ret %r"),
          "the ramp touches the frame after `coro.start`");
}

}  // namespace

int main() {
  test_shift_preconditions();
  test_scalars();
  test_memory();
  test_control();
  test_invoke_verification();
  test_unwind_br_verification();
  test_tail_call_verification();
  test_coroutines();
  test_errors();
  test_int128();
  test_zero_type_alias();
  test_bulk_memory();
  test_aarch64_record_loads();
  test_aarch64_argument_words();
  test_wasm_sext_over32();
  return ycxx::unit::result("unit.lower");
}
