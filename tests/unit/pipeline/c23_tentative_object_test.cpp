import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};

void source(pl::Session& session, std::string text, bool freestanding = false) {
  pp::Config config;
  config.freestanding = freestanding;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  session.set_source(tu, "tentative.c", std::move(text), "tentative.o", {}, std::move(config));
}

// N3096 §§5.1.2.1, 5.1.2.2.1. Reuse the same source and resident
// session when switching startup requirements in both directions.
void main_object() {
  pl::Session session;
  source(session, "extern int main;");
  const auto& declaration = session.get<pl::TuFront>(tu);
  const auto& empty = session.get<pl::Tu>({tu}).object;
  check(!declaration.has_errors() && declaration.declared.size() == 1 && empty && empty->symbols.empty(),
        "a hosted declaration alone supplies no data symbol at the entry point");
  for (const std::string text : {"int main;", "int main = 1;", "extern int main;\nint main = 1;"}) {
    const auto reject_hosted = [&] {
      source(session, text);
      const auto& front = session.get<pl::TuFront>(tu);
      check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == text.rfind("main") &&
            front.messages.front().text == "unsupported hosted C object definition of 'main'; startup requires a function" &&
            !session.get<pl::Tu>({tu}).object, text);
    };
    reject_hosted();
    source(session, text, true);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    check(!unit.front_failed && unit.variables.size() == 1 && unit.functions.empty() &&
          object && object->symbols.size() == 1 && object->symbols.front().name_view() == "main" &&
          object->symbols.front().defined(), "freestanding mode emits main as an ordinary data symbol");
    reject_hosted();
  }
}

// N3096 §§6.2.2, 6.9.2. Only definitions supply storage. Repeated
// tentative definitions in one translation unit describe a single object.
void tentative_definition() {
  const std::string only_extern = "extern int survey_count;\nextern int spare_count;\n";
  const std::string with_tentative = "extern int survey_count;\nint survey_count;\nextern int survey_count;\n"
                                     "signed int survey_count;\nextern int spare_count;\n";
  pl::Session warm;
  source(warm, only_extern);
  const auto& declaration = warm.get<pl::TuFront>(tu);
  const auto& empty = warm.get<pl::Tu>({tu}).object;
  check(!declaration.has_errors() && declaration.declared.size() == 2 && empty && empty->symbols.empty(),
        "extern declares two C objects without emitting either definition");
  if (declaration.declared.empty()) return;
  const auto survey = declaration.declared.front().first;
  source(warm, with_tentative);
  const auto& initialized = warm.get<pl::TuSema>(tu);
  const auto& object = warm.get<pl::Tu>({tu}).object;
  check(!initialized.has_errors() && initialized.unit.entities.size() == 2 &&
        initialized.unit.variables.size() == 1 && initialized.unit.variables.front().entity == survey &&
        initialized.unit.variables.front().init == ast::ConstId::none,
        "compatible repeats become one zero-initialized object and retain the original declaration identity");
  check(object && std::ranges::count_if(object->symbols, [](const auto& symbol) {
    return symbol.name_view() == "survey_count" && symbol.defined();
  }) == 1 && std::ranges::none_of(object->symbols, [](const auto& symbol) {
    return symbol.name_view() == "spare_count";
  }), "native emission defines one C-named object without emitting the unrelated extern");
  pl::Session cold;
  source(cold, with_tentative);
  const auto& cold_variable = cold.get<pl::TuSema>(tu).unit.variables;
  check(cold_variable.size() == 1 && cold_variable.front().entity == survey,
        "cold and resident semantic publication use the same C entity");
  source(warm, only_extern);
  const auto& reverted = warm.get<pl::TuFront>(tu);
  const auto& reverted_object = warm.get<pl::Tu>({tu}).object;
  check(!reverted.has_errors() && reverted.declared.size() == 2 && reverted.declared.front().first == survey &&
        reverted_object && reverted_object->symbols.empty(),
        "removing the tentatives removes the native definition and keeps the first declaration");
}

void initialized_definition() {
  const std::string decl = "extern int packet_limit;\n";
  const std::string tentative = "int packet_limit;\n";
  const std::string initial = "int packet_limit = -17;\n";
  const std::string zero = "int packet_limit = 0;\n";
  const auto combined = decl + tentative + initial + tentative + decl;
  pl::Session warm;
  source(warm, decl);
  const auto& before = warm.get<pl::TuFront>(tu);
  if (before.declared.size() != 1) {
    check(false, "the extern declaration publishes the object identity");
    return;
  }
  const auto entity = before.declared.front().first;
  source(warm, combined);
  const auto& sema = warm.get<pl::TuSema>(tu);
  const auto& variables = sema.unit.variables;
  auto& in = warm.interners();
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  check(!sema.has_errors() && variables.size() == 1 && sema.declared.size() == 1 &&
        sema.declared.front().first == entity && warm.byte_offset(tu, sema.declared.front().second) == 11 &&
        variables.front().entity == entity && variables.front().at &&
        warm.byte_offset(tu, *variables.front().at) == decl.size() + tentative.size() + 4 &&
        variables.front().init == ast::int_value(in, ast::x86_64_linux, int_type, -17),
        "tentatives before and after the initialized definition preserve its value and distinct declaration site");
  const auto actual = warm.get<pl::Tu>({tu}).object;
  if (actual && actual->symbols.size() == 1 && actual->symbols.front().section) {
    const auto& symbol = actual->symbols.front();
    const auto& section = actual->sections[*symbol.section];
    check(symbol.name_view() == "packet_limit" && symbol.offset == 0 && !section.is_zerofill() &&
          section.bytes == std::vector<std::uint8_t>{0xef, 0xff, 0xff, 0xff},
          "emit one C data symbol with the signed initializer's native representation");
  } else {
    check(false, "the initialized object is the single emitted definition");
  }

  source(warm, combined + "int packet_limit = 23;\n");
  const auto& duplicate = warm.get<pl::TuFront>(tu);
  check(duplicate.has_errors() && duplicate.messages.size() == 1 &&
        duplicate.messages.front().text == "redefinition of initialized C object" &&
        duplicate.messages.front().source && duplicate.messages.front().source->first.line == 6 &&
        duplicate.messages.front().source->first.column == 5 &&
        duplicate.messages.front().notes.size() == 1 && duplicate.messages.front().notes[0].source &&
        duplicate.messages.front().notes[0].source->first.line == 3 &&
        duplicate.messages.front().notes[0].source->first.column == 5 && !warm.get<pl::Tu>({tu}).object,
        "a duplicate points to the first initialized definition instead of earlier declaration-only and tentative sites");

  source(warm, zero + decl + tentative);
  const auto& zero_sema = warm.get<pl::TuSema>(tu);
  const auto zero_object = warm.get<pl::Tu>({tu}).object;
  check(!zero_sema.has_errors() && zero_sema.unit.variables.size() == 1 &&
        zero_sema.unit.variables.front().entity == entity &&
        zero_sema.unit.variables.front().init == ast::int_value(in, ast::x86_64_linux, int_type, 0) &&
        zero_object && zero_object->symbols.size() == 1 && zero_object->symbols.front().section &&
        zero_object->sections[*zero_object->symbols.front().section].is_zerofill(),
        "an explicit zero remains a semantic initializer and uses native zero-filled storage");
  source(warm, decl + tentative);
  const auto& reduced = warm.get<pl::TuSema>(tu);
  check(reduced.unit.variables.size() == 1 && reduced.unit.variables.front().entity == entity &&
        reduced.unit.variables.front().init == ast::ConstId::none && warm.get<pl::Tu>({tu}).object == zero_object,
        "removing the initializer restores the ordinary tentative definition and equivalent zero storage");
  source(warm, decl);
  const auto& empty = warm.get<pl::Tu>({tu}).object;
  check(empty && empty->symbols.empty(), "removing the last tentative leaves only the external declaration");
  source(warm, combined);
  pl::Session cold;
  source(cold, combined);
  check(actual && warm.get<pl::Tu>({tu}).object == actual && cold.get<pl::Tu>({tu}).object == actual,
        "restoring the initialized definition reproduces the cold native object");
}

// N3096 §§6.5.3.3 and 6.7.10. The rejections below include valid C
// outside the initial signed literal subset, not just invalid programs.
void initializer_subset() {
  pl::Session session;
  source(session, "extern signed int first = +0x1fL;\nint limit = -2147483648;\n");
  auto& in = session.interners();
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto& unit = session.get<pl::TuUnit>(tu);
  check(!unit.front_failed && unit.variables.size() == 2 &&
        unit.variables[0].init == ast::int_value(in, ast::x86_64_linux, int_type, 31) &&
        unit.variables[1].init == ast::int_value(in, ast::x86_64_linux, int_type, -2147483648LL),
        "evaluate the written unary sign after assigning the ordinary literal type, including INT_MIN");
  for (const auto& [text, token] : std::array{
           std::pair{"int packet_limit = 2147483648;", "2147483648"},
           std::pair{"int packet_limit = -2147483649;", "-"},
           std::pair{"int packet_limit = 0x80000000;", "0x80000000"},
           std::pair{"int packet_limit = 7U;", "7U"},
           std::pair{"int packet_limit = 7 + 3;", "+"},
           std::pair{"int packet_limit = (3);", "("},
           std::pair{"int packet_limit = {3};", "{"},
           std::pair{"static int packet_limit = 1;", "packet_limit"}}) {
    source(session, text);
    const auto& rejected = session.get<pl::TuFront>(tu);
    check(rejected.has_errors() && rejected.messages.size() == 1 &&
          rejected.messages.front().offset == std::string_view(text).find(token) &&
          !session.get<pl::Tu>({tu}).object, text);
  }
}

// N3096 §§6.2.3 and 6.7.8. The alias contributes no new object or
// distinct type. Its name still belongs to the ordinary namespace.
void aliased_object() {
  pl::Session session;
  const std::string text = "typedef int Counter;\nCounter count;\nextern int count;\n";
  source(session, text);
  const auto& sema = session.get<pl::TuSema>(tu);
  const auto& unit = sema.unit;
  const auto& object = session.get<pl::Tu>({tu}).object;
  check(!sema.has_errors() && unit.entities.size() == 1 && unit.entities.front().name == "count" &&
        unit.variables.size() == 1 && unit.variables.front().entity == unit.entities.front().id &&
        unit.variables.front().type == ast::builtin(session.interners(), ast::Builtin::int_) &&
        unit.variables.front().init == ast::ConstId::none && unit.variables.front().at &&
        session.byte_offset(tu, *unit.variables.front().at) == text.find("count") &&
        object && object->symbols.size() == 1 && object->symbols.front().name_view() == "count" &&
        object->symbols.front().defined(), "a tentative definition through an alias publishes one plain int object");
}

void ordinary_namespace_conflicts() {
  for (const std::string_view text : {
           "int count;\nint count(void);\n",
           "int count(void);\nint count;\n",
           "typedef int count;\nint count;\n",
           "int count;\ntypedef int count;\n"}) {
    pl::Session session;
    source(session, std::string(text));
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "C object and a different ordinary declaration use the same name" &&
          front.messages.front().source && front.messages.front().source->first.line == 2 &&
          front.messages.front().offset == text.rfind("count") &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes[0].source &&
          front.messages.front().notes[0].source->first.line == 1 && !session.get<pl::Tu>({tu}).object,
          text);
  }
}

// N3096 §§6.2.7 and 6.7.3. An intervening compatible tentative
// definition must not displace the first declaration in a diagnostic.
void incompatible_object_types() {
  constexpr std::string_view name = "quota";
  constexpr std::string_view first = "extern int quota;";
  const auto names_object = [&](const auto& span, unsigned line, std::string_view spelling) {
    const auto column = spelling.find(name) + 1;
    return span && span->first.line == line && span->end.line == line &&
           span->first.column == column && span->end.column == column + name.size();
  };
  pl::Session session;
  const auto prefix = std::format("{}\nsigned int quota;\n", first);
  source(session, prefix);
  const auto initial = session.get<pl::Tu>({tu}).object;
  check(initial && initial->symbols.size() == 1, "a compatible tentative definition supplies storage");
  for (const auto type : {"const int", "volatile int", "short", "long", "unsigned int"}) {
    const auto last = std::format("extern {} quota;", type);
    const auto text = prefix + last;
    source(session, text);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C object" &&
          front.messages.front().offset == text.rfind(name) && names_object(front.messages.front().source, 3, last) &&
          front.messages.front().notes.size() == 1 && names_object(front.messages.front().notes.front().source, 1, first) &&
          !session.get<pl::Tu>({tu}).object, text);
  }
  source(session, prefix);
  check(initial && session.get<pl::Tu>({tu}).object == initial, "removing the conflict restores the tentative object");
}

void source_order_of_definitions() {
  pl::Session warm;
  source(warm, "int front_count;\nint rear_count;\n");
  const auto& before = warm.get<pl::TuSema>(tu).unit.variables;
  if (before.size() != 2) {
    check(false, "two C tentative definitions are available for the source-order check");
    return;
  }
  const auto front = before[0].entity;
  const auto rear = before[1].entity;
  source(warm, "extern int rear_count;\nint front_count;\nint rear_count;\n");
  const auto& after = warm.get<pl::TuSema>(tu);
  check(after.declared.size() == 2 && after.declared[0].first == rear && after.declared[1].first == front,
        "an earlier extern controls the first declaration order");
  check(after.unit.variables.size() == 2 && after.unit.variables[0].entity == front &&
        after.unit.variables[1].entity == rear,
        "an earlier extern does not reorder C tentative definitions");
  source(warm, "int rear_count;\nint front_count = 7;\nint rear_count = 11;\n");
  const auto& initialized = warm.get<pl::TuSema>(tu).unit.variables;
  check(initialized.size() == 2 && initialized[0].entity == front && initialized[1].entity == rear,
        "an earlier tentative does not reorder explicit initialized definitions");
}

void mixed_declaration_order() {
  pl::Session session;
  source(session, "extern int shared;\nint provider(void) { return 5; }\nint after = 7;\nint shared = 11;\n");
  const auto& sema = session.get<pl::TuSema>(tu);
  const auto& unit = sema.unit;
  check(!sema.has_errors() && unit.entities.size() == 3 && unit.functions.size() == 1 && unit.variables.size() == 2 &&
        unit.entities[0].name == "shared" && unit.entities[1].name == "provider" && unit.entities[2].name == "after" &&
        unit.entities[0].lang == ast::LangLinkage::c && unit.entities[0].linkage == ast::Linkage::external &&
        unit.variables[0].entity == unit.entities[2].id && unit.variables[1].entity == unit.entities[0].id,
        "mixed first declarations stay in source order while data definitions follow their defining sites");
}

}  // namespace

int main() {
  main_object();
  tentative_definition();
  initialized_definition();
  initializer_subset();
  aliased_object();
  ordinary_namespace_conflicts();
  incompatible_object_types();
  source_order_of_definitions();
  mixed_declaration_order();
  return ycxx::unit::result("pipeline.c23_tentative_object");
}
