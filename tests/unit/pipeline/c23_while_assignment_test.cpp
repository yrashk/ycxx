import std;
import ycxx.ast;
import ycxx.ir;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};

void source(pl::Session& session, std::string file, std::string text, bool freestanding = false) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.freestanding = freestanding;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(tu, std::move(file), std::move(text), "while-assignment.o", {}, config);
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& generated = session.get<pl::Tu>({tu});
  if (!generated.object || !generated.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*generated.object, 1), "while-assignment");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

// N3096 §§6.5.16, 6.8.5 and [expr.assign], [stmt.while], [stmt.for]. The assignment
// category differs, but the discarded operation on a plain slot has the same L1.
void equivalent_loop(std::string_view program) {
  pl::Session session;
  const auto lower = [&](pl::TuId id, ycxx::lex::SourceStandard standard, std::string file, std::string linkage) {
    pp::Config config;
    config.target = &ycxx::ast::x86_64_linux;
    config.freestanding = true;
    config.standard = standard;
    session.set_source(id, std::move(file), linkage + std::string(program), "loop.o", {}, config);
    const auto& unit = session.get<pl::TuUnit>(id);
    if (unit.functions.size() != 1) return std::string{};
    const auto& ir = session.get<pl::FunctionIr>({id, unit.functions.front().entity});
    return ir.body && !ir.error ? pl::FunctionIr::show(ir) : std::string{};
  };
  const auto c = lower(tu, ycxx::lex::SourceStandard::c23, "loop.c", "");
  const auto cpp = lower(pl::TuId{1}, ycxx::lex::SourceStandard::cxx26, "loop.cpp", "extern \"C\" ");
  check(!c.empty() && c == cpp, std::format("C and C++ produce equivalent loop L1 for {}", program));
}

// N3096 §§6.6, 6.8.4.2. A case edit can change dispatch or invalidate
// the entire body without changing the function signature.
void resident_cases() {
  constexpr auto file = "/c23-while/cases.c";
  pl::Session warm;
  const auto program = [](std::string_view expression) {
    return std::format("int main(void) {{ int n = 5; switch(n) {{ case {}: return 1; "
                       "case 9: return 2; }} return 0; }}", expression);
  };
  const auto valid = [&](std::string_view expression) {
    const auto text = program(expression);
    source(warm, file, text);
    pl::Session cold;
    source(cold, file, text);
    const auto bytes = image(warm);
    check(bytes && bytes == image(cold), text);
    return bytes;
  };
  const auto initial = valid("sizeof n + 1");
  check(valid("sizeof n + 2") != initial, "editing only the case value changes native dispatch");
  const auto reject = [&](std::string_view expression, std::string_view marker, std::string_view detail) {
    const auto text = program(expression);
    source(warm, file, text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().offset == text.find(marker) && front.messages.front().text.contains(detail) &&
          !image(warm), text);
  };
  reject("3 * 3", "case 9", "duplicate converted C case value");
  reject("2 + n", "n:", "C case requires an integer constant expression");
  reject("1 + (2, 3)", ",", "C case requires an integer constant expression");
  reject("1 || missing", "missing", "C case requires an integer constant expression");
  reject("0 ? 7 : 8 / 0", "8 /", "division by zero");
  reject("1 && (2147483647 + 1)", "2147483647", "integer overflow");
  reject("3U >> 4294967296ULL", "3U", "shift count");
  check(valid("sizeof n + 1") == initial, "repairing the label restores the original executable");
}

// N3096 §6.7.10/11 and [basic.indet]. Switch the same declaration
// between modes, keeping C linkage. Every read follows a first store.
void automatic_storage() {
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-while/automatic.c";
  pl::Session warm;
  const auto check_fill = [&](bool cpp, std::string initializer, ir::Init initial, int stores) {
    pp::Config config;
    config.target = &ycxx::ast::x86_64_linux;
    config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    const auto text = std::format("{}int sample(void) {{ int x{}; x = 7; return x; }}",
                                  cpp ? "extern \"C\" " : "", initializer);
    warm.set_source(tu, file, text, "while-assignment.o", {}, config);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    check(!unit.front_failed && unit.functions.size() == 1, text);
    if (unit.front_failed || unit.functions.size() != 1) return;
    const auto& lowered = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    check(lowered.body && !lowered.error && ir::verify(*lowered.body), text);
    if (!lowered.body) return;
    const auto& graph = *lowered.body;
    const auto alloc = std::ranges::find(graph.nodes, ir::Op::alloc, &ir::Node::op);
    check(alloc != graph.nodes.end() && std::ranges::count(graph.nodes, ir::Op::store, &ir::Node::op) == stores,
          "only a written scalar initializer and the first assignment can issue stores");
    if (alloc == graph.nodes.end()) return;
    const auto words = graph.imms_of(ir::NodeId(alloc - graph.nodes.begin()));
    check(words.size() == 3 && words[2] == std::to_underlying(initial), text);
  };
  check_fill(false, "", ir::Init::indeterminate, 1);
  check_fill(true, "", ir::Init::erroneous, 1);
  check_fill(false, " = 0", ir::Init::indeterminate, 2);
  check_fill(false, " = {}", ir::Init::zero, 1);
  check_fill(false, "", ir::Init::indeterminate, 1);

  // N3096 §§6.2.1 and 6.8.5.3. Each entry creates a new inner slot.
  const std::string nested =
      "typedef int Index; int main(void) { Index sum = {}; "
      "for (Index i, n = 3; n; --n) { i = n; "
      "for (Index j; i; --i) { j = i; sum += j; } } "
      "for (Index j; 0; ) ; return sum; }";
  source(warm, file, nested);
  const auto original = image(warm);
  check(original.has_value(), "lower first stores in nested loops and an unused zero-trip loop slot");
  auto broken = nested;
  broken.insert(broken.find("; i;"), " =");
  source(warm, file, broken);
  const auto& error = warm.get<pl::TuFront>(tu);
  check(error.has_errors() && error.messages.size() == 1 &&
        error.messages.front().offset == broken.find("; i;") &&
        error.messages.front().text == "expected an initializer for this C local" && !image(warm),
        "a missing expression after an equals sign blocks the previous executable");
  source(warm, file, nested);
  pl::Session cold;
  source(cold, file, nested);
  check(original && image(warm) == original && image(cold) == original,
        "removing the dangling equals sign restores the cold native image");
}

void resident(const std::optional<std::filesystem::path>& output) {
  constexpr auto file = "/c23-while/count.c";
  const std::string definition = "int count_down(int count) {\n"
      "  int step = 2;\n"
      "  while (count > 0) count = count - step;\n"
      "  return count + 40;\n"
      "}\n";
  const std::string initial = definition + "int main(void) { return count_down(5); }\n";
  const std::string changed = definition + "int main(void) { return count_down(0); }\n";
  pl::Session warm;
  source(warm, file, initial);
  const auto first = image(warm);
  check(first.has_value(), "the parameter loop compiles and links through the native pipeline");
  source(warm, file, changed);
  const auto updated = image(warm);
  check(first && updated && first != updated, "changing the loop input updates the executable");
  pl::Session cold;
  source(cold, file, changed);
  check(updated && image(cold) == updated, "the zero-trip input yields identical cold and resident executables");

  auto compound = initial;
  compound.replace(compound.find("count = count - step"), std::string_view("count = count - step").size(), "count -= step");
  source(warm, file, compound);
  const auto subtraction = image(warm);
  pl::Session fresh;
  source(fresh, file, compound);
  check(subtraction && image(fresh) == subtraction, "compound subtraction produces identical cold and resident images");
  auto shift = compound;
  shift.replace(shift.find("return count + 40"), std::string_view("return count + 40").size(),
                "return step >>= 1");
  source(warm, file, shift);
  const auto shifted = image(warm);
  pl::Session shift_cold;
  source(shift_cold, file, shift);
  check(shifted && shifted != subtraction && image(shift_cold) == shifted,
        "a shift used as a return value changes the image and agrees with a cold build");
  auto invalid = shift;
  invalid.replace(invalid.find("step >>= 1"), std::string_view("step >>= 1").size(),
                  "(step >>= 1) = 1");
  source(warm, file, invalid);
  const auto& diagnosed = warm.get<pl::TuFront>(tu);
  check(diagnosed.has_errors() && diagnosed.messages.size() == 1 &&
        diagnosed.messages.front().text == "C assignment requires a supported modifiable integer or pointer lvalue" &&
        diagnosed.messages.front().offset == invalid.rfind("= 1") && !image(warm),
        "the result of a C compound assignment cannot designate another store");
  // [expr.assign] gives the same expression an lvalue result. Change only
  // the language, then check that the C diagnosis survives the round trip.
  pp::Config cpp;
  cpp.target = &ycxx::ast::x86_64_linux;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  warm.set_source(tu, file, invalid, "while-assignment.o", {}, cpp);
  check(image(warm).has_value(), "C++ can assign to the result of a compound shift");
  source(warm, file, invalid);
  const auto& again = warm.get<pl::TuFront>(tu);
  check(again.has_errors() && again.messages.size() == 1 &&
        again.messages.front().offset == invalid.rfind("= 1") && !image(warm),
        "switching back to C restores the lvalue diagnostic");
  source(warm, file, shift);
  check(shifted && image(warm) == shifted, "repair restores the shift value image");
  source(warm, file, compound);
  check(subtraction && image(warm) == subtraction, "repair restores the compound subtraction image");
  source(warm, file, initial);
  const auto restored = image(warm);
  check(first && restored == first, "repair restores the original native image");

  if (output && first && updated && restored) {
    check(!pl::write_file(*output / "initial", *first, true), "write the initial executable");
    check(!pl::write_file(*output / "zero-trips", *updated, true), "write the zero-trip executable");
    check(!pl::write_file(*output / "restored", *restored, true), "write the repaired executable");
  }
}

std::string entry_ir(pl::Session& warm, pl::TuId id) {
  const auto& entry = warm.get<pl::TuUnit>(id);
  if (entry.functions.size() != 1) return std::string{};
  const auto& ir = warm.get<pl::FunctionIr>({id, entry.functions.front().entity});
  return ir.body && !ir.error ? pl::FunctionIr::show(ir) : std::string{};
}

// N3096 §§5.1.2.2.3, 6.8.6.4 and [basic.start.main]. The written
// compound stays empty. Shared entry-point lowering supplies the zero.
void hosted_main_fallthrough() {
  constexpr auto file = "/c23-while/main.c";
  const std::string empty = "int main(void) {}\n";
  const std::string implicit = "int main(void) { int count = 2; while (count) count = count - 1; }\n";
  const std::string explicit_return = "int main(void) { int count = 2; while (count) count = count - 1; return 23; }\n";
  pl::Session warm;
  source(warm, file, empty);
  check(image(warm).has_value(), "an empty hosted C main emits a native executable");
  const auto& unit = warm.get<pl::TuUnit>(tu);
  auto& in = warm.interners();
  check(unit.functions.size() == 1 && unit.main == unit.functions.front().entity &&
        in.ast.get<ycxx::ast::Compound>(unit.functions.front().body.tree).stmts.size == 0,
        "hosted fallthrough does not synthesize a C return statement");
  const auto c = entry_ir(warm, tu);
  pp::Config cpp;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  cpp.target = &ycxx::ast::x86_64_linux;
  constexpr pl::TuId peer{1};
  warm.set_source(peer, "/c23-while/main.cpp", "int main() {}\n", "peer.o", {}, cpp);
  check(!c.empty() && c == entry_ir(warm, peer), "empty C and C++ main share the same L1 return path");
  source(warm, file, "int main(void) { return 0; }\n");
  check(!c.empty() && c == entry_ir(warm, tu), "hosted fallthrough lowers like an explicit C return of zero");
  source(warm, file, implicit);
  const auto first = image(warm);
  source(warm, file, explicit_return);
  const auto changed = image(warm);
  check(first && changed && changed != first, "an explicit nonzero return replaces the hosted fallthrough");
  source(warm, file, implicit);
  pl::Session cold;
  source(cold, file, implicit);
  check(first && image(warm) == first && image(cold) == first,
        "restoring hosted fallthrough matches the original and cold executable");

  // N3096 §6.9.1p12 (#4332). A live end also admits ordinary
  // non-void functions. No implicit hosted result is required there.
  source(warm, file, implicit, true);
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
        "a freestanding function named main can reach its closing brace");
  source(warm, file, implicit);
  check(first && image(warm) == first, "restoring hosted mode recovers the original executable");
  source(warm, file, "int helper(void) {}\n");
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
        "an ordinary non-void helper can reach its closing brace");
  for (const auto invalid : {"static int main(void) {}\n", "int main(int count) {}\n", "int main(void) { return; }\n"}) {
    source(warm, file, invalid);
    check(warm.get<pl::TuFront>(tu).has_errors() && !image(warm),
          "hosted main still requires an admitted signature, external linkage and a value on explicit return");
  }
}

// N3096 §§5.1.2.2.1, 5.1.2.2.3 and 6.7.6.3 (#3571, #3580).
// The hosted entry uses the ordinary adjusted parameter slots and shared startup.
void hosted_main_arguments() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-while/arguments.c";
  const std::string pointer = "int main(int argc, char **argv) { return argc; }\n";
  const std::string array = "int main(int argc, char *argv[]) { return argc; }\n";
  pl::Session warm, cold;
  const auto compile = [&](pl::Session& session, const std::string& text) {
    source(session, file, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    auto& in = session.interners();
    const auto vector = ast::pointer_to(in, ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_)));
    check(!unit.front_failed && unit.functions.size() == 1 && unit.main == unit.functions.front().entity, text);
    if (unit.functions.size() == 1) {
      const auto slots = in.seqs.elements(unit.functions.front().body.locals);
      check(slots.size() == 2 && slots[0].type == ast::builtin(in, ast::Builtin::int_) &&
            slots[1].type == vector && in.names.spelling(slots[0].name) == "argc" &&
            in.names.spelling(slots[1].name) == "argv", "bind argc and adjusted argv in startup order");
    }
    return image(session);
  };
  const auto first = compile(warm, pointer);
  const auto ir = entry_ir(warm, tu);
  const auto adjusted = compile(warm, array);
  check(first && adjusted == first && adjusted == compile(cold, array) && !ir.empty() && ir == entry_ir(warm, tu),
        "changing only the argv spelling preserves lowered entry code and the cold native executable");
  constexpr pl::TuId peer{1};
  pp::Config cpp;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  cpp.target = &ast::x86_64_linux;
  warm.set_source(peer, "/c23-while/arguments.cpp", pointer, "peer.o", {}, cpp);
  check(!ir.empty() && ir == entry_ir(warm, peer), "C and C++ main read the same startup argument through shared L1");
  for (const auto& text : {array, pointer}) {
    source(warm, file, text, true);
    check(warm.get<pl::TuFront>(tu).has_errors() && !image(warm),
          "freestanding retains its zero-parameter entry restriction for both vector spellings");
  }
  check(first && compile(warm, array) == first, "switching back to hosted restores the original executable");

  const std::string implicit = "int main(int argc, char *argv[]) { while (argc) --argc; }\n";
  const auto updated = compile(warm, implicit);
  pl::Session fresh;
  check(first && updated && first != updated && updated == compile(fresh, implicit),
        "two-parameter hosted fallthrough matches cold native startup and lowering");
  for (const auto& text : {pointer, array}) {
    auto broken = text;
    broken.replace(broken.rfind("argc"), 4, "missing");
    source(warm, file, broken);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == broken.find("missing") &&
          !image(warm), "changing the declarator moves the diagnostic on the unchanged return operand");
  }
  source(warm, file, "int main(int argc, int **argv) { return argc; }\n");
  check(warm.get<pl::TuFront>(tu).has_errors() && !image(warm), "the hosted vector must point to character pointers");
  check(first && compile(warm, pointer) == first, "repair restores the original argument-aware image");
}

// #3903. N3096 §§6.5.3.4, 6.7.2.1 and 6.7.8.
void complete_struct_typedef_sizeof() {
  namespace ast = ycxx::ast;
  constexpr auto file = "/c23-record-size/typedef.c";
  const std::string initial =
      "typedef struct Parcel { unsigned char tag; unsigned long span; unsigned short count; } Parcel;\n"
      "typedef Parcel StoredParcel;\n"
      "static_assert(sizeof(Parcel) == sizeof(StoredParcel));\n"
      "int size_primary(void) { return sizeof(Parcel); }\n"
      "int size_synonym(void) { return sizeof(StoredParcel); }\n"
      "int size_shadow(int StoredParcel) { return sizeof(StoredParcel); }\n";
  auto edited = "\n" + initial;
  edited.replace(edited.find("long span"), std::string_view("long").size(), "short");
  const auto inspect = [&](pl::Session& session, const ast::Target& target, std::string_view text, unsigned size) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    auto& in = session.interners();
    const auto size_type = ast::builtin(in, target.size_type);
    const auto int_type = ast::builtin(in, ast::Builtin::int_);
    for (const std::string_view name : {"size_primary", "size_synonym", "size_shadow"}) {
      const auto fn = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (fn == unit.entities.end()) return false;
      const auto def = std::ranges::find(unit.functions, fn->id, &pl::FunctionDef::entity);
      if (def == unit.functions.end() || !in.ast.is<ast::Compound>(def->body.tree)) return false;
      const auto statements = in.ast.children(in.ast.get<ast::Compound>(def->body.tree).stmts);
      if (statements.size() != 1 || !in.ast.is<ast::Return>(statements.front().id)) return false;
      const auto returned = in.ast.get<ast::Return>(statements.front().id).value;
      if (!in.ast.is<ast::ImplicitConversion>(returned.id)) return false;
      const auto convert = in.ast.get<ast::ImplicitConversion>(returned.id);
      if (convert.conversion != ast::ConversionKind::integral || convert.info.type != int_type ||
          !in.ast.is<ast::Literal>(convert.operand.id) || in.ast.width(convert.operand.id) != 4) return false;
      const auto literal = in.ast.get<ast::Literal>(convert.operand.id);
      const auto size_of_operand = name == "size_shadow" ? 4u : size;
      const auto at = def->body_offset + statements.front().at + returned.at + convert.operand.at;
      if (literal.info.type != size_type ||
          literal.value != ast::int_value(in, target, size_type, size_of_operand) ||
          session.byte_offset(tu, {def->item, at}) != text.find("sizeof(", text.find(name))) return false;
    }
    return true;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      const auto install = [&](pl::Session& session, std::string_view program) {
        pp::Config config;
        config.standard = ycxx::lex::SourceStandard::c23;
        config.target = target;
        config.compatibility = profile;
        session.set_source(tu, file, std::string(program), "record-size.o", {}, config);
      };
      pl::Session warm;
      install(warm, initial);
      const auto original = warm.get<pl::Tu>({tu}).object;
      check(original && inspect(warm, *target, initial, 24),
            "sizeof yields the padded record size through both typedefs and the int size for a shadowing parameter");
      install(warm, edited);
      pl::Session cold;
      install(cold, edited);
      const auto updated = warm.get<pl::Tu>({tu}).object;
      check(original && updated && updated != original && updated == cold.get<pl::Tu>({tu}).object &&
            inspect(warm, *target, edited, 6) && inspect(cold, *target, edited, 6),
            "moving the sizeof expressions and editing a record field both agree with cold layout");

      for (const std::string_view invalid : {
             "typedef struct Waiting Waiting;\n"
             "int f(void) { return sizeof(Waiting); }\n",
             "typedef struct Waiting Waiting;\n"
             "static_assert(sizeof(Waiting) > 0);\n",
           }) {
        const std::string_view expected = invalid.contains("static_assert")
            ? "invalid C integer constant expression in static assertion"
            : "C sizeof requires a complete object type";
        install(warm, invalid);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().text == expected &&
              front.messages.front().offset == invalid.rfind("Waiting") &&
              !warm.get<pl::Tu>({tu}).object,
              "an incomplete operand remains a visible typedef and fails at its written use");
      }

      install(warm, initial);
      check(original && warm.get<pl::Tu>({tu}).object == original && inspect(warm, *target, initial, 24),
            "repair recovers the original layout, sizeof spans and object");
    }
  }
}

void write_fixture(const char* input, const char* output) {
  std::ifstream file(input);
  std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  check(!text.empty(), "read the independent C loop fixture");
  pl::Session session;
  source(session, input, std::move(text));
  const auto executable = image(session);
  check(executable.has_value(), "compile and link the independent C loop fixture");
  if (executable) check(!pl::write_file(output, *executable, true), "write the independent native executable");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3) write_fixture(argv[1], argv[2]);
  else {
    // N3096 §6.5.3.2 and [expr.unary.op]. Grouping preserves the parameter lvalue.
    equivalent_loop("int l1_address(int n) { int *p = &(n); return *p; }");
    // N3096 §6.5.16.2 and [expr.assign]. Discard the result and
    // keep the address and RHS free of effects in both languages.
    equivalent_loop("int l1_indirect(int *count) { *count += 1; return *count; }");
    // N3096 §6.5.2.4 and [expr.post.incr] agree on the old value.
    equivalent_loop("int l1_postfix(int *p) { return (*p)++; }");
    equivalent_loop("int l1_while(void) { int value = 5; while (value) value = value - 1; return value; }");
    // N3096 §§6.5.16, 6.5.16.1 and [expr.assign]. The slot is inert,
    // so narrowing and storing the RHS should produce the same L1.
    equivalent_loop("unsigned int l1_store(unsigned long n) { unsigned int low = 0; low = n; return low; }");
    // Keep a literal RHS for exact L1 comparisons. With two reads the
    // frontends may legitimately thread the load states in opposite orders.
    equivalent_loop("int l1_for(void) { int sum = 0; for (int i = 5; i; --i) sum += 2; return sum; }");
    // N3096 §6.5.17 and [expr.comma]. All operands are discarded in these positions.
    equivalent_loop("int l1_comma(void) { int i=1; int n=0; for (i=2, n=i; i; --i, n+=2) "
                    "n++, n+=2, ++n; return n; }");
    // N3096 §6.5.17 and [expr.comma]. Use prvalues on the right in
    // both languages so that the comparison has identical value categories.
    equivalent_loop("int l1_value_comma(int n) { if (n ^ 1, n & 1) return n | 2, n ^ 3; return n & 1, 0; }");
    equivalent_loop("int l1_signed(void) { int n = -11; for (int i = 2; i; --i) { n *= 3; n /= 5; n %= 4; "
                    "n -= 4; n &= 14; n ^= 3; n |= 2; } return n; }");
    equivalent_loop("unsigned int l1_wide(void) { unsigned int n = 9U; for (int i = 2; i; --i) { n *= 3UL; "
                    "n /= 4294967298UL; n %= 4UL; n -= 4UL; n &= 14UL; n ^= 3UL; n |= 2UL; } return n; }");
    // N3096 §§6.8.5, 6.8.6 and [stmt.do], [stmt.break], [stmt.cont].
    equivalent_loop("int l1_do(void) { int n = 5; do { --n; if (n) continue; break; } while (n); return n; }");
    equivalent_loop("int l1_jumps(void) { int n = 0; for (int i = 4; i; --i) { if (i) { while (i) break; "
                    "++n; continue; } break; } return n; }");
    equivalent_loop("int l1_null(void) { int n = 2; do ; while (0); for (; n; --n) ; return n; }");
    // N3096 §§6.8.4.2, 6.8.6.2–3 and [stmt.switch]. A break targets
    // the innermost switch. A continue crosses it to the enclosing for.
    equivalent_loop("int l1_switch(void) { int n = 0; for (int i = 4; i; --i) { switch (i) { "
                    "case 4: continue; case 3: n += 1; break; default: n += 2; } ++n; } return n; }");
    equivalent_loop("int l1_nested(void) { int n = 1; switch (n) { case 1: switch (n) { "
                    "case 1: ++n; break; default: n = 0; } ++n; break; default: n = 7; } return n; }");
    equivalent_loop("int l1_labels(void) { int n = 2; switch (n) { case -1: case +2: ++n; "
                    "case 5: n += 3; break; default: ; } return n; }");
    equivalent_loop("int l1_computed(int n) { switch (n) { case 2 + 3 * 4: ++n; break; "
                    "case 0 ? 1 : (2 << 3): n += 3; break; default: ; } return n; }");
    complete_struct_typedef_sizeof();
    resident_cases();
    automatic_storage();
    hosted_main_fallthrough();
    hosted_main_arguments();
    resident(argc == 2 ? std::optional{std::filesystem::path(argv[1])} : std::nullopt);
  }
  return ycxx::unit::result("pipeline.c23_while_assignment");
}
