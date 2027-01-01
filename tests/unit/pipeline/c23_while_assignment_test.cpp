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
        diagnosed.messages.front().text == "C assignment requires a supported modifiable scalar lvalue" &&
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

// N3096 §§6.2.1, 6.7.2.2. The first initializer still sees the outer name.
// Later initializers and statements see the new binding until the closing brace.
void block_enumerator_navigation() {
  constexpr auto file = "/c23-block-enum/probe.c";
  constexpr auto header = "/c23-block-enum/bounds.h";
  const std::string bounds = "enum Bounds { Floor = 1, Limit = 3 };\n";
  const std::string program =
      "#include \"bounds.h\"\n"
      "void probe(int *out) {\n"
      "  { enum { Limit = Limit + 2, Final = Limit + 1 }; *out = Final; }\n"
      "  *out = Limit;\n"
      "}\n";
  pl::Session session;
  const auto inspect = [&](const std::string& declarations, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), declarations);
    source(session, file, text, true);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto slots = session.interners().seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 1 || session.interners().names.spelling(slots.front().name) != "out") return false;
    const auto points_to = [&](std::size_t use, std::string_view path, std::size_t declaration) {
      const auto location = session.get<pl::DefinitionAt>(
          {tu, pp::path_id(file), static_cast<ycxx::ast::u32>(use)});
      return location && location->path == path && location->offset == declaration;
    };
    return points_to(text.find("Limit + 2"), header, declarations.find("Limit")) &&
           points_to(text.find("Limit + 1"), file, text.find("Limit =")) &&
           points_to(text.find("Final;"), file, text.find("Final =")) &&
           points_to(text.rfind("Limit;"), header, declarations.find("Limit"));
  };
  check(inspect(bounds, program), "enumerator references use the active declaration without allocating locals");
  check(inspect("\n" + bounds, "\n" + program), "header and block edits shift the respective definition sites");
  check(inspect(bounds, program), "restoring the original text restores both sets of references");
}

// N3096 §§6.3.2.1, 6.6, 6.7.10. Check the identity behind an address
// constant and the relocation at the slot, independently of runtime loads.
void callback_storage_targets() {
  namespace ast = ycxx::ast;
  namespace obj = ycxx::obj;
  constexpr auto file = "/c23-callback/slots.c";
  const std::string declarations =
      "typedef int (*Action)(int);\n"
      "int first(int); int other(int);\n"
      "extern Action slot; extern Action unused;\n";
  const auto inspect = [&](pl::Session& session, const ast::Target& target, std::string_view expression,
                           std::string_view selected) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.freestanding = true;
    const auto text = declarations + std::format("Action slot = {};\n", expression);
    session.set_source(tu, file, text, "slots.o", {}, config);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (!object || unit.front_failed || !unit.functions.empty() || unit.variables.size() != 1) return false;
    auto& in = session.interners();
    const auto& variable = unit.variables.front();
    const auto fn = std::ranges::find(unit.entities, selected, &pl::Entity::name);
    const auto slot = std::ranges::find(unit.entities, std::string_view("slot"), &pl::Entity::name);
    if (fn == unit.entities.end() || slot == unit.entities.end() || variable.entity != slot->id ||
        variable.dynamic || variable.guarded || variable.init == ast::ConstId::none ||
        !ast::is_pointer(in, variable.type) || !in.same_type(ast::pointee_of(in, variable.type), fn->type) ||
        !in.values.is<ast::VLvalue>(variable.init)) return false;
    const auto address = in.values.get<ast::VLvalue>(variable.init);
    if (address.offset || in.seqs.size(address.path) || !in.values.is<ast::VEntity>(address.base) ||
        in.values.get<ast::VEntity>(address.base).entity != fn->id) return false;

    const std::string prefix = target.object_format == ast::ObjectFormat::elf ? "" : "_";
    const auto symbol = std::ranges::find_if(object->symbols, [&](const auto& sym) {
      return sym.name_view() == prefix + "slot";
    });
    if (symbol == object->symbols.end() || symbol->bind != obj::binding::global || !symbol->section ||
        *symbol->section >= object->sections.size()) return false;
    const auto& data = object->sections[*symbol->section];
    if (data.relocs.size() != 1) return false;
    const auto& relocation = data.relocs.front();
    if (relocation.offset != symbol->offset || relocation.kind != obj::reloc_kind::abs64 ||
        relocation.addend || relocation.symbol >= object->symbols.size()) return false;
    const auto& referred = object->symbols[relocation.symbol];
    return !referred.defined() && referred.name_view() == prefix + std::string(selected);
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session warm;
    check(inspect(warm, *target, "first", "first"), "a function designator selects the declared target");
    check(inspect(warm, *target, "&other", "other"), "editing an address redirects the static relocation");
    check(inspect(warm, *target, "first", "first"), "repair restores the original entity and relocation");
  }
}

// #4870. N3096 §§6.6, 6.7.10. The surviving designations determine
// both the ordered aggregate and the exact set of function relocations.
void callback_table_targets() {
  namespace ast = ycxx::ast;
  namespace obj = ycxx::obj;
  constexpr auto file = "/c23-callback/tables.c";
  const std::string text =
      "typedef int (*Hook)(int); int remote(int);\n"
      "static int local_step(int n) { return n + 9; }\n"
      "extern Hook slots[6];\n"
      "Hook slots[6] = {remote, 0, [3] = remote, [2] = nullptr, [3] = &local_step, &remote};\n";
  const auto inspect = [&](const ast::Target& target) {
    pl::Session session;
    pp::Config config;
    config.target = &target;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.freestanding = true;
    session.set_source(tu, file, text, "tables.o", {}, config);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || !object || unit.variables.size() != 1) return false;
    auto& in = session.interners();
    const auto& table = unit.variables.front();
    if (table.dynamic || table.guarded || table.init == ast::ConstId::none ||
        !in.values.is<ast::VAggregate>(table.init)) return false;
    const auto value = in.values.get<ast::VAggregate>(table.init);
    const auto slots = in.seqs.elements(value.elems);
    if (!in.same_type(value.type, table.type) || slots.size() != 6 ||
        slots[1] == ast::ConstId::none || !in.values.is<ast::VNullptr>(slots[1]) ||
        slots[1] != slots[2] || slots[1] != slots[5] || slots[0] != slots[4]) return false;

    const bool elf = target.object_format == ast::ObjectFormat::elf;
    const std::string prefix = elf ? "" : "_";
    const auto symbol = std::ranges::find(object->symbols, prefix + "slots", &obj::symbol::name_view);
    if (symbol == object->symbols.end() || symbol->bind != obj::binding::global || !symbol->section ||
        *symbol->section >= object->sections.size() || (elf && symbol->object_size != 48)) return false;
    const auto& data = object->sections[*symbol->section];
    if (data.relocs.size() != 3 || symbol->offset > data.bytes.size() || data.bytes.size() - symbol->offset < 48 ||
        !std::ranges::all_of(std::span(data.bytes).subspan(symbol->offset, 48), [](auto byte) { return byte == 0; }))
      return false;
    const auto points_to = [&](unsigned index, std::string_view name, bool local) {
      const auto fn = std::ranges::find(unit.entities, name, &pl::Entity::name);
      if (fn == unit.entities.end() || slots[index] == ast::ConstId::none ||
          !in.values.is<ast::VLvalue>(slots[index])) return false;
      const auto address = in.values.get<ast::VLvalue>(slots[index]);
      if (address.offset || in.seqs.size(address.path) || !in.values.is<ast::VEntity>(address.base) ||
          in.values.get<ast::VEntity>(address.base).entity != fn->id) return false;
      const auto rel = std::ranges::find(data.relocs, symbol->offset + 8 * index, &obj::reloc::offset);
      if (rel == data.relocs.end() || rel->kind != obj::reloc_kind::abs64 || rel->addend ||
          rel->symbol >= object->symbols.size()) return false;
      const auto& target_symbol = object->symbols[rel->symbol];
      return target_symbol.name_view() == prefix + std::string(name) && target_symbol.defined() == local &&
             (!local || target_symbol.bind == obj::binding::local);
    };
    return points_to(0, "remote", false) && points_to(3, "local_step", true) && points_to(4, "remote", false);
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    check(inspect(*target), "only the three surviving callback addresses generate slot relocations");
}

void enum_call_returning_guards() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-enum-call/guard.c";
  constexpr auto header = "/c23-enum-call/signals.h";
  const std::string layout =
      "typedef enum { ResponseLow = -31, ResponseMatch = -13, ResponseHigh = 29 } Response;\n"
      "typedef Response Reply;\ntypedef int Payload;\n"
      "Reply fetch_response(Payload);\nResponse fetch_response(int);\n"
      "enum { ExpectedResponse = -13 };\n";
  const auto replacing = [](std::string records, std::string_view from, std::string_view to) {
    records.replace(records.find(from), from.size(), to);
    return records;
  };
  const auto edited = replacing(layout, "ExpectedResponse = -13", "ExpectedResponse = 29");
  const auto moved = replacing(layout, "Reply fetch_response(Payload);\nResponse fetch_response(int);",
                                        "Response fetch_response(int);\nReply fetch_response(Payload);");
  const auto unsigned_result = replacing(layout, "ResponseLow = -31, ResponseMatch = -13",
                                                 "ResponseLow = 31, ResponseMatch = 13");
  const auto program = [](std::string_view condition, std::string_view parameters = "int code") {
    return std::format("#include \"signals.h\"\nint probe({}) {{ if ({}) return 37; return 41; }}\n",
                       parameters, condition);
  };
  const auto equal = program("fetch_response(code) == ExpectedResponse");
  const auto unequal = program("fetch_response(code) != ExpectedResponse");
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto put_header = [&](pl::Session& session, const std::string& records) {
    session.db().set<pp::FileContent>(pp::path_id(header), records);
  };
  const auto shape_of = [](pl::Session& session, ast::QualType result) -> std::optional<ast::QualType> {
    const auto& in = session.interners();
    if (!in.types.is<ast::TEnum>(result)) return std::nullopt;
    const auto& enums = session.get<pl::TuFront>(tu).shapes.enums;
    const auto found = std::ranges::find(enums, in.types.get<ast::TEnum>(result).entity, [](const auto& shape) { return shape.entity; });
    return found == enums.end() ? std::nullopt : std::optional{found->underlying};
  };
  const auto navigation_matches = [&](pl::Session& session, std::string_view text, std::string_view records) {
    const auto definition = [&](std::size_t offset) {
      return session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(offset)});
    };
    const auto points_to = [&](std::size_t use, std::size_t declaration) {
      const auto location = definition(use);
      return location && location->path == header && location->offset == declaration;
    };
    constexpr std::string_view callee = "fetch_response";
    const auto use = text.find(callee);
    const auto first = records.find(callee);
    return points_to(use, first) && points_to(use + callee.size() - 1, first) &&
           !definition(use + callee.size()) &&
           points_to(text.find("ExpectedResponse"), records.find("ExpectedResponse"));
  };
  const auto inspect = [&](pl::Session& session, const ast::Target& target, const std::string& text,
                           std::string_view records, bool eq, int wanted) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto entry = std::ranges::find(unit.entities, std::string_view("probe"), &pl::Entity::name);
    const auto callee = std::ranges::find(unit.entities, std::string_view("fetch_response"), &pl::Entity::name);
    if (entry == unit.entities.end() || callee == unit.entities.end()) return false;
    const auto fn = std::ranges::find(unit.functions, entry->id, &pl::FunctionDef::entity);
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto signature = in.canonical(callee->type);
    if (fn == unit.functions.end() || !tree.is<ast::Compound>(fn->body.tree) ||
        !in.types.is<ast::TFunction>(signature)) return false;
    const auto function = in.types.get<ast::TFunction>(signature);
    const auto result = in.canonical(function.ret);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto boolean = ast::builtin(in, ast::Builtin::bool_);
    if (ast::cv_of(result) != ast::Cv::none || result == integer || shape_of(session, result) != integer ||
        function.variadic || function.linkage != ast::LangLinkage::c ||
        !std::ranges::equal(in.seqs.elements(function.params), std::array{integer})) return false;

    const auto stmts = tree.children(tree.get<ast::Compound>(fn->body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::If>(stmts.front().id) || !tree.is<ast::Return>(stmts.back().id))
      return false;
    const auto branch = tree.get<ast::If>(stmts.front().id);
    const auto conversion = [&](ast::NodeId node, ast::ConversionKind kind, ast::QualType type) -> ast::NodeId {
      if (!tree.is<ast::ImplicitConversion>(node)) return ast::NodeId::none;
      const auto cast = tree.get<ast::ImplicitConversion>(node);
      return cast.conversion == kind && cast.info.type == type && cast.operand.at == 0 ? cast.operand.id : ast::NodeId::none;
    };
    const auto predicate = conversion(branch.condition.id, ast::ConversionKind::boolean, boolean);
    if (!tree.is<ast::Return>(branch.then_.id) || branch.else_.id != ast::NodeId::none ||
        predicate == ast::NodeId::none) return false;
    const auto operation = conversion(predicate, ast::ConversionKind::integral, integer);
    if (operation == ast::NodeId::none || !tree.is<ast::Binary>(operation)) return false;
    const auto comparison = tree.get<ast::Binary>(operation);
    const auto invocation = conversion(comparison.lhs.id, ast::ConversionKind::integral, integer);
    if (comparison.op != (eq ? ast::BinaryOp::eq : ast::BinaryOp::ne) || comparison.info.type != boolean ||
        invocation == ast::NodeId::none || !tree.is<ast::Call>(invocation) ||
        !tree.is<ast::Literal>(comparison.rhs.id)) return false;
    const auto call = tree.get<ast::Call>(invocation);
    const auto value = tree.get<ast::Literal>(comparison.rhs.id);
    const auto formal = tree.children(call.args);
    if (call.function != callee->id || in.canonical(call.info.type) != result ||
        call.info.category != ast::ValueCategory::prvalue || value.info.type != integer ||
        value.value != ast::int_value(in, target, integer, wanted) || formal.size() != 1) return false;
    const auto operand = conversion(formal.front().id, ast::ConversionKind::lvalue_to_rvalue, integer);
    if (operand == ast::NodeId::none || !tree.is<ast::LocalRef>(operand) ||
        tree.get<ast::LocalRef>(operand).local != 0) return false;

    const auto at = [&](ast::u32 offset) {
      return session.byte_offset(tu, {fn->item, fn->body_offset + stmts.front().at + branch.condition.at + offset});
    };
    const auto use = text.find("fetch_response");
    const auto enumerator = text.find("ExpectedResponse");
    if (at(comparison.lhs.at) != use || at(comparison.lhs.at + formal.front().at) != text.find("code)", use) ||
        at(comparison.lhs.at + tree.width(invocation) - 1) != text.find(')', use) ||
        at(comparison.rhs.at) != enumerator || !navigation_matches(session, text, records)) return false;

    const auto& generated = session.get<pl::FunctionIr>({tu, entry->id});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& body = *generated.body;
    if (std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::call_ind, &ir::Node::op) != 0 ||
        std::ranges::count(body.nodes, ir::Op::icmp, &ir::Node::op) != 1) return false;
    const auto node_of = [&](ir::Op op) {
      const auto found = std::ranges::find(body.nodes, op, &ir::Node::op);
      return ir::NodeId(static_cast<ast::u32>(found - body.nodes.begin()));
    };
    const auto called = node_of(ir::Op::call);
    const auto called_results = body.results_of(called);
    const auto call_args = body.operands_of(called);
    if (called_results.size() != 2 || body.value(called_results.back()).type != ir::Ty::of(result) ||
        call_args.size() != 2 || body.value(call_args.back()).type != ir::Ty::of(integer) ||
        body.imms_of(called).empty() || body.imms_of(called).front() != std::to_underlying(callee->id)) return false;
    const auto cmp = node_of(ir::Op::icmp);
    const auto inputs = body.operands_of(cmp);
    const auto imms = body.imms_of(cmp);
    if (inputs.size() != 2 || imms.size() != 1 || imms.front() != std::to_underlying(eq ? ir::Pred::eq : ir::Pred::ne) ||
        body.value(inputs[0]).type != ir::Ty::of(integer) || body.value(inputs[1]).type != ir::Ty::of(integer))
      return false;
    const auto promote = ir::NodeId(body.value(inputs[0]).def);
    const auto rhs = ir::NodeId(body.value(inputs[1]).def);
    const auto rhs_imms = body.imms_of(rhs);
    if (body.node(promote).op != ir::Op::iconv || body.operands_of(promote).size() != 1 ||
        body.operands_of(promote).front() != called_results.back() || body.node(rhs).op != ir::Op::const_ ||
        rhs_imms.size() != 1 || static_cast<ast::ConstId>(rhs_imms.front()) != value.value) return false;
    const auto guard = body.terminator(ir::BlockId{0});
    const auto edges = body.succs_of(guard);
    return body.node(guard).op == ir::Op::cond_br && edges.size() == 2 &&
        body.node(body.terminator(edges[0].target)).op == ir::Op::ret &&
        body.node(body.terminator(edges[1].target)).op == ir::Op::ret;
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "enum-guard.o", {}, config);
      };
      pl::Session warm;
      for (bool eq : {true, false}) {
        const auto& text = eq ? equal : unequal;
        put_header(warm, layout);
        install(warm, text);
        const auto initial = object(warm);
        check(initial && inspect(warm, *target, text, layout, eq, -13),
              "one nominal enum result is promoted once to compare with an independent signed int enumerator");
        {
          put_header(warm, moved);
          pl::Session moved_cold;
          put_header(moved_cold, moved);
          install(moved_cold, text);
          check(moved.find("fetch_response") != layout.find("fetch_response") &&
                navigation_matches(warm, text, moved) && navigation_matches(moved_cold, text, moved),
                "reordering compatible header prototypes moves the first call definition in cold and resident queries");
        }
        put_header(warm, layout);
        check(navigation_matches(warm, text, layout),
              "restoring the header restores navigation to the original first declaration and enumerator");
        put_header(warm, edited);
        pl::Session cold;
        put_header(cold, edited);
        install(cold, text);
        const auto modified = object(warm);
        check(initial && modified && modified != initial && modified == object(cold) &&
              inspect(warm, *target, text, edited, eq, 29) && inspect(cold, *target, text, edited, eq, 29),
              "editing only the right enumerator updates the typed comparison and target object equally cold and resident");

        constexpr auto wrong_result = "C enum call requires an unqualified result compatible with int or short";
        const auto rejects = [&](pl::Session& session, const std::string& rejected, std::string_view at,
                                 std::string_view reason) {
          install(session, rejected);
          const auto& front = session.get<pl::TuFront>(tu);
          return front.has_errors() && front.messages.size() == 1 && !object(session) &&
                 front.messages.front().offset == rejected.rfind(at) && front.messages.front().text == reason;
        };
        put_header(warm, unsigned_result);
        put_header(cold, unsigned_result);
        check(rejects(warm, text, "fetch_response", wrong_result) && rejects(cold, text, "fetch_response", wrong_result),
              "changing only the nominal result's compatible signedness invalidates the guard cold and resident");
        pl::Session declarations;
        put_header(declarations, unsigned_result);
        install(declarations, "#include \"signals.h\"\n");
        const auto& declarations_unit = declarations.get<pl::TuUnit>(tu);
        const auto callee = std::ranges::find(declarations_unit.entities, std::string_view("fetch_response"), &pl::Entity::name);
        auto& in = declarations.interners();
        const auto signature = callee == declarations_unit.entities.end() ? ast::QualType{} : in.canonical(callee->type);
        check(callee != declarations_unit.entities.end() && in.types.is<ast::TFunction>(signature) &&
              shape_of(declarations, in.canonical(in.types.get<ast::TFunction>(signature).ret)) ==
                  ast::builtin(in, ast::Builtin::unsigned_int),
              "the rejected shape is an otherwise valid forward declaration with unsigned int as its compatible type");
        put_header(warm, layout);
        install(warm, text);
        check(initial && object(warm) == initial && inspect(warm, *target, text, layout, eq, -13),
              "restoring the original enum shape and value restores the exact object");
      }

      const auto reject = [&](const std::string& records, const std::string& text, std::string_view marker,
                              std::string_view reason) {
        put_header(warm, records);
        install(warm, text);
        const auto& front = warm.get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 && !object(warm) &&
              front.messages.front().offset == text.rfind(marker) &&
              (reason.empty() || front.messages.front().text == reason), text);
      };
      constexpr auto wrong_rhs = "C enum call guard requires a supported integer literal or visible int enumerator";
      reject(layout, program("fetch_response(code) < ExpectedResponse"), "< Expected", "C enum call guard requires '==' or '!='");
      put_header(warm, layout);
      install(warm, program("fetch_response(code) == 13"));
      check(object(warm).has_value(), "a signed enum result compares with an int literal");
      install(warm, "#include \"signals.h\"\nint probe(int code) { return fetch_response(code); }\n");
      check(object(warm).has_value(), "a direct return converts the signed enum result to int");
      reject(layout, program("fetch_response(code) != Missing"), "Missing", wrong_rhs);
      reject(layout, program("fetch_response(code) == ExpectedResponse", "int code, int ExpectedResponse"),
             "ExpectedResponse", wrong_rhs);
      reject(layout, program("fetch_response(code) == ExpectedResponse + 1"), "+ 1",
             "unexpected token after C enum call comparison");
      reject(layout, program("fetch_response(code) == ExpectedResponse", "int code, int fetch_response"),
             "fetch_response", "");
      const auto rejects_result_declaration = [&](const std::string& records, std::string_view marker,
                                                  std::string_view reason) {
        put_header(warm, records);
        install(warm, equal);
        const auto& front = warm.get<pl::TuFront>(tu);
        const auto byte = records.find(marker);
        const auto preceding = records.rfind('\n', byte);
        const auto line = std::ranges::count(std::string_view(records).substr(0, byte), '\n') + 1;
        check(front.has_errors() && front.messages.size() == 1 && !object(warm) &&
              front.messages.front().text == reason && front.messages.front().source &&
              front.messages.front().source->file == header && front.messages.front().source->first.line == line &&
              front.messages.front().source->first.column == byte - preceding, marker);
      };
      // N3096 §§6.7.2.3 and 6.7.8. Adding a tag leaves the
      // signed result and both aliases intact across a header edit.
      const auto named = replacing(layout, "typedef enum {", "typedef enum Named {");
      put_header(warm, named);
      install(warm, equal);
      pl::Session named_cold;
      put_header(named_cold, named);
      install(named_cold, equal);
      const auto named_object = object(warm);
      check(named_object && named_object == object(named_cold) &&
            inspect(warm, *target, equal, named, true, -13) &&
            inspect(named_cold, *target, equal, named, true, -13),
            "a tagged enum typedef preserves the result, comparison and header navigation cold and resident");
      rejects_result_declaration(replacing(layout, "typedef enum {", "typedef enum : int {"), "enum : int",
                                 "unsupported C declaration specifier");
      rejects_result_declaration(replacing(layout, "Reply fetch_response(Payload);",
                                           "const Reply fetch_response(Payload);"), "Reply fetch_response",
                                 "C enum result qualifiers are unsupported in prototypes");

      const auto mixed = replacing(layout, "Response fetch_response(int);", "Response fetch_response(Response);");
      put_header(warm, mixed);
      install(warm, equal);
      check(object(warm).has_value(), "a signed enum parameter composes with the earlier int parameter");
      auto enum_formals = replacing(layout, "fetch_response(Payload)", "fetch_response(Reply)");
      enum_formals = replacing(enum_formals, "fetch_response(int)", "fetch_response(Response)");
      put_header(warm, enum_formals);
      install(warm, equal);
      check(object(warm).has_value(), "matching enum parameters accept a forwarded int in the guard");
      auto variadic = replacing(layout, "fetch_response(Payload)", "fetch_response(Payload, ...)");
      variadic = replacing(variadic, "fetch_response(int)", "fetch_response(int, ...)");
      put_header(warm, variadic);
      install(warm, equal);
      check(warm.get<pl::TuFront>(tu).has_errors() && !object(warm),
            "identical variadic declarations keep their unsupported formal restriction");
      put_header(warm, layout + "typedef Response (*Fetch)(int); struct Callback { Fetch fetch; };\n");
      install(warm, program("binding->fetch(code) == ExpectedResponse", "struct Callback *binding, int code"));
      check(warm.get<pl::TuFront>(tu).has_errors() && !object(warm), "indirect enum-result calls remain deferred");

      put_header(warm, layout);
      install(warm, "#include \"signals.h\"\nResponse fetch_response(int code) { return ResponseMatch; }\n");
      check(object(warm).has_value(), "an existing matching enum provider remains supported");
      install(warm, "#include \"signals.h\"\nint plain(int);\n"
                    "int probe(int code) { if (plain(code)) return 37; return 41; }\n");
      check(object(warm).has_value(), "a plain int result retains ordinary scalar truth");
      install(warm, equal + "Reply fetch_response(int);\n");
      check(object(warm).has_value(), "an identical prototype after the guard preserves the nominal result");
      install(warm, equal + "int fetch_response(int);\n");
      check(object(warm).has_value(), "a later int result preserves the earlier enum guard");
      install(warm, equal);
      check(object(warm) && inspect(warm, *target, equal, layout, true, -13),
            "a valid identical declaration group is unaffected by the rejected edits");
    }
  }
}

// #4073. N3096 §§6.3.2.2, 6.5.2.2 and 6.8.3. Adapt cd852b92b
// to the same nominal result and declaration checks as a returning guard.
void discarded_enum_calls() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-discard-enum/probe.c";
  constexpr auto header = "/c23-discard-enum/contracts.h";
  constexpr std::string_view include = "#include \"contracts.h\"\n";
  const std::string records =
      "typedef enum { ReplyLow = -31, ReplyHigh = 29 } Reply;\n"
      "typedef Reply ReplyAlias;\ntypedef int Code;\nenum { DispatchStamp = 17 };\n"
      "ReplyAlias publish_reply(int *, Code, int);\nReply publish_reply(int *, int, int);\n";
  const std::string original = std::string(include) + "int probe(int code) {\n"
      "  int observed = code;\n  publish_reply(&observed, observed, DispatchStamp);\n  return observed;\n}\n";
  const auto replacing = [](std::string text, std::string_view before, std::string_view after) {
    text.replace(text.find(before), before.size(), after);
    return text;
  };
  const auto edited = replacing(records, "DispatchStamp = 17", "DispatchStamp = 23");
  const auto moved = replacing(records,
      "ReplyAlias publish_reply(int *, Code, int);\nReply publish_reply(int *, int, int);",
      "Reply publish_reply(int *, int, int);\nReplyAlias publish_reply(int *, Code, int);");
  const auto unsigned_record = replacing(records, "ReplyLow = -31", "ReplyLow = 31");
  const auto mixed = replacing(records, "Reply publish_reply(int *, int, int);",
                               "Reply publish_reply(int *, Reply, int);");
  const auto object = [](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto put_header = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  const auto inspect = [&](pl::Session& session, const ast::Target& target,
                           std::string_view declarations, unsigned stamp, std::string_view void_source = {}) {
    const auto source = void_source.empty() ? std::string_view(original) : void_source;
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto callee = std::ranges::find(unit.entities, std::string_view("publish_reply"), &pl::Entity::name);
    if (unit.functions.size() != 1 || callee == unit.entities.end()) return false;
    const auto& definition = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = in.canonical(callee->type);
    if (!in.types.is<ast::TFunction>(type) || !tree.is<ast::Compound>(definition.body.tree)) return false;
    const auto function = in.types.get<ast::TFunction>(type);
    const auto nominal = in.canonical(function.ret);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    if (function.linkage != ast::LangLinkage::c || !in.types.is<ast::TEnum>(nominal) ||
        ast::cv_of(nominal) != ast::Cv::none || function.variadic ||
        !std::ranges::equal(in.seqs.elements(function.params), std::array{pointer, integer, integer})) return false;
    const auto& shapes = session.get<pl::TuFront>(tu).shapes.enums;
    const auto shape = std::ranges::find(shapes, in.types.get<ast::TEnum>(nominal).entity,
                                         [](const auto& e) { return e.entity; });
    if (shape == shapes.end() || shape->underlying != integer) return false;
    const auto statements = tree.children(tree.get<ast::Compound>(definition.body.tree).stmts);
    if (statements.size() != 3 || !tree.is<ast::ExprStmt>(statements[1].id) || !tree.is<ast::Return>(statements[2].id))
      return false;
    const auto expression = tree.get<ast::ExprStmt>(statements[1].id).expr;
    if (!tree.is<ast::Call>(expression.id)) return false;
    const auto call = tree.get<ast::Call>(expression.id);
    const auto arguments = tree.children(call.args);
    if (in.canonical(call.info.type) != nominal || call.info.category != ast::ValueCategory::prvalue ||
        call.function != callee->id || arguments.size() != 3 || !tree.is<ast::Unary>(arguments[0].id) ||
        !tree.is<ast::ImplicitConversion>(arguments[1].id) || !tree.is<ast::Literal>(arguments[2].id)) return false;
    const auto address = tree.get<ast::Unary>(arguments[0].id);
    const auto value = tree.get<ast::ImplicitConversion>(arguments[1].id);
    const auto marker = tree.get<ast::Literal>(arguments[2].id);
    if (address.op != ast::UnaryOp::address_of || value.conversion != ast::ConversionKind::lvalue_to_rvalue ||
        !tree.is<ast::LocalRef>(address.operand.id) || !tree.is<ast::LocalRef>(value.operand.id) ||
        tree.get<ast::LocalRef>(address.operand.id).local != 1 ||
        tree.get<ast::LocalRef>(value.operand.id).local != 1 ||
        marker.info.type != integer || marker.value != ast::int_value(in, target, integer, stamp)) return false;

    const auto at = [&](ast::u32 offset) {
      return session.byte_offset(tu, {definition.item, definition.body_offset + offset});
    };
    const auto use = source.find("publish_reply");
    const auto call_at = statements[1].at + expression.at;
    if (at(call_at) != use || at(call_at + tree.width(expression.id) - 1) != source.find(')', use) ||
        at(call_at + arguments[0].at) != source.find("&observed", use) ||
        at(call_at + arguments[1].at) != source.find(", observed", use) + 2 ||
        at(call_at + arguments[2].at) != source.find("DispatchStamp", use) ||
        at(statements[1].at + tree.width(statements[1].id) - 1) != source.find(';', use)) return false;
    for (auto name : {"publish_reply", "DispatchStamp"}) {
      const auto site = session.get<pl::DefinitionAt>(
          {tu, pp::path_id(file), static_cast<ast::u32>(source.find(name))});
      if (!site || site->path != header || site->offset != declarations.find(name)) return false;
    }

    const auto& lowered = session.get<pl::FunctionIr>({tu, definition.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    if (std::ranges::count(body.nodes, ir::Op::call, &ir::Node::op) != 1 ||
        std::ranges::count(body.nodes, ir::Op::call_ind, &ir::Node::op) != 0) return false;
    const auto call_node = std::ranges::find(body.nodes, ir::Op::call, &ir::Node::op);
    const auto invocation = ir::NodeId(static_cast<ast::u32>(call_node - body.nodes.begin()));
    const auto inputs = body.operands_of(invocation);
    const auto results = body.results_of(invocation);
    if (inputs.size() != 4 || results.size() != 2 || body.value(results.front()).type != ir::Ty::state() ||
        body.value(inputs[1]).type != ir::Ty::of(pointer) || body.value(inputs[2]).type != ir::Ty::of(integer) ||
        body.value(inputs[3]).type != ir::Ty::of(integer) ||
        body.value(results.back()).type != ir::Ty::of(nominal) || body.imms_of(invocation).empty() ||
        body.imms_of(invocation).front() != std::to_underlying(callee->id)) return false;
    for (ast::u32 i = 0; i < body.nodes.size(); ++i)
      if (std::ranges::contains(body.operands_of(ir::NodeId(i)), results.back())) return false;
    const auto end = body.terminator(ir::BlockId{0});
    const auto returned = body.operands_of(end);
    if (!void_source.empty()) return body.node(end).op == ir::Op::ret && returned.size() == 1;
    if (body.node(end).op != ir::Op::ret || returned.size() != 2 || body.value(returned.back()).param) return false;
    const auto load = ir::NodeId(body.value(returned.back()).def);
    const auto read = body.operands_of(load);
    return body.node(load).op == ir::Op::load && read.size() == 2 &&
           read.front() == results.front() && read.back() == inputs[1];
  };

  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      pp::Config config;
      config.target = target;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.compatibility = profile;
      const auto install = [&](pl::Session& session, const std::string& text) {
        session.set_source(tu, file, text, "discard-enum-call.o", {}, config);
      };
      pl::Session warm;
      put_header(warm, records);
      install(warm, original);
      const auto initial = object(warm);
      check(initial && inspect(warm, *target, records, 17),
            "the discarded nominal return is unused, and the call's state precedes the load of the mutated local");
      put_header(warm, moved);
      check(object(warm) && inspect(warm, *target, moved, 17),
            "prototype order alone moves the callee's first declaration");
      put_header(warm, edited);
      pl::Session cold;
      put_header(cold, edited);
      install(cold, original);
      const auto modified = object(warm);
      check(initial && modified && modified != initial && modified == object(cold) &&
            inspect(warm, *target, edited, 23) && inspect(cold, *target, edited, 23),
            "editing an argument enumerator updates the nominal call and produces equal cold and resident objects");

      put_header(warm, records);
      install(warm, replacing(original, "return observed;",
                              "if (publish_reply(&observed, observed, DispatchStamp) == ReplyLow) return 1; "
                              "return observed;"));
      check(object(warm).has_value(), "a subsequent guard can use the same nominal result after a discard");

      const auto rejects = [&](const std::string& declarations, const std::string& text, std::size_t offset,
                               std::string_view diagnostic, bool prior = false) {
        pl::Session fresh;
        for (auto* session : {&warm, &fresh}) {
          put_header(*session, declarations);
          install(*session, text);
          const auto& front = session->get<pl::TuFront>(tu);
          check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == offset &&
                (diagnostic.empty() || front.messages.front().text == diagnostic) && !object(*session), text);
          if (prior && front.messages.size() == 1) {
            const auto& notes = front.messages.front().notes;
            check(notes.size() == 1 && notes.front().source && notes.front().source->file == header &&
                  notes.front().source->first.line == 6 && notes.front().source->first.column == 7,
                  "the mixed group cites the separately written prototype in the header");
          }
        }
      };
      const auto callee = original.find("publish_reply");
      rejects(unsigned_record, original, callee,
              "C enum call requires an unqualified result compatible with int or short");
      rejects(mixed, original, callee, "mixed C enum calls require an int-compatible result and at most one int-compatible parameter", true);
      put_header(warm, records);
      install(warm, replacing(original, "&observed", "(int *)0"));
      check(object(warm).has_value(), "a matching typed null pointer can be passed to an enum call");
      const auto bad_cast = replacing(original, "&observed", "(short *)0");
      rejects(records, bad_cast, bad_cast.find("(short *)"), "C address argument needs a matching pointer parameter");
      const auto returned = replacing(original,
          "  publish_reply(&observed, observed, DispatchStamp);\n  return observed;",
          "  return publish_reply(&observed, observed, DispatchStamp);");
      rejects(records, returned, returned.find("publish_reply"), {});
      const auto bare_guard = std::string(include) +
          "int probe(int code) { if (publish_reply(0, code, DispatchStamp)) return 1; return 2; }\n";
      rejects(records, bare_guard, bare_guard.find("))") + 1, "C enum call guard requires '==' or '!='");
      const auto outside_int = replacing(replacing(original, "int probe", "void probe"),
                                         "return observed;", "return;");
      put_header(warm, records);
      install(warm, outside_int);
      check(object(warm) && inspect(warm, *target, records, 17, outside_int),
            "a void caller discards the same nominal enum call result");
      const auto hidden = replacing(original, "int probe(int code)", "int probe(int code, int publish_reply)");
      rejects(records, hidden, hidden.rfind("publish_reply"), {});
      for (const auto clause : {"for (publish_reply(&observed, observed, DispatchStamp); 0; ) {}",
                                "for (; 0; publish_reply(&observed, observed, DispatchStamp)) {}"}) {
        const auto loop = replacing(original, "publish_reply(&observed, observed, DispatchStamp);", clause);
        rejects(records, loop, loop.find("publish_reply"), {});
      }
      const auto arity = replacing(original, ", DispatchStamp", "");
      rejects(records, arity, arity.find(')', arity.find("publish_reply")), "incorrect number of C function arguments");

      put_header(warm, records);
      install(warm, original);
      check(initial && object(warm) == initial && inspect(warm, *target, records, 17),
            "repair restores the original nominal call, source anchors and object after the rejected edits");
    }
  }
}

// #4069. [temp.over] The integer argument selects the specialization
// even though an unrelated pointer overload has the same spelling.
void cpp_specialization_definition() {
  constexpr auto file = "/c23-enum-call/control.cpp";
  const std::string text =
      "int fetch_response(int *);\n"
      "template<class T> T fetch_response(T value) { return value; }\n"
      "int probe(int code) { return fetch_response(code); }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  config.target = &ycxx::ast::x86_64_linux;
  pl::Session session;
  session.set_source(tu, file, text, "control.o", {}, config);
  const auto use = static_cast<ycxx::ast::u32>(text.rfind("fetch_response"));
  const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), use});
  check(!session.get<pl::TuFront>(tu).has_errors() && site && site->path == file &&
        site->offset == text.find("fetch_response(T value)"),
        "a C++ specialization call resolves to the selected function template");
}

// #3920. N3096 §§6.8, 6.8.2–3, 6.8.4.1 and 6.8.6.4.
void returning_guards_after_null_store() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/c23-post-store/guards.c";
  const std::string text =
      "typedef int (*Gate)(int);\n"
      "struct Job { int tag; const char *message; Gate ready; };\n"
      "typedef struct Job *JobRef;\n"
      "int advance(JobRef job, int level) {\n"
      "  if (job == nullptr) return -1;\n"
      "  job->message = 0;\n"
      "  if (job->ready == (Gate)0) return -2;\n"
      "  if (level == 7) return -3;\n"
      "  return level;\n"
      "}\n";
  pl::Session session;
  source(session, file, text);
  for (const auto* name : {"message", "ready"}) {
    const auto use = static_cast<ast::u32>(text.rfind(name));
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), use});
    check(site && site->path == file && site->offset == text.find(name),
          "the store and the subsequent guard each resolve to their own member declaration");
  }
  const auto& unit = session.get<pl::TuUnit>(tu);
  const auto entity = std::ranges::find(unit.entities, std::string_view("advance"), &pl::Entity::name);
  if (entity == unit.entities.end()) {
    check(false, "define the C body containing both post-store guards");
    return;
  }
  const auto fn = std::ranges::find(unit.functions, entity->id, &pl::FunctionDef::entity);
  auto& in = session.interners();
  if (fn == unit.functions.end() || !in.ast.is<ast::Compound>(fn->body.tree)) {
    check(false, "retain the complete C post-store guard body");
    return;
  }
  const auto stmts = in.ast.children(in.ast.get<ast::Compound>(fn->body.tree).stmts);
  if (stmts.size() != 5 || !in.ast.is<ast::If>(stmts[0].id) || !in.ast.is<ast::ExprStmt>(stmts[1].id) ||
      !in.ast.is<ast::If>(stmts[2].id) || !in.ast.is<ast::If>(stmts[3].id) || !in.ast.is<ast::Return>(stmts[4].id)) {
    check(false, "retain the pre-guard, store, two following guards and terminal return in lexical order");
    return;
  }
  const auto at = [&](std::uint32_t relative) {
    return session.byte_offset(tu, {fn->item, fn->body_offset + relative});
  };
  const auto guard = [&](ast::Child statement, std::string_view condition, std::string_view returned) {
    const auto node = in.ast.get<ast::If>(statement.id);
    return node.else_.id == ast::NodeId::none && in.ast.is<ast::Return>(node.then_.id) &&
        at(statement.at) == text.find(condition) - 4 &&
        at(statement.at + node.condition.at) == text.find(condition) &&
        at(statement.at + node.condition.at + in.ast.width(node.condition.id)) == text.find(returned) - 2 &&
        at(statement.at + node.then_.at) == text.find(returned) &&
        at(statement.at + node.then_.at + in.ast.width(node.then_.id) - 1) == text.find(returned) + returned.size() &&
        node.then_.at + in.ast.width(node.then_.id) == in.ast.width(statement.id);
  };
  check(guard(stmts[0], "job == nullptr", "return -1") &&
        guard(stmts[2], "job->ready ==", "return -2") && guard(stmts[3], "level == 7", "return -3") &&
        at(stmts[1].at) == text.find("job->message") && at(stmts[4].at) == text.find("return level"),
        "preserve written condition, member assignment and return locations in the common AST");

  const auto& lowered = session.get<pl::FunctionIr>({tu, entity->id});
  const auto inspect = [&] {
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& body = *lowered.body;
    const auto ret = [&](ir::BlockId block) { return body.node(body.terminator(block)).op == ir::Op::ret; };
    const auto entry = body.terminator(ir::BlockId{0});
    const auto entry_edges = body.succs_of(entry);
    if (body.node(entry).op != ir::Op::cond_br || entry_edges.size() != 2 || !ret(entry_edges[0].target)) return false;
    const auto store_block = entry_edges[1].target;
    const auto nodes = body.nodes_of(store_block);
    const auto address = std::ranges::find_if(nodes, [&](auto node) {
      if (body.node(node).op != ir::Op::ptr_member) return false;
      const auto steps = body.imms_of(node);
      return steps.size() == 3 && steps[2] == ir::encode({ir::Step::field, 1u});
    });
    if (address == nodes.end()) return false;
    const auto slot = body.results_of(*address).front();
    if (std::ranges::count_if(nodes, [&](auto node) {
      const auto operands = body.operands_of(node);
      return body.node(node).op == ir::Op::store && operands.size() == 3 && operands[1] == slot;
    }) != 1) return false;
    const auto first = body.terminator(store_block);
    const auto first_edges = body.succs_of(first);
    if (body.node(first).op != ir::Op::cond_br || first_edges.size() != 2 || !ret(first_edges[0].target)) return false;
    const auto second = body.terminator(first_edges[1].target);
    const auto second_edges = body.succs_of(second);
    return body.node(second).op == ir::Op::cond_br && second_edges.size() == 2 &&
        ret(second_edges[0].target) && ret(second_edges[1].target);
  };
  check(inspect() && session.get<pl::Tu>({tu}).object,
        "the null store lies on the pre-guard false path before either later return");

  auto invalid = text;
  invalid.replace(invalid.find("level == 7"), 5, "missing");
  source(session, file, invalid);
  const auto& front = session.get<pl::TuFront>(tu);
  check(front.has_errors() && front.messages.size() == 1 &&
        front.messages.front().text == "invalid or unsupported C expression" &&
        front.messages.front().offset == invalid.find("missing") && !session.get<pl::Tu>({tu}).object &&
        session.get<pl::TuUnit>(tu).functions.empty(),
        "diagnose the second post-store condition at its missing name without publishing a partial body");
}

// #4865. N3096 §§6.5.16.1 and 6.7.2.1/20. Assignment uses the
// enclosing record type. No bound or element access is needed for the tail.
void flexible_record_assignment() {
  namespace ast = ycxx::ast;
  namespace ir = ycxx::ir;
  constexpr auto file = "/packet/copy.c";
  constexpr auto header = "/packet/packet.h";
  const std::string text =
      "#include \"packet.h\"\n"
      "int transfer(struct Packet *dst, const struct Packet *src) { *dst = *src; return 0; }\n";
  const std::string plain = "struct Packet { int id; unsigned char data[]; };\n";
  const std::string fixed = "struct Packet { int id; unsigned char data[12]; };\n";
  const std::string locked = "struct Packet { const int id; unsigned char data[]; };\n";
  const std::string observed = "struct Packet { volatile int id; unsigned char data[]; };\n";
  const auto inspect = [&](pl::Session& s, bool bounded) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto& records = s.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 1 || records.size() != 1 || records.front().fields.size() != 2)
      return false;
    auto& in = s.interners();
    const auto type = in.intern_type(ast::TClass{records.front().entity});
    const auto tail = records.front().fields.back();
    if (!in.types.is<ast::TArray>(tail)) return false;
    const auto array = in.types.get<ast::TArray>(tail);
    if ((array.bound != ast::ConstId::none) != bounded || (bounded && ast::int_bits(in, array.bound).lo != 12))
      return false;
    const auto& fn = unit.functions.front();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (stmts.size() != 2 || !tree.is<ast::ExprStmt>(stmts.front().id)) return false;
    const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
    if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto copy = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (copy.op != ast::AssignOp::trivial_class_copy || copy.info.category != ast::ValueCategory::prvalue ||
        copy.info.type != type || !tree.is<ast::ImplicitConversion>(copy.rhs.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(copy.rhs.id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != type ||
        !tree.is<ast::Unary>(read.operand.id) || !tree.is<ast::Unary>(copy.lhs.id)) return false;
    const auto src = tree.get<ast::Unary>(read.operand.id);
    const auto dst = tree.get<ast::Unary>(copy.lhs.id);
    if (src.op != ast::UnaryOp::deref || src.info.type != ast::with_cv(type, ast::Cv::const_) ||
        dst.op != ast::UnaryOp::deref || dst.info.type != type) return false;
    const auto& generated = s.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& nodes = generated.body->nodes;
    return std::ranges::count(nodes, ir::Op::copy, &ir::Node::op) == 1 &&
           std::ranges::count(nodes, ir::Op::ptr_add, &ir::Node::op) == 0;
  };

  pl::Session warm;
  source(warm, file, text);
  const auto edit = [&](const std::string& layout) {
    pl::Session cold;
    source(cold, file, text);
    for (auto* s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(pp::path_id(header), layout);
      const auto& front = s->get<pl::TuFront>(tu);
      const auto& native = s->get<pl::Tu>({tu});
      if (layout == locked || layout == observed) {
        const auto message = layout == locked ? "C structure assignment requires a modifiable destination"
                                              : "volatile C structure assignment is not supported";
        check(front.has_errors() && !native.object && front.messages.size() == 1 &&
              front.messages.front().text == message && front.messages.front().offset == text.find('=') &&
              front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
              front.messages.front().notes.front().source->file == header &&
              front.messages.front().notes.front().source->first.column == layout.find("id") + 1,
              "a qualified prefix member prevents the store and is identified in the header");
      } else {
        check(!front.has_errors() && native.object && inspect(*s, layout == fixed),
              "a typed record assignment uses one shared copy for either array form");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "changing only the tail bound agrees with a cold compile");
    return object;
  };
  const auto before = edit(plain);
  check(edit(fixed) != before, "a bounded array contributes its elements to the assignment");
  edit(locked);
  edit(observed);
  check(edit(plain) == before, "repair restores the original flexible prefix copy");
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
    block_enumerator_navigation();
    callback_storage_targets();
    callback_table_targets();
    enum_call_returning_guards();
    returning_guards_after_null_store();
    flexible_record_assignment();
    discarded_enum_calls();
    cpp_specialization_definition();
    resident_cases();
    automatic_storage();
    hosted_main_fallthrough();
    hosted_main_arguments();
    resident(argc == 2 ? std::optional{std::filesystem::path(argv[1])} : std::nullopt);
  }
  return ycxx::unit::result("pipeline.c23_while_assignment");
}
