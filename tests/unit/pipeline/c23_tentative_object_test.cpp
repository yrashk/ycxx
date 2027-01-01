import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir;
import ycxx.ir.lower;
import ycxx.lex;
import ycxx.obj;
import ycxx.obj.elf;
import ycxx.obj.macho;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.sema;
import ycxx.trace;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace c23_tentative_object_test {

// #3595. Only a complete definition supplies a shape. Both ordinary
// aliases must be registered independently of the nominal tag.
struct PublishedTaggedAliasesProbe {
  using Key = pl::TuId;
  using Value = bool;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.shapes.classes.size() != 1 || front.declared.size() != 6) co_return false;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    const auto type = world.ins.intern_type(ast::TClass{front.shapes.classes.front().entity});
    for (std::size_t index = 4; index < 6; ++index) {
      const auto* alias = world.entities.find(front.declared[index].first);
      if (!alias || alias->kind != ycxx::sema::EntityKind::type_alias || alias->linkage != ast::Linkage::none ||
          world.ins.names.spelling(alias->name) != (index == 4 ? "Cell" : "View") ||
          !world.ins.same_type(alias->type, type)) co_return false;
    }
    co_return true;
  }
};

// #3641. Inspect the immutable targets in the active Session, adapting
// dcf6db691 and b93c0d4fb to include the derived pointer alias.
struct PublishedRecordAliasProbe {
  using Key = pl::TuId;
  using Value = bool;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors() || front.declared.size() < 3) co_return false;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    const auto tag = front.declared.front().first;
    const auto* record = world.entities.find(tag);
    if (!record || record->kind != ycxx::sema::EntityKind::class_) co_return false;
    auto& in = world.ins;
    const auto nominal = in.intern_type(ast::TClass{tag});
    const auto pointer = ast::pointer_to(in, in.qualified(nominal, ast::Cv::const_));
    unsigned aliases = 0;
    for (const auto& [id, at] : front.declared) {
      const auto* entry = world.entities.find(id);
      if (!entry || entry->kind != ycxx::sema::EntityKind::type_alias) continue;
      const auto name = in.names.spelling(entry->name);
      if (entry->linkage != ast::Linkage::none || entry->type != (name == "Handle" ? pointer : nominal))
        co_return false;
      ++aliases;
    }
    co_return aliases == 2;
  }
};

// #3794. Adapt 47ced24a6 to inspect both steps of a bare synonym
// chain in the active target world, including before tag completion.
struct RecordSynonymTargets {
  using Key = pl::TuId;
  using Value = std::vector<ast::QualType>;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors()) co_return Value{};
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    constexpr std::array names{"First", "Second", "Alias", "View"};
    Value result;
    for (const auto& [id, at] : front.declared) {
      const auto* entry = world.entities.find(id);
      if (!entry || entry->kind != ycxx::sema::EntityKind::type_alias) continue;
      if (result.size() == names.size() || world.ins.names.spelling(entry->name) != names[result.size()] ||
          entry->linkage != ast::Linkage::none) co_return Value{};
      result.push_back(world.ins.canonical(entry->type));
    }
    co_return result;
  }
};

// #3633. Query the ordinary enum shape even without an enumerator list.
struct FixedEnumLayoutProbe {
  using Key = pl::TuId;
  using Value = std::vector<std::uint64_t>;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    if (shapes.enums.size() != 1 || shapes.enums.front().layout_uncertain) co_return Value{};
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    const auto& shape = shapes.enums.front();
    auto& world = *pl::universe().world_for(*source.config.target);
    const auto* entity = world.entities.find(shape.entity);
    if (!entity || entity->kind != ycxx::sema::EntityKind::enum_ || entity->lang != ast::LangLinkage::c ||
        entity->linkage != ast::Linkage::none || world.ins.names.spelling(entity->name) != "Reading")
      co_return Value{};
    const auto type = world.ins.intern_type(ast::TEnum{shape.entity});
    if (world.ins.same_type(type, shape.underlying)) co_return Value{};
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    const auto size = layout.type(type);
    co_return Value{size.size, size.align};
  }
};

// #3838. Fixed enumerators have the nominal enum type even when the
// underlying byte values coincide with ordinary enum constants.
struct FixedEnumeratorTypes {
  using Key = pl::TuId;
  using Value = bool;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors() || front.shapes.enums.size() != 1 || front.declared.size() != 4) co_return false;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    const auto id = front.shapes.enums.front().entity;
    const auto nominal = world.ins.intern_type(ast::TEnum{id});
    for (const auto& declaration : front.declared | std::views::drop(2)) {
      const auto* member = world.entities.find(declaration.first);
      if (!member || member->kind != ycxx::sema::EntityKind::enumerator ||
          member->scope != id || member->type != nominal) co_return false;
    }
    co_return true;
  }
};

// #3834. Both aliases share the nominal enum layout, without introducing a second shape.
struct PublishedEnumAliasProbe {
  using Key = pl::TuId;
  using Value = bool;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    if (front.has_errors() || shapes.enums.size() != 1 || front.declared.size() != 5) co_return false;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    const auto& shape = shapes.enums.front();
    const auto type = world.ins.intern_type(ast::TEnum{shape.entity});
    for (std::size_t i = 1; i <= 2; ++i) {
      const auto* member = world.entities.find(front.declared[i].first);
      if (!member || member->kind != ycxx::sema::EntityKind::enumerator || member->scope != shape.entity ||
          member->type != ast::builtin(world.ins, ast::Builtin::int_)) co_return false;
    }
    constexpr std::array<std::string_view, 2> names{"Reading", "View"};
    for (std::size_t i = 0; i < names.size(); ++i) {
      const auto* alias = world.entities.find(front.declared[3 + i].first);
      if (!alias || alias->kind != ycxx::sema::EntityKind::type_alias || alias->lang != ast::LangLinkage::c ||
          alias->linkage != ast::Linkage::none || world.ins.names.spelling(alias->name) != names[i] ||
          !world.ins.same_type(alias->type, type)) co_return false;
    }
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    const auto size = layout.type(type);
    const auto integer = layout.type(ast::builtin(world.ins, ast::Builtin::int_));
    co_return !world.ins.same_type(type, shape.underlying) && size.size == integer.size && size.align == integer.align;
  }
};

// #3582. Read the entity table inside the active universe (811efcdbd).
struct PublishedEnumProbe {
  using Key = pl::TuId;
  using Value = bool;

  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors() || front.declared.size() != 3) co_return false;
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    if (shapes.enums.size() != 1 || shapes.enums.front().layout_uncertain) co_return false;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    const auto& target = *source.config.target;
    auto& world = *pl::universe().world_for(target);
    const auto id = shapes.enums.front().entity;
    const auto* enumeration = world.entities.find(id);
    if (!enumeration || enumeration->kind != ycxx::sema::EntityKind::enum_ || front.declared.front().first != id)
      co_return false;
    const auto integer = ast::builtin(world.ins, ast::Builtin::int_);
    for (const auto& declaration : front.declared | std::views::drop(1)) {
      const auto* member = world.entities.find(declaration.first);
      if (!member || member->kind != ycxx::sema::EntityKind::enumerator ||
          member->scope != id || member->type != integer)
        co_return false;
    }
    pl::QueryLayout layout(cx, shapes, index, target, source.config.compatibility);
    const auto size = layout.type(world.ins.intern_type(ast::TEnum{id}));
    co_return size.size == 4 && size.align == 4;
  }
};

struct PublishedPreviousMemberProbe {
  struct Publication {
    ast::EntityId entity;
    ast::QualType type;
    ast::Loc at;
    bool operator==(const Publication&) const = default;
  };
  using Key = pl::TuId;
  using Value = std::optional<Publication>;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors()) co_return std::nullopt;
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    auto& in = world.ins;
    for (const auto& [id, at] : front.declared) {
      const auto* member = world.entities.find(id);
      if (!member || member->kind != ycxx::sema::EntityKind::data_member ||
          in.names.spelling(member->name) != "previous")
        continue;
      const auto* scope = world.entities.find(member->scope);
      if (scope && scope->kind == ycxx::sema::EntityKind::class_ && in.names.spelling(scope->name) == "Node")
        co_return Publication{id, in.canonical(member->type), at};
    }
    co_return std::nullopt;
  }
};

// Read the declared tag or canonical alias through the active target's layout queries.
struct RecordLayoutProbe {
  using Key = pl::TuId;
  using Value = std::vector<std::uint64_t>;

  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors() || front.declared.empty()) co_return Value{};
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    const auto& target = *source.config.target;
    auto& world = *pl::universe().world_for(target);
    // The last record may depend on earlier completed tags (#3530).
    if (shapes.classes.empty()) co_return Value{};
    const auto& record = shapes.classes.back();
    // Forward and implicit pointee tags can precede the record or
    // interleave its members. Inspect the record's own declarations.
    std::vector<ast::EntityId> declarations;
    for (const auto& declaration : front.declared) {
      const auto id = declaration.first;
      const auto* entry = world.entities.find(id);
      if (!entry) co_return Value{};
      if (id == record.entity || (entry->kind == ycxx::sema::EntityKind::data_member && entry->scope == record.entity))
        declarations.push_back(id);
    }
    if (declarations.size() != record.fields.size() + 1 || declarations.front() != record.entity) co_return Value{};
    const auto* entity = world.entities.find(record.entity);
    if (!entity || entity->kind != ycxx::sema::EntityKind::class_) co_return Value{};
    const auto type = world.ins.intern_type(ast::TClass{record.entity});
    if (world.ins.names.spelling(entity->name).empty()) {
      const auto* alias = world.entities.find(front.declared.back().first);
      if (!alias || alias->kind != ycxx::sema::EntityKind::type_alias || world.ins.canonical(alias->type) != type)
        co_return Value{};
    }
    // Stable entity identities depend on the canonical field type. Only
    // the per-revision shape may retain a written synonym (#3526).
    for (std::size_t i = 0; i < record.fields.size(); ++i) {
      const auto* field = world.entities.find(declarations[i + 1]);
      if (!field || field->kind != ycxx::sema::EntityKind::data_member || field->scope != record.entity ||
          field->type != world.ins.canonical(record.fields[i])) co_return Value{};
    }
    pl::QueryLayout layout(cx, shapes, index, target, source.config.compatibility);
    co_return describe(layout, type, record.fields.size());
  }

  static Value describe(pl::QueryLayout& layout, ast::QualType type, std::size_t fields) {
    const auto size = layout.type(type);
    if (size.kind != ycxx::ir::TypeKind::record) return Value{};
    Value result{size.size, size.align};
    for (std::uint32_t i = 0; i != fields; ++i)
      result.push_back(layout.step(type, {ycxx::ir::Step::field, i}).offset);
    return result;
  }
};

// The Linux C++ controls also publish a target va_list record. Select
// the unique record with bit-fields independently of publication order.
const pl::ClassShape* only_bit_field_record(const pl::Shapes& shapes) {
  const pl::ClassShape* result = nullptr;
  for (const auto& shape : shapes.classes) {
    if (shape.bit_widths.empty() && shape.unnamed_bit_fields.empty()) continue;
    if (result) return nullptr;
    result = &shape;
  }
  return result;
}

struct RecordBitFieldProbe {
  using Key = pl::TuId;
  using Value = std::vector<std::array<std::uint64_t, 3>>;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto* record = only_bit_field_record(shapes);
    if (!record) co_return Value{};
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    const auto& shape = *record;
    const auto type = pl::universe().world_for(*source.config.target)->ins.intern_type(ast::TClass{shape.entity});
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    Value result;
    for (std::uint32_t member = 0; member < shape.fields.size(); ++member) {
      const auto field = layout.step(type, {ycxx::ir::Step::field, member});
      result.push_back({field.offset, field.bit_field.shift, field.bit_field.width});
    }
    co_return result;
  }
};

// #3648. Ask the shared layout engine for each completed child and
// its enclosing record; a parent layout alone can mask a bad child offset.
struct InlineRecordLayoutsProbe {
  using Key = pl::TuId;
  using Value = std::vector<RecordLayoutProbe::Value>;

  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    Value result;
    for (const auto& shape : shapes.classes) {
      const auto type = world.ins.intern_type(ast::TClass{shape.entity});
      result.push_back(RecordLayoutProbe::describe(layout, type, shape.fields.size()));
    }
    co_return result;
  }
};

// #3868 and #4420. The second element starts at the rounded size of
// the first, independently of the alignment of any following member.
struct RecordArrayStrideProbe {
  using Key = pl::TuId;
  using Value = std::uint64_t;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    if (shapes.classes.size() != 2 || shapes.classes.back().fields.size() != 3) co_return 0;
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    pl::QueryLayout layout(cx, shapes, index, *source.config.target, source.config.compatibility);
    co_return layout.step(shapes.classes.back().fields[1], {ycxx::ir::Step::elem, 1}).offset;
  }
};

}  // namespace c23_tentative_object_test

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

// N3096 §6.9.2/2,5 and N3220 §6.9.3/2,5. The first tentative
// declaration supplies storage only after all declarations have been seen.
void omitted_tentative_array(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const auto install = [&](pl::Session& session, std::string text, bool cpp = false) {
    pp::Config config;
    config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, cpp ? "tentative.cpp" : "tentative.c", std::move(text), "tentative.o", {}, config);
  };
  const std::string decl = "extern int stamps[];\n";
  const std::string definition = decl + "int stamps[];\n" + decl + "int stamps[];\n";
  pl::Session warm;
  auto& in = warm.interners();
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto incomplete = ast::array_of(in, target, int_type);
  const auto bound = ast::int_value(in, target, ast::builtin(in, target.size_type), 1);
  const auto complete = ast::array_of(in, target, int_type, bound);

  install(warm, decl);
  const auto& before = warm.get<pl::TuSema>(tu);
  if (before.has_errors() || before.unit.entities.size() != 1) {
    check(false, "publish the array declaration before a tentative definition exists");
    return;
  }
  const auto entity = before.unit.entities.front().id;
  const auto& empty = warm.get<pl::Tu>({tu}).object;
  check(before.unit.entities.front().type == incomplete && before.unit.variables.empty() &&
        empty && empty->symbols.empty(), "the incomplete extern array allocates no native storage");

  install(warm, definition);
  const auto& sema = warm.get<pl::TuSema>(tu);
  check(!sema.has_errors() && sema.declared.size() == 1 && sema.unit.entities.size() == 1 &&
        sema.unit.variables.size() == 1 && sema.unit.entities.front().id == entity &&
        sema.unit.entities.front().type == complete && sema.unit.entities.front().lang == ast::LangLinkage::c &&
        sema.unit.entities.front().linkage == ast::Linkage::external &&
        warm.byte_offset(tu, sema.declared.front().second) == decl.find("stamps"),
        "publish a completed array with its original identity, language linkage and declaration site");
  if (sema.unit.variables.size() == 1) {
    const auto& variable = sema.unit.variables.front();
    check(variable.entity == entity && variable.type == complete && variable.init == ast::ConstId::none &&
          variable.at && warm.byte_offset(tu, *variable.at) == decl.size() + 4,
          "publish a single zero-initialized array definition at the first tentative name");
  }

  const auto layout = [&](const obj::object& object) {
    if (object.symbols.size() != 1) return false;
    const auto& symbol = object.symbols.front();
    if (!symbol.section || *symbol.section >= object.sections.size()) return false;
    const auto& section = object.sections[*symbol.section];
    return symbol.name_view() == (elf ? "stamps" : "_stamps") && symbol.bind == obj::binding::global &&
           !symbol.weak && symbol.offset == 0 && section.is_zerofill() && section.zerofill_size == 4 &&
           section.align_log2 == 2;
  };
  const auto image = [&](pl::Session& session) -> std::optional<std::vector<std::uint8_t>> {
    const auto& object = session.get<pl::Tu>({tu}).object;
    // Mach-O has no per-symbol extent. Its lone allocation must occupy
    // precisely the four zero-fill bytes checked by layout.
    if (!object || !layout(*object) || (elf && object->symbols.front().object_size != 4)) return std::nullopt;
    if (!elf) return obj::macho::write_object(*object);
    auto bytes = obj::elf::write_object(*object);
    if (!bytes) return std::nullopt;
    return std::move(*bytes);
  };
  const auto initial = image(warm);
  if (!initial) {
    check(false, std::format("emit one aligned strong four-byte zero-fill array on {}", target.triple));
    return;
  }
  const auto decoded = elf ? obj::elf::read_object(*initial, "tentative.o")
                           : obj::macho::read_object(*initial, "tentative.o");
  check(decoded && layout(*decoded), "the serialized array retains its external name, section and alignment");

  const auto moved = "\n" + definition;
  install(warm, moved);
  const auto& relocated = warm.get<pl::TuSema>(tu);
  check(relocated.declared.size() == 1 && relocated.unit.variables.size() == 1 &&
        relocated.unit.variables.front().entity == entity && relocated.unit.variables.front().at &&
        warm.byte_offset(tu, relocated.declared.front().second) == moved.find("stamps") &&
        warm.byte_offset(tu, *relocated.unit.variables.front().at) == moved.find("stamps", 1 + decl.size()),
        "moving unchanged tokens relocates both array anchors without rebinding the name");

  const auto conflict = decl + "int stamps;\n";
  install(warm, conflict);
  const auto& error = warm.get<pl::TuFront>(tu);
  check(error.has_errors() && !error.messages.empty() && error.messages.front().offset == conflict.rfind("stamps") &&
        !warm.get<pl::Tu>({tu}).object, "a scalar conflict cannot retain the last good array object");

  install(warm, decl);
  const auto& reverted = warm.get<pl::TuSema>(tu);
  const auto& reverted_object = warm.get<pl::Tu>({tu}).object;
  check(!reverted.has_errors() && reverted.unit.entities.size() == 1 && reverted.unit.variables.empty() &&
        reverted.unit.entities.front().id == entity && reverted.unit.entities.front().type == incomplete &&
        reverted_object && reverted_object->symbols.empty(),
        "removing the tentative declarations removes storage and restores the incomplete type");

  // [dcl.array], [dcl.link]. The C++ declaration never defines a
  // tentative object. An explicit bound and initializer supply storage.
  install(warm, "extern \"C\" { extern int stamps[]; }", true);
  const auto& cpp_decl = warm.get<pl::Tu>({tu}).object;
  check(cpp_decl && cpp_decl->symbols.empty(), "an incomplete C-linkage declaration in C++ allocates nothing");
  install(warm, "extern \"C\" { int stamps[1] = {}; }", true);
  check(image(warm).has_value(), "explicit C++ array storage has the same target layout and C name");

  install(warm, definition);
  pl::Session cold;
  install(cold, definition);
  ycxx::trace::Live capture;
  cold.get<pl::Tu>({tu}, &capture);
  const auto events = capture.take();
  check(std::ranges::any_of(events, [](const ycxx::trace::Event& event) {
    return event.kind == "TuSema" && !event.running && event.span.file.ends_with("tentative.c") &&
           ycxx::trace::json_line(event).contains(R"("outcome":"executed")");
  }), "the completed C translation unit uses the normal semantic query and JSON source span");
  check(initial && image(warm) == initial && image(cold) == initial,
        "restoring the tentative definition reproduces the original object bytes in resident and cold sessions");
}

// N3096 §§6.2.7 and 6.9.2. Use the full composite extent even in
// Clang mode for an omitted tentative followed by a fixed extern (#3789).
void fixed_tentative_arrays(const ast::Target& target, ast::Compatibility mode) {
  const std::string extern_only = "extern int grid[3];\n";
  const std::string small = "int grid[];\n" + extern_only;
  const std::string large = "extern int grid[4];\nint grid[];\n";
  const std::string conflict = "extern int grid[];\nextern int grid[4];\nint grid[3];\n";
  pl::Session warm;
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    session.set_source(tu, "grid.c", text, "grid.o", {}, config);
  };
  const auto element_size = target[ast::Builtin::int_].size;
  const auto element_align = target[ast::Builtin::int_].align;
  const auto expect_type = [&](ast::Interners& in, std::uint64_t n) {
    return ast::array_of(in, target, ast::builtin(in, ast::Builtin::int_),
                         ast::int_value(in, target, ast::builtin(in, target.size_type), ast::Bits128{n, 0}));
  };

  install(warm, extern_only);
  const auto& first = warm.get<pl::TuSema>(tu);
  if (first.has_errors() || first.unit.entities.size() != 1) {
    check(false, "a complete extern array binds once");
    return;
  }
  const auto entity = warm.interners().entities.fp(first.unit.entities.front().id);
  const auto& no_storage = warm.get<pl::Tu>({tu}).object;
  check(first.unit.entities.front().type == expect_type(warm.interners(), 3) && first.unit.variables.empty() &&
        no_storage && no_storage->symbols.empty(), "a complete extern array reserves no storage");

  const auto inspect = [&](pl::Session& session, const std::string& text, std::uint64_t count, std::size_t def_site) {
    auto& in = session.interners();
    const auto type = expect_type(in, count);
    const auto& sema = session.get<pl::TuSema>(tu);
    if (sema.has_errors() || sema.declared.size() != 1 || sema.unit.entities.size() != 1 || sema.unit.variables.size() != 1) {
      check(false, "publish one composite array declaration and tentative definition");
      return;
    }
    const auto size = count * element_size;
    const bool amd64 = target.architecture == ast::Architecture::x86_64 && target.object_format == ast::ObjectFormat::elf;
    const std::uint32_t variable_alignment = amd64 && size >= 16 ? 16 : 0;
    const auto& declaration = sema.unit.entities.front();
    const auto& variable = sema.unit.variables.front();
    check(in.entities.fp(declaration.id) == entity && declaration.type == type && declaration.lang == ast::LangLinkage::c &&
          declaration.linkage == ast::Linkage::external && variable.entity == declaration.id && variable.type == type &&
          session.byte_offset(tu, sema.declared.front().second) == text.find("grid") &&
          variable.at && session.byte_offset(tu, *variable.at) == def_site &&
          variable.init == ast::ConstId::none && variable.align == 0,
          "the shared variable uses the composite extent and retains its first declaration and definition anchors");
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (!object || object->symbols.size() != 1 || !object->symbols.front().section) {
      check(false, "emit a single defined array symbol");
      return;
    }
    const auto& symbol = object->symbols.front();
    const auto& section = object->sections[*symbol.section];
    const auto align = std::max<std::uint32_t>(element_align, variable_alignment);
    // Darwin adds the platform underscore to C symbols.
    const auto name = target.object_format == ast::ObjectFormat::macho ? "_grid" : "grid";
    check(symbol.name_view() == name && symbol.bind == ycxx::obj::binding::global && !symbol.weak &&
          symbol.offset == 0 && (target.object_format != ast::ObjectFormat::elf || symbol.object_size == size) &&
          section.is_zerofill() && section.zerofill_size == size && (std::uint32_t{1} << section.align_log2) == align,
          "the target writer's zero-fill section has the requested extent and ABI alignment");
  };

  install(warm, small);
  inspect(warm, small, 3, small.find("grid"));
  const auto original = warm.get<pl::Tu>({tu}).object;
  // AMD64 psABI §3.1.2 requires 16-byte alignment at the threshold.
  // The 20-byte object must not acquire trailing bytes in its extent.
  for (const auto n : {4u, 5u, 32u}) {
    const auto text = std::format("int grid[];\nextern int grid[{}];\n", n);
    install(warm, text);
    inspect(warm, text, n, text.find("grid"));
    pl::Session fresh;
    install(fresh, text);
    check(warm.get<pl::Tu>({tu}).object == fresh.get<pl::Tu>({tu}).object, text);
  }
  install(warm, large);
  inspect(warm, large, 4, large.rfind("grid"));
  pl::Session cold;
  install(cold, large);
  inspect(cold, large, 4, large.rfind("grid"));
  const auto changed = warm.get<pl::Tu>({tu}).object;
  check(original && changed && original != changed && changed == cold.get<pl::Tu>({tu}).object,
        "the changed bound and reversed declaration order agree with the cold native object");

  install(warm, conflict);
  const auto& failed = warm.get<pl::TuFront>(tu);
  check(failed.has_errors() && failed.messages.size() == 1 && !warm.get<pl::Tu>({tu}).object &&
        failed.messages.front().source && failed.messages.front().source->first.line == 3 &&
        failed.messages.front().notes.size() == 1 && failed.messages.front().notes.front().source &&
        failed.messages.front().notes.front().source->first.line == 2,
        "a conflicting bound diagnoses the later declaration and points to the earlier complete bound");

  // Multiple tentative groups share the zero-fill section. Use odd
  // extents to expose both overlap and lost inter-object padding (#4120).
  const std::string several =
      "int grid[]; extern int grid[65537]; extern int absent[65537];\n"
      "int samples[65537]; int samples[]; extern int tail[65537]; int tail[];\n";
  install(warm, several);
  const auto& many = warm.get<pl::Tu>({tu});
  check(many.object && many.object->symbols.size() == 3, several);
  if (many.object && many.object->symbols.size() == 3) {
    const auto& object = *many.object;
    constexpr std::uint64_t extent = 65537 * 4;
    const auto alignment = target.architecture == ast::Architecture::x86_64 ? 16u : 4u;
    const auto stride = (extent + alignment - 1) / alignment * alignment;
    std::vector<std::uint64_t> offsets;
    const auto section = object.symbols.front().section;
    for (const auto name : {"grid", "samples", "tail"}) {
      const auto spelling = target.object_format == ast::ObjectFormat::macho ? std::format("_{}", name) : std::string(name);
      const auto sym = std::ranges::find(object.symbols, std::string_view(spelling), &ycxx::obj::symbol::name_view);
      check(sym != object.symbols.end() && sym->section == section && !sym->weak &&
            (target.object_format != ast::ObjectFormat::elf || sym->object_size == extent), name);
      if (sym != object.symbols.end()) offsets.push_back(sym->offset);
    }
    std::ranges::sort(offsets);
    check(section && offsets == std::vector<std::uint64_t>{0, stride, 2 * stride} &&
          object.sections[*section].is_zerofill() && object.sections[*section].bytes.empty() &&
          object.sections[*section].zerofill_size == 2 * stride + extent,
          "the three completed definitions occupy distinct aligned ranges without payload or trailing padding");
  }

  // Type formation succeeds here. The 256 MiB native data budget
  // applies only when the group supplies a definition.
  const std::string oversized = "extern int grid[67108865];\n";
  install(warm, oversized);
  const auto& only_declared = warm.get<pl::Tu>({tu});
  check(only_declared.object && only_declared.object->symbols.empty(),
        "a declaration does not materialize the oversized array");
  const auto too_large = oversized + "int grid[];\n";
  install(warm, too_large);
  const auto& limited = warm.get<pl::Tu>({tu});
  check(!limited.object && limited.errors.size() == 1 && limited.errors.front().at &&
        warm.byte_offset(tu, *limited.errors.front().at) == too_large.rfind("grid") &&
        limited.errors.front().message.contains("a static object larger than 256 MiB"),
        "the inherited extent trips the static size guard at the tentative definition");

  install(warm, extern_only);
  const auto& reverted = warm.get<pl::Tu>({tu}).object;
  check(reverted && reverted->symbols.empty(), "removing the tentative definition removes storage");
  install(warm, small);
  check(original && warm.get<pl::Tu>({tu}).object == original,
        "restoring the declarations recovers the original object geometry");
}

// N3096 §§6.2.7, 6.7.10 and 6.9.2. Only a prior bound can complete
// an array at the point of empty initialization (#3828).
void empty_integer_array_initializer(const ast::Target& target, ast::Compatibility mode) {
  const std::string forward = "extern unsigned int berth[4];\n";
  const std::string tentative = "unsigned int berth[];\n";
  const std::string definition = "unsigned int berth[] = {};\n";
  const auto full = forward + tentative + definition;
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &target;
    session.set_source(tu, "berth.c", text, "berth.o", {}, config);
  };
  pl::Session warm;
  install(warm, forward);
  const auto& first = warm.get<pl::TuSema>(tu);
  if (first.has_errors() || first.unit.entities.size() != 1 || !first.unit.variables.empty()) {
    check(false, "the complete unsigned extern declaration publishes a type without storage");
    return;
  }
  auto& in = warm.interners();
  const auto entity = in.entities.fp(first.unit.entities.front().id);
  const auto complete = first.unit.entities.front().type;
  check(complete == ast::array_of(in, target, ast::builtin(in, ast::Builtin::unsigned_int),
                                 ast::int_value(in, target, ast::builtin(in, target.size_type), 4)),
        "the prior declaration establishes an array of four unsigned ints");
  install(warm, full);
  const auto& initialized = warm.get<pl::TuSema>(tu);
  const bool present = !initialized.has_errors() && initialized.unit.entities.size() == 1 &&
                       initialized.unit.variables.size() == 1;
  check(present, "one explicit empty definition reuses the compatible earlier array bound");
  if (!present) return;
  const bool amd64 = target.architecture == ast::Architecture::x86_64 && target.object_format == ast::ObjectFormat::elf;
  const auto& variable = initialized.unit.variables.front();
  check(in.entities.fp(variable.entity) == entity && variable.type == complete &&
        variable.init == ast::ConstId::none && variable.align == 0 && variable.at &&
        warm.byte_offset(tu, *variable.at) == full.rfind("berth"),
        "anchor the zero-filled variable at the explicit definition");
  const auto object = warm.get<pl::Tu>({tu}).object;
  if (!object || object->symbols.size() != 1 || !object->symbols.front().section) {
    check(false, "emit a single global zero-initialized array");
    return;
  }
  const auto& symbol = object->symbols.front();
  const auto& section = object->sections[*symbol.section];
  const auto size = 4u * target[ast::Builtin::unsigned_int].size;
  const auto align = amd64 ? 16u : target[ast::Builtin::unsigned_int].align;
  check(symbol.bind == ycxx::obj::binding::global && !symbol.weak && symbol.offset == 0 &&
        (target.object_format != ast::ObjectFormat::elf || symbol.object_size == size) &&
        section.is_zerofill() && section.bytes.empty() && section.zerofill_size == size &&
        (std::uint32_t{1} << section.align_log2) == align,
        "emit the full array extent in writable zero-fill storage");
  pl::Session cold;
  install(cold, full);
  check(cold.get<pl::Tu>({tu}).object == object, "cold compilation produces the same zero-fill array object");

  install(warm, tentative + definition + forward);
  const auto& failed = warm.get<pl::TuFront>(tu);
  check(failed.has_errors() && failed.messages.size() == 1 && failed.messages.front().source &&
        failed.messages.front().source->first.line == 2 &&
        failed.messages.front().text == "an incomplete C array cannot have an empty initializer" &&
        failed.messages.front().source->first.column == definition.find('{') + 1 && !warm.get<pl::Tu>({tu}).object,
        "a later complete bound cannot repair the incomplete array at its initializer");
  // N3096 §§6.5.3.4, 6.6 and 6.7.6.2 (#4198). A bound edit changes
  // the canonical type and storage size without replacing the external name.
  const auto computed = [&](const std::string& text, unsigned count) {
    const auto inspect = [&](pl::Session& session) -> std::optional<ast::Fp128> {
      install(session, text);
      const auto& sema = session.get<pl::TuSema>(tu);
      if (sema.has_errors() || sema.unit.variables.size() != 1) return std::nullopt;
      auto& ins = session.interners();
      const auto& array = sema.unit.variables.front();
      const auto expected = ast::array_of(ins, target, ast::builtin(ins, ast::Builtin::unsigned_int),
                                          ast::int_value(ins, target, target.size_type, count));
      if (array.type != expected || ins.entities.fp(array.entity) != entity ||
          array.init != ast::ConstId::none || !array.at ||
          session.byte_offset(tu, *array.at) != text.rfind("berth")) return std::nullopt;
      return ins.types.fp(array.type);
    };
    pl::Session fresh;
    const auto resident = inspect(warm);
    const auto baseline = inspect(fresh);
    const auto emitted = warm.get<pl::Tu>({tu}).object;
    const auto bytes = count * target[ast::Builtin::unsigned_int].size;
    check(resident && resident == baseline && emitted && emitted == fresh.get<pl::Tu>({tu}).object &&
          emitted->symbols.size() == 1 && emitted->symbols.front().section &&
          emitted->sections[*emitted->symbols.front().section].zerofill_size == bytes,
          text);
    return emitted;
  };
  const std::string computed_bound = "unsigned int berth[1 + 1] = {};\n";
  const auto pair = computed(computed_bound, 2);
  const auto edited = computed("unsigned int berth[1 + 3] = {};\n", 4);
  check(pair && pair != object && edited == object,
        "a computed bound crossing the AMD64 alignment threshold matches the literal definition");
  check(computed("extern unsigned int width, berth[sizeof width];\n" + definition, 4) == object,
        "sizeof sees an earlier comma declarator and supplies the bound for a later empty definition");
  const auto reject = [&](std::string_view bound, std::string_view diagnostic) {
    const auto text = std::format("unsigned int berth[{}] = {{}};\n", bound);
    install(warm, text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 && front.messages.front().source &&
          front.messages.front().source->first.column == text.find('[') + 2 &&
          front.messages.front().text == diagnostic && !warm.get<pl::Tu>({tu}).object, text);
  };
  reject("2 - 2", "a C array bound must be positive");
  reject("1 - 2", "a C array bound must be positive");
  reject("1.5", "C object array bound requires a supported integer constant expression");
  check(computed(computed_bound, 2) == pair && pair, "repair restores the computed extent and emitted object");

  const auto oversized = "extern unsigned int berth[67108865];\n" + definition;
  install(warm, oversized);
  const auto& limited = warm.get<pl::Tu>({tu});
  check(!limited.object && limited.errors.size() == 1 && limited.errors.front().at &&
        warm.byte_offset(tu, *limited.errors.front().at) == oversized.rfind("berth") &&
        limited.errors.front().message.contains("a static object larger than 256 MiB"),
        "the explicit definition inherits the oversized bound and the static object limit");
  install(warm, full);
  check(warm.get<pl::Tu>({tu}).object == object, "restoring the prior complete bound restores the original object");
}

// N3096 §§6.2.2, 6.2.7, 6.7.10 and 6.9.2 (#4200, #4235). Complete an unknown
// bound at the initializer, before composing any later declaration.
void inferred_array_initializer(const ast::Target& target, ast::Compatibility mode, ast::Builtin kind,
                                bool internal) {
  constexpr pl::TuId sibling{1};
  const std::string type = kind == ast::Builtin::int_ ? "int" : "unsigned int";
  const auto declaration = "extern " + type + " samples[];\n";
  const auto prefix = (internal ? "static " : declaration) + type;
  const auto small = prefix + " samples[] = {-1, +17, 0,};\n" + (internal ? declaration : "");
  const auto large = prefix + " samples[] = {-1, +17, 0, 0x12345678};\n";
  const auto install = [&](pl::Session& session, const std::string& text, pl::TuId id = tu) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(id, id == tu ? "/c23-samples/samples.c" : "/c23-samples/peer.c", text,
                       id == tu ? "samples.o" : "peer.o", {}, config);
  };
  struct Snapshot {
    ast::Fp128 entity, type, value;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session, const std::string& text, unsigned count, pl::TuId id)
      -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (sema.has_errors() || sema.unit.variables.size() != 1 || sema.unit.entities.size() != 1 ||
        !native.errors.empty() || !native.object || native.object->symbols.size() != 1) return std::nullopt;
    auto& in = session.interners();
    const auto& variable = sema.unit.variables.front();
    const auto& entity = sema.unit.entities.front();
    const auto expected = ast::array_of(in, target, ast::builtin(in, kind),
                                        ast::int_value(in, target, target.size_type, count));
    if (entity.type != expected || variable.type != expected || entity.id != variable.entity ||
        entity.linkage != (internal ? ast::Linkage::internal : ast::Linkage::external) ||
        !variable.at || session.byte_offset(id, *variable.at) != text.rfind("samples", text.find('=')) ||
        variable.init == ast::ConstId::none || !in.values.is<ast::VAggregate>(variable.init))
      return std::nullopt;
    const auto aggregate = in.values.get<ast::VAggregate>(variable.init);
    if (aggregate.type != expected || in.seqs.size(aggregate.elems) != count) return std::nullopt;
    const auto& symbol = native.object->symbols.front();
    const bool elf = target.object_format == ast::ObjectFormat::elf;
    if (symbol.name_view() != (elf ? "samples" : "_samples") || symbol.weak ||
        symbol.bind != (internal ? ycxx::obj::binding::local : ycxx::obj::binding::global) ||
        !symbol.section || *symbol.section >= native.object->sections.size() || symbol.offset != 0 ||
        (elf && symbol.object_size != 4 * count)) return std::nullopt;
    const auto& data = native.object->sections[*symbol.section];
    // All three native targets use little-endian 32-bit int and unsigned int.
    std::vector<std::uint8_t> bytes{255, 255, 255, 255, 17, 0, 0, 0, 0, 0, 0, 0};
    if (count == 2) bytes.resize(8);
    if (count == 4) bytes.insert(bytes.end(), {0x78, 0x56, 0x34, 0x12});
    if (data.segment != "__DATA" || data.name != "__data" || data.bytes != bytes || data.is_zerofill())
      return std::nullopt;
    return Snapshot{in.entities.fp(variable.entity), in.types.fp(expected), in.values.fp(variable.init), *native.object};
  };

  const auto inspect = [&](pl::Session& session, const std::string& text, unsigned count, pl::TuId id = tu) {
    install(session, text, id);
    return snapshot(session, text, count, id);
  };

  pl::Session warm;
  const auto first = inspect(warm, small, 3);
  check(first.has_value(), "a trailing comma contributes no extra element to the inferred extent");
  const auto peer = internal ? inspect(warm, small, 3, sibling) : std::nullopt;
  if (internal)
    check(first && peer && first->entity != peer->entity && first->type == peer->type,
          "a following extern keeps the inferred array local to each translation unit");
  const auto edited = inspect(warm, large, 4);
  pl::Session cold;
  check(first && edited && first->entity == edited->entity && first->type != edited->type &&
        first->value != edited->value && edited == inspect(cold, large, 4),
        "growing the list preserves identity and matches the cold type, aggregate and object");
  // N3096 §6.7.10 (#4333). A braced scalar is still one array element.
  const auto braced = prefix + " samples[] = {[2] = {}, {0x12345678,}, [0] = {-1}, {+17}};\n";
  check(edited && inspect(warm, braced, 4) == edited,
        "empty and singleton leaves preserve the inferred high-water bound and converted aggregate");
  const auto fixed = (internal ? "static " : "extern ") + type + " samples[3];\n";
  const auto padded = fixed + (internal ? "extern " : "") + type + " samples[] = {-1, +17};\n";
  check(inspect(warm, padded, 3) == first && first, "a prior complete bound takes precedence and supplies a zero tail");

  if (internal) {
    install(warm, fixed);
    const auto zero = warm.get<pl::Tu>({tu}).object;
    if (!zero || zero->symbols.size() != 1 || !zero->symbols.front().section ||
        *zero->symbols.front().section >= zero->sections.size()) {
      check(false, "the internal tentative array emits one definition");
    } else {
      const auto& symbol = zero->symbols.front();
      const auto& section = zero->sections[*symbol.section];
      check(symbol.bind == ycxx::obj::binding::local && section.is_zerofill() &&
            section.bytes.empty() && section.zerofill_size == 12,
            "removing the definition restores compact local zero storage");
      install(warm, fixed + "extern " + type + " samples[] = {};\n");
      check(warm.get<pl::Tu>({tu}).object == zero,
            "an empty definition inherits the bound and internal linkage");
    }
  }
  const auto conflict = large + "extern " + type + " samples[3];\n";
  install(warm, conflict);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().offset == conflict.rfind("samples") &&
        bad.messages.front().text == "incompatible declarations of C object" &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->first.line == (internal ? 1u : 2u) && !warm.get<pl::Tu>({tu}).object,
        "the later conflict points to the definition that supplied the first complete bound");
  if (internal)
    check(peer && warm.get<pl::Tu>({sibling}).object == peer->object,
          "the sibling keeps its own original data despite the failed edit");
  check(inspect(warm, small, 3) == first && first, "repair restores the original inferred bound and native bytes");

  // N3096 §§6.2.7, 6.7.6.2, 6.7.8 and 6.7.10 (#4255). Only the
  // included typedef changes. No array suffix occurs on the definition.
  const auto aliased = std::string("#include \"row.h\"\n") + (internal ? "static " : "") +
                       "Row samples = {-1, +17};\n" + declaration;
  const auto bound = [&](pl::Session& session, unsigned n) {
    session.db().set<pp::FileContent>(pp::path_id("/c23-samples/row.h"),
                                     std::format("typedef {} Row[{}];\n", type, n));
  };
  install(warm, aliased);
  bound(warm, 3);
  check(first && snapshot(warm, aliased, 3, tu) == first,
        "a fixed typedef and an inferred array produce identical storage, type and identity");
  bound(warm, 2);
  const auto shorter = snapshot(warm, aliased, 2, tu);
  pl::Session fresh;
  install(fresh, aliased);
  bound(fresh, 2);
  check(first && shorter && first->entity == shorter->entity && first->type != shorter->type &&
        shorter == snapshot(fresh, aliased, 2, tu),
        "a header-only edit removes the zero tail and matches the cold aggregate and object");
  bound(warm, 1);
  const auto& excess = warm.get<pl::TuFront>(tu);
  check(excess.has_errors() && excess.messages.size() == 1 &&
        excess.messages.front().text == "excess elements in C array initializer" &&
        excess.messages.front().offset == aliased.find("+17") && !warm.get<pl::Tu>({tu}).object,
        "shrinking the typedef below the initializer count diagnoses the first excess element");
  bound(warm, 3);
  check(first && snapshot(warm, aliased, 3, tu) == first,
        "repairing the header alone restores the original array and native storage");

  // N3096 §§6.7 and 6.7.8 (#4388). Introduce two synonyms without
  // touching the definition. Only the first declaration supplies a bound.
  const auto chain = [&](pl::Session& session, unsigned n, std::string_view extra = {}) {
    session.db().set<pp::FileContent>(pp::path_id("/c23-samples/row.h"),
        std::format("typedef {} Base[{}];\ntypedef Base Pair;\ntypedef Pair Row;\n{}", type, n, extra));
    return snapshot(session, aliased, n, tu);
  };
  check(first && chain(warm, 3) == first,
        "adding synonyms preserves the entity, definition site, canonical array, aggregate and bytes");
  pl::Session chained;
  install(chained, aliased);
  check(shorter && chain(warm, 2) == shorter && chain(chained, 2) == shorter,
        "editing the first bound updates the final alias exactly as in a direct cold declaration");
  const auto redeclaration = "typedef " + type + " Row[4];\n";
  check(!chain(warm, 2, redeclaration), "a different bound cannot redefine the final typedef");
  const auto& conflict_alias = warm.get<pl::TuFront>(tu);
  check(conflict_alias.has_errors() && conflict_alias.messages.size() == 1 &&
        conflict_alias.messages.front().where.ends_with(std::format("row.h:4:{}", redeclaration.find("Row") + 1)) &&
        !warm.get<pl::Tu>({tu}).object,
        "the conflicting alias diagnoses the later name and invalidates the consumer");
  check(first && chain(warm, 3) == first, "repairing the chain restores the original object and metadata");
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

// N3096 §§6.3.1.3, 6.5.3.3 and 6.7.10. The supported targets
// use low bits for conversions to an unrepresentable signed value.
void initializer_conversions() {
  pl::Session session;
  source(session, "extern signed int first = +0x1fL;\nint limit = -2147483648;\n");
  auto& in = session.interners();
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto& unit = session.get<pl::TuUnit>(tu);
  check(!unit.front_failed && unit.variables.size() == 2 &&
        unit.variables[0].init == ast::int_value(in, ast::x86_64_linux, int_type, 31) &&
        unit.variables[1].init == ast::int_value(in, ast::x86_64_linux, int_type, -2147483648LL),
        "evaluate the written unary sign after assigning the ordinary literal type, including INT_MIN");
  for (const auto& [text, value] : std::array{
           std::pair{"int packet_limit = 2147483648;", -2147483648LL},
           std::pair{"int packet_limit = -2147483649;", 2147483647LL},
           std::pair{"int packet_limit = 0x80000000;", -2147483648LL},
           std::pair{"int packet_limit = 7U;", 7LL},
           std::pair{"int packet_limit = 7 + 3;", 10LL},
           std::pair{"int packet_limit = (3);", 3LL},
           std::pair{"static int packet_limit = 1U;", 1LL}}) {
    source(session, text);
    const auto& current = session.get<pl::TuUnit>(tu);
    check(!current.front_failed && current.variables.size() == 1 &&
          current.variables.front().init == ast::int_value(in, ast::x86_64_linux, int_type, value) &&
          session.get<pl::Tu>({tu}).object, text);
  }
}

// N3096 §§6.2.2, 6.2.8, 6.3.1.2–3, 6.7.10 and 6.9.2. Check the initializer bytes
// independently of the frontend's interned constant representation.
void initialized_object_layout() {
  namespace obj = ycxx::obj;
  using S = obj::standard_section;
  struct Case {
    std::string_view text;
    S section;
    bool local;
    std::vector<std::uint8_t> bytes;
    std::size_t element_size = 0;
  };
  const std::array cases{
      // #4239. Convert before narrowing bool, and retain all eight bytes of
      // each wide element even when a prior declaration supplies the bound.
      Case{"typedef bool Flag; static Flag x[] = {256, 0, -1};", S::data, true, {1, 0, 1}, 1},
      Case{"unsigned short x[] = {0x12345U, -2, 0};", S::data, false, {69, 35, 254, 255, 0, 0}, 2},
      Case{"static short x[3] = {-2, 257};", S::data, true, {254, 255, 1, 1, 0, 0}, 2},
      Case{"extern unsigned long x[3]; typedef unsigned long Word; Word x[] = {0x8070605040302010UL, -1};",
           S::data, false, {16, 32, 48, 64, 80, 96, 112, 128, 255, 255, 255, 255, 255, 255, 255, 255,
                            0, 0, 0, 0, 0, 0, 0, 0}, 8},
      Case{"static long long x[] = {-4294967297LL, 4294967296LL};", S::data, true,
           {255, 255, 255, 255, 254, 255, 255, 255, 0, 0, 0, 0, 1, 0, 0, 0}, 8},
      Case{"unsigned long long x[3] = {};", S::bss, false, std::vector<std::uint8_t>(24), 8},
      // #4301. Static const arrays retain their local read-only storage.
      Case{"static const int x[] = {3, -2};", S::rodata, true, {3, 0, 0, 0, 254, 255, 255, 255}, 4},
      Case{"static const unsigned long long x[] = {0x8070605040302010ULL, -1};", S::rodata, true,
           {16, 32, 48, 64, 80, 96, 112, 128, 255, 255, 255, 255, 255, 255, 255, 255}, 8},
      Case{"static const int x[3]; static const int x[] = {};", S::rodata, true, std::vector<std::uint8_t>(12), 4},
      // N3096 §§6.2.2, 6.7.3 and 6.7.10 (#4358). A plain const
      // definition has the same read-only bytes and an external symbol.
      Case{"const int x[] = {3, -2};", S::rodata, false, {3, 0, 0, 0, 254, 255, 255, 255}, 4},
      Case{"const unsigned short x[3];", S::rodata, false, std::vector<std::uint8_t>(6), 2},
      Case{"typedef const int Word; Word x[];", S::rodata, false, std::vector<std::uint8_t>(4), 4},
      Case{"extern const unsigned short x[3]; const unsigned short x[] = {[1] = 0x1234};",
           S::rodata, false, {0, 0, 52, 18, 0, 0}, 2},
      // #4261. Only qualification of the pointer itself makes its storage read-only.
      Case{"int *const x; extern int *const x;", S::rodata, false, std::vector<std::uint8_t>(8)},
      Case{"typedef void *Handle; static const Handle x;", S::rodata, true, std::vector<std::uint8_t>(8)},
      Case{"const unsigned char x = 511;", S::rodata, false, {255}},
      Case{"const int x; extern const int x;", S::rodata, false, {0, 0, 0, 0}},
      Case{"static const short x; extern const short x = -2;", S::rodata, true, {254, 255}},
      Case{"static bool x = 256;", S::data, true, {1}},
      Case{"unsigned short x = {};", S::bss, false, {0, 0}},
      Case{"unsigned x = -3;", S::data, false, {253, 255, 255, 255}},
      Case{"const unsigned long long x = (1ULL << 63) | 0x1234U;", S::rodata, false, {52, 18, 0, 0, 0, 0, 0, 128}}};
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session session;
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = target;
    for (const auto& [text, kind, local, bytes, element_size] : cases) {
      const auto description = std::format("{}: {}", target->triple, text);
      session.set_source(tu, "value.c", std::string(text), "value.o", {}, config);
      const auto& native = session.get<pl::Tu>({tu}).object;
      check(native && native->symbols.size() == 1 && native->symbols.front().section, description);
      if (!native || native->symbols.size() != 1 || !native->symbols.front().section) continue;
      const auto& symbol = native->symbols.front();
      const auto& section = native->sections[*symbol.section];
      const auto expected = obj::section::standard(kind);
      auto align = element_size ? element_size : bytes.size();
      if (element_size && bytes.size() >= 16 && target == &ast::x86_64_linux) align = 16;
      check(symbol.name_view() == (target == &ast::aarch64_darwin ? "_x" : "x") &&
            symbol.bind == (local ? obj::binding::local : obj::binding::global) && symbol.offset == 0 &&
            section.segment == expected.segment && section.name == expected.name &&
            section.size() == bytes.size() && section.align_log2 == std::countr_zero(align) &&
            (target->object_format != ast::ObjectFormat::elf || symbol.object_size == bytes.size()) &&
            (kind == S::bss ? section.is_zerofill() : section.bytes == bytes), description);
    }
  }
}

// C §6.2.2 and C++ [basic.link]. Taking the address requires storage
// in both languages. Only C gives this plain const object external linkage.
void const_linkage() {
  using enum ycxx::lex::SourceStandard;
  pl::Session warm;
  for (const auto standard : {c23, cxx26, c23}) {
    pp::Config config;
    config.standard = standard;
    config.target = &ast::x86_64_linux;
    warm.set_source(tu, "constant.h", "const int limit = 7 * 6; const int *address(void) { return &limit; }",
                    "constant.o", {}, config);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    const auto item = std::ranges::find(unit.entities, std::string_view("limit"), &pl::Entity::name);
    const auto& native = warm.get<pl::Tu>({tu}).object;
    check(item != unit.entities.end() &&
          item->linkage == (standard == c23 ? ast::Linkage::external : ast::Linkage::internal) &&
          native && std::ranges::any_of(native->symbols, [&](const auto& symbol) {
            return symbol.defined() && symbol.name_view().contains("limit") &&
                   symbol.bind == (standard == c23 ? ycxx::obj::binding::global : ycxx::obj::binding::local);
          }), "a language-only edit changes the const object's linkage");
  }
}

// N3096 §§6.5.7 and 6.6. Keep all inputs except compatibility fixed
// across the first edits, then select an invalid and a skipped operation.
void resident_initializers() {
  using enum ast::Compatibility;
  const auto probe = [](pl::Session& session, ast::Compatibility mode, std::string text, bool valid) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    config.target = &ast::x86_64_linux;
    session.set_source(tu, "shift.c", text, "shift.o", {}, config);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto native = session.get<pl::Tu>({tu}).object;
    if (valid) {
      const auto& unit = session.get<pl::TuUnit>(tu);
      const auto expected = text.contains('?') ? 12LL : -2147483648LL;
      check(!front.has_errors() && native && unit.variables.size() == 1 &&
            unit.variables.front().init == ast::int_value(session.interners(), ast::x86_64_linux,
                                                         ast::Builtin::int_, expected), text);
    } else {
      check(front.has_errors() && front.messages.size() == 1 &&
            front.messages.front().offset == text.find("= ") + 2 &&
            front.messages.front().text.contains(mode == ast::Compatibility::clang
                                                    ? "unsigned integer overflow" : ": signed integer overflow") &&
            !native, text);
    }
    return native;
  };
  pl::Session warm;
  for (const auto mode : {clang, spec, clang, gcc, clang}) {
    pl::Session cold;
    const auto text = "int x = 1 << 31;";
    check(probe(warm, mode, text, mode == clang) == probe(cold, mode, text, mode == clang),
          "the same sign-bit initializer agrees in cold and resident compilation");
  }
  for (const auto mode : {spec, gcc, clang}) {
    const auto repaired = "int x = 0 ? 1 / 0 : 12;";
    const auto first = probe(warm, mode, repaired, true);
    pl::Session failed;
    const auto overflow = "int x = 4 << 30;";
    check(probe(warm, mode, overflow, false) == probe(failed, mode, overflow, false),
          "overflow beyond the unsigned range fails in every mode");
    pl::Session cold;
    check(first && probe(warm, mode, repaired, true) == first && probe(cold, mode, repaired, true) == first,
          "an invalid edit clears output and repair restores the initial bytes");
  }
}

// N3096 §§6.2.1/7, 6.5.3.4, 6.6 and 6.7.10 (#4115, #4242). Editing only
// the header changes the constant, with no native reference to the extern array.
void initializer_scope(const ast::Target& target, ast::Compatibility mode, bool array) {
  constexpr auto path = "/c23-file-init/count.c";
  constexpr auto header = "/c23-file-init/width.h";
  const auto text = array
      ? "#include \"width.h\"\nint count[] = {2 + 3 * 4, sizeof rows / sizeof rows[0], 'A' + 1,};\n"
      : "#include \"width.h\"\nint count = sizeof rows / sizeof rows[0];\n";
  constexpr auto original = "extern int rows[3];\n";
  constexpr auto changed = "extern int rows[261];\n";
  constexpr auto incomplete = "extern int rows[];\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& session, std::string contents) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(contents));
  };
  const auto inspect = [&](pl::Session& session, int count) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto object = session.get<pl::Tu>({tu}).object;
    auto& in = session.interners();
    const auto integer = [&](int n) { return ast::int_value(in, target, ast::Builtin::int_, n); };
    const auto init = unit.variables.size() == 1 ? unit.variables.front().init : ast::ConstId::none;
    if (array) {
      const bool aggregate = init != ast::ConstId::none && in.values.is<ast::VAggregate>(init);
      check(!unit.front_failed && aggregate, "the file array folds to a constant aggregate");
      if (aggregate) {
        const auto value = in.values.get<ast::VAggregate>(init);
        check(in.seqs.size(value.elems) == 3 && in.seqs.at(value.elems, 0) == integer(14) &&
              in.seqs.at(value.elems, 1) == integer(count) && in.seqs.at(value.elems, 2) == integer(66),
              "each expression folds and converts to int without consuming the following element");
      }
    } else {
      check(!unit.front_failed && init == integer(count),
            "sizeof folds at file scope and converts the result to the declared int");
    }
    // The three selected targets store 32-bit int in little-endian order.
    std::vector<std::uint8_t> bytes{static_cast<std::uint8_t>(count),
                                    static_cast<std::uint8_t>(count >> 8), 0, 0};
    if (array) {
      bytes.insert(bytes.begin(), {14, 0, 0, 0});
      bytes.insert(bytes.end(), {66, 0, 0, 0});
    }
    const auto name = target.object_format == ast::ObjectFormat::elf ? "count" : "_count";
    check(object && object->symbols.size() == 1 && object->symbols.front().name_view() == name &&
          object->symbols.front().section && object->symbols.front().offset == 0 &&
          *object->symbols.front().section < object->sections.size() &&
          object->sections[*object->symbols.front().section].bytes == bytes &&
          object->sections[*object->symbols.front().section].relocs.empty(),
          "only the definition is emitted, with its exact converted bytes and no relocations");
    return object;
  };
  pl::Session warm;
  warm.set_source(tu, path, text, "count.o", {}, config);
  install(warm, original);
  const auto first = inspect(warm, 3);
  install(warm, changed);
  const auto edited = inspect(warm, 261);
  pl::Session cold;
  cold.set_source(tu, path, text, "count.o", {}, config);
  install(cold, changed);
  check(first && edited && first != edited && edited == inspect(cold, 261),
        "a bound-only header edit reproduces the cold object");
  install(warm, incomplete);
  const auto& failed = warm.get<pl::TuFront>(tu);
  check(failed.has_errors() && failed.messages.size() == 1 &&
        failed.messages.front().offset == std::string_view(text).find("rows") &&
        !warm.get<pl::Tu>({tu}).object, "an incomplete array at sizeof invalidates the previous native result");
  install(warm, original);
  check(inspect(warm, 3) == first && first, "restoring the complete declaration restores the original bytes");

  if (array) return;
  install(warm, "typedef unsigned short Width;\n");
  warm.set_source(tu, path, "#include \"width.h\"\nint count = sizeof(Width) + sizeof count;\n", "count.o", {}, config);
  inspect(warm, 6);
  install(warm, "typedef unsigned char Width;\n");
  inspect(warm, 5);

  // N3096 §§6.5.3.4, 6.5.4, 6.5.17 and 6.6 (#4336). The unevaluated
  // comma expression has the type of the last operand, without promotion.
  const auto comma = [&](pl::Session& session, std::string_view type) {
    session.set_source(tu, path, std::format("int count = sizeof((void)0,({})1);\n", type),
                       "count.o", {}, config);
  };
  comma(warm, "char");
  const auto narrow = inspect(warm, 1);
  comma(warm, "int");
  const auto wide = inspect(warm, 4);
  pl::Session fresh;
  comma(fresh, "int");
  check(narrow && wide && narrow != wide && wide == inspect(fresh, 4),
        "changing only the final cast changes the folded size as in a cold build");
  comma(warm, "void");
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "a void final operand invalidates sizeof and clears the previous object");
  comma(warm, "char");
  check(inspect(warm, 1) == narrow && narrow, "restoring the char cast restores the original bytes");

  // N3096 §§6.5.3.4, 6.6, 6.7.6.1–2 and 6.7.7 (#4342). The
  // parentheses determine whether the outermost type is a pointer or an array.
  constexpr auto root = "#include \"width.h\"\n";
  constexpr auto pointer = "int count = sizeof(int (*)[3]);\n";
  constexpr auto pointers = "int count = sizeof(int *[3]);\n";
  warm.set_source(tu, path, root, "count.o", {}, config);
  install(warm, pointer);
  const auto single = inspect(warm, 8);
  install(warm, "typedef int Row[3];\nint count = sizeof(Row *);\n");
  check(inspect(warm, 8) == single && single, "a fixed row typedef and a grouped declarator give the same size");
  install(warm, "int count = sizeof(const int (*const)[2][1 + 2]);\n");
  check(inspect(warm, 8) == single && single, "qualification and nested fixed bounds preserve pointer size");
  install(warm, pointers);
  const auto triple = inspect(warm, 24);
  pl::Session baseline;
  baseline.set_source(tu, path, root, "count.o", {}, config);
  install(baseline, pointers);
  check(single && triple && single != triple && triple == inspect(baseline, 24),
        "removing the grouping stores three pointer widths in both cold and resident objects");
  const std::string invalid = "int count = sizeof(int (*)[0]);\n";
  install(warm, invalid);
  const auto& zero = warm.get<pl::TuFront>(tu);
  check(zero.has_errors() && !zero.messages.empty() &&
        zero.messages.front().where.ends_with(std::format("width.h:1:{}", invalid.find('0') + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "the pointed-to row still requires a positive bound");
  install(warm, pointer);
  check(inspect(warm, 8) == single && single, "repairing the row bound restores the original constant and bytes");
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

// N3096 §§6.2.1, 6.7, 6.7.6.2, 6.7.8 and 6.7.10 (#4290).
// Each later bound depends on a name introduced earlier in the same list.
void array_alias_list_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/c23-alias-list/width.h";
  constexpr auto body =
      "#include \"width.h\"\n"
      "Row cells = {7, 9};\n"
      "unsigned long extent(void) {\n"
      "  typedef short Base[sizeof(Row) / sizeof(Unit)], *Ptr, Local[sizeof(Base) / sizeof(short)];\n"
      "  Local copy = {11};\n"
      "  return sizeof copy + copy[0];\n"
      "}\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-alias-list/width.c", body, "width.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, unsigned count) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::format("typedef int Base[{}], Unit, *Link, Row[sizeof(Base) / sizeof(Unit)];\n", count));
  };
  const auto inspect = [&](pl::Session& session, unsigned count) -> std::optional<ycxx::obj::object> {
    edit(session, count);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.variables.size() != 1 || unit.functions.size() != 1 ||
        !object || count < 2) return std::nullopt;
    auto& in = session.interners();
    const auto bound = ast::int_value(in, target, target.size_type, count);
    const auto array = [&](ast::Builtin kind) { return ast::array_of(in, target, ast::builtin(in, kind), bound); };
    const auto locals = in.seqs.elements(unit.functions.front().body.locals);
    if (in.canonical(unit.variables.front().type) != array(ast::Builtin::int_) || locals.size() != 1 ||
        in.canonical(locals.front().type) != array(ast::Builtin::short_)) return std::nullopt;
    const auto name = target.object_format == ast::ObjectFormat::elf ? "cells" : "_cells";
    const auto symbol = std::ranges::find(object->symbols, std::string_view(name), &ycxx::obj::symbol::name_view);
    if (symbol == object->symbols.end() || !symbol->section || *symbol->section >= object->sections.size())
      return std::nullopt;
    std::vector<std::uint8_t> bytes(4 * count);
    bytes[0] = 7;
    bytes[4] = 9;
    if (object->sections[*symbol->section].bytes != bytes) return std::nullopt;
    return object;
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto initial = inspect(warm, 2);
  const auto changed = inspect(warm, 5);
  check(initial && changed && initial != changed && changed == inspect(cold, 5),
        "a header edit resizes both array objects using the visible file and shadowing block aliases");
  edit(warm, 1);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.ends_with("width.c:2:17") &&
        !warm.get<pl::Tu>({tu}).object, "a shrunken alias invalidates the excess initializer in the consumer");
  check(initial && inspect(warm, 2) == initial, "repair restores both array types and the original object");
}

// N3096 §§6.2.1, 6.7.6, 6.7.6.1–2 and 6.7.8 (#4293). Only
// the header changes. The same declarations occur at file or block scope.
void grouped_object_edits(const ast::Target& target, ast::Compatibility mode, bool block) {
  constexpr auto header = "/c23-grouped/objects.h";
  const std::string plain =
      "typedef int Unit, *Link, Row[2];\n"
      "Unit value = 13, *const slot = &value, pair[2] = {1, 2};\n"
      "Link other = &value;\nRow copy = {3, 4};\n";
  const std::string grouped =
      "typedef int ((Unit)), (*Link), (Row)[2];\n"
      "Unit (value) = 13, (*const (slot)) = &value, ((pair))[2] = {1, 2};\n"
      "Link ((other)) = &value;\nRow (copy) = {3, 4};\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-grouped/use.c",
        block ? "int read(void) {\n#include \"objects.h\"\nreturn *slot + pair[1] + *other + copy[0];\n}\n"
              : "#include \"objects.h\"\n", "use.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  const auto inspect = [&](pl::Session& session, const std::string& text) -> std::optional<ycxx::obj::object> {
    edit(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed) return std::nullopt;
    auto& in = session.interners();
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto pointer = ast::pointer_to(in, integer);
    const auto array = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, 2));
    const std::array types{integer, ast::with_cv(pointer, ast::Cv::const_), array, pointer, array};
    if (block) {
      if (unit.functions.size() != 1 || !unit.variables.empty()) return std::nullopt;
      const auto slots = in.seqs.elements(unit.functions.front().body.locals);
      if (slots.size() != types.size()) return std::nullopt;
      for (std::size_t i = 0; i < types.size(); ++i)
        if (in.canonical(slots[i].type) != types[i]) return std::nullopt;
    } else {
      constexpr std::array names{"value", "slot", "pair", "other", "copy"};
      if (unit.variables.size() != types.size()) return std::nullopt;
      for (std::size_t i = 0; i < types.size(); ++i) {
        const auto& variable = unit.variables[i];
        if (in.canonical(variable.type) != types[i] || !variable.at ||
            session.byte_offset(tu, *variable.at) != text.find(names[i])) return std::nullopt;
      }
    }
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = inspect(warm, plain);
  const auto changed = inspect(warm, grouped);
  check(first && changed == first && inspect(cold, grouped) == first,
        "grouping the names and pointer prefixes preserves all five types and native output");
  for (const auto replacement : {"(*pair)", "((pair)"}) {
    auto broken = grouped;
    broken.replace(broken.find("((pair))"), 8, replacement);
    edit(warm, broken);
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().source &&
          bad.messages.front().source->file == header && bad.messages.front().source->first.line == 2 &&
          !warm.get<pl::Tu>({tu}).object, "reject an array list for a pointer or an unclosed group on the edited line");
  }
  check(first && inspect(warm, grouped) == first, "repair restores the grouped declarations and object");

  // N3096 §6.7.10 (#4141). The same header defines pair at file scope
  // or as an automatic array. Only the designator changes between edits.
  auto valid = grouped;
  valid.insert(valid.find("{1, 2}") + 1, "[0] = ");
  check(first && inspect(warm, valid) == first, "positional continuation exactly fills the two-element array");
  auto excess = valid;
  excess[excess.find("[0]") + 1] = '1';
  edit(warm, excess);
  const auto& overflow = warm.get<pl::TuFront>(tu);
  const auto column = excess.find("2}") - excess.find('\n');
  check(overflow.has_errors() && overflow.messages.size() == 1 &&
        overflow.messages.front().text == "excess elements in C array initializer" &&
        overflow.messages.front().where.ends_with(std::format("objects.h:2:{}", column)) &&
        !warm.get<pl::Tu>({tu}).object, "the positional clause after the final designator is the excess element");
  check(first && inspect(warm, valid) == first, "repairing only the designator restores the native object");

  // N3096 §6.7.10 (#4333). An excess initializer inside one scalar
  // cannot spill into the next array element, even when it remains open.
  auto braced = grouped;
  braced.replace(braced.find("{1, 2}"), 6, "{[0] = {1,}, {2}}");
  check(first && inspect(warm, braced) == first, "scalar braces preserve the designated and following values");
  auto extra = braced;
  extra.insert(extra.find("{1,}") + 3, " 99");
  edit(warm, extra);
  const auto& leaf = warm.get<pl::TuFront>(tu);
  check(leaf.has_errors() && leaf.messages.size() == 1 &&
        leaf.messages.front().where.ends_with(std::format("objects.h:2:{}", extra.find("99") - extra.find('\n'))) &&
        !warm.get<pl::Tu>({tu}).object, "the second scalar initializer is diagnosed at its own token");
  check(first && inspect(warm, braced) == first && inspect(cold, braced) == first,
        "deleting the extra scalar restores the original file or automatic array bytes");
}

// N3096 §§6.2.1, 6.2.2, 6.3.2.1 and 6.5.1. Resolve each reference
// at its point of use, including declarations contributed by a header.
void visible_global_reads() {
  constexpr pl::TuId cpp{1};
  constexpr auto path = "/c23-global-read/consumer.c";
  constexpr auto header = "/c23-global-read/settings.h";
  const std::string header_text = "extern int ledger;\n";
  const std::string c_text = "#include \"settings.h\"\nint read_ledger(void) { return ledger; }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  pl::Session warm;
  auto set_c = [&](std::string text) { warm.set_source(tu, path, std::move(text), "consumer.o", {}, config); };
  warm.db().set<pp::FileContent>(pp::path_id(header), header_text);
  set_c(c_text);
  const auto& front = warm.get<pl::TuSema>(tu);
  const auto& unit = front.unit;
  if (front.has_errors() || unit.functions.size() != 1 || front.declared.size() != 2) {
    check(false, "an earlier header declaration makes its external int readable in the return expression");
    return;
  }
  const auto object = front.declared.front().first;
  const auto fn = unit.functions.front().entity;
  auto& in = warm.interners();
  const auto tree = unit.functions.front().body.tree;
  const auto statements = in.ast.children(in.ast.get<ast::Compound>(tree).stmts);
  const auto returned = in.ast.get<ast::Return>(statements.front().id).value;
  const auto load = in.ast.get<ast::ImplicitConversion>(returned.id);
  const auto ref = in.ast.get<ast::DeclRef>(load.operand.id);
  check(ref.entity == object && ref.info.category == ast::ValueCategory::lvalue && !ref.reference &&
        load.conversion == ast::ConversionKind::lvalue_to_rvalue && load.operand.at == 0 &&
        warm.byte_offset(tu, {unit.functions.front().item, unit.functions.front().body_offset +
                              statements.front().at + returned.at}) == c_text.rfind("ledger"),
        "the load names the published binding and uses the written identifier's token");
  const auto native = warm.get<pl::Tu>({tu}).object;
  check(native && std::ranges::any_of(native->symbols, [](const auto& symbol) {
    return symbol.name_view() == "ledger" && !symbol.defined();
  }), "the earlier extern produces a reference to the external object's ordinary symbol");
  const auto target = warm.get<pl::DefinitionAt>({tu, pp::path_id(path),
                                                static_cast<std::uint32_t>(c_text.rfind("ledger"))});
  check(target && target->path == header && target->offset == header_text.find("ledger"),
        "source navigation follows the same DeclRef to the earlier declaration in the header");

  config.standard = ycxx::lex::SourceStandard::cxx26;
  warm.set_source(cpp, "/c23-global-read/consumer.cpp",
                  "extern \"C\" { extern int ledger; int read_ledger(void) { return ledger; } }\n",
                  "consumer-cxx.o", {}, config);
  config.standard = ycxx::lex::SourceStandard::c23;
  const auto& cxx = warm.get<pl::TuUnit>(cpp);
  const auto cpp_object = std::ranges::find_if(cxx.entities, [](const auto& entity) {
    return !entity.is_function && entity.name == "ledger";
  });
  if (cxx.functions.size() == 1 && cpp_object != cxx.entities.end()) {
    const auto& c_ir = warm.get<pl::FunctionIr>({tu, fn});
    const auto& cpp_ir = warm.get<pl::FunctionIr>({cpp, cxx.functions.front().entity});
    // Each frontend can intern its own entity. Normalize the verified operand
    // to the external symbol used in the native object.
    const auto normalized = [](const pl::FunctionIrValue& ir, ast::EntityId entity) -> std::optional<std::string> {
      if (!ir.body || !ycxx::ir::verify(*ir.body)) return std::nullopt;
      auto text = pl::FunctionIr::show(ir);
      const auto symbol = std::format("global [@{}]", std::to_underlying(entity));
      const auto position = text.find(symbol);
      if (position == std::string::npos) return std::nullopt;
      text.replace(position, symbol.size(), "global [ledger]");
      return text;
    };
    const auto c_normalized = normalized(c_ir, object);
    const auto& cpp_native = warm.get<pl::Tu>({cpp});
    check(c_normalized && c_normalized == normalized(cpp_ir, cpp_object->id) && cpp_native.object &&
          std::ranges::any_of(cpp_native.object->symbols, [](const auto& symbol) {
            return symbol.name_view() == "ledger" && !symbol.defined();
          }), "equivalent C and C++ use identical shared IR for the same external symbol");
  } else {
    check(false, "the equivalent C++ function and object are available for IR comparison");
  }

  warm.db().set<pp::FileContent>(pp::path_id(header), std::string{"extern int balance;\n"});
  const auto& removed = warm.get<pl::TuFront>(tu);
  check(removed.has_errors() && removed.messages.size() == 1 &&
        removed.messages.front().offset == c_text.rfind("ledger") && !warm.get<pl::Tu>({tu}).object,
        "a header-only rename invalidates the earlier binding and native consumer");
  warm.db().set<pp::FileContent>(pp::path_id(header), header_text);
  check(native && warm.get<pl::Tu>({tu}).object == native, "restoring the header repairs the caller");
  set_c("int read_ledger(void) { return ledger; }\nint ledger;\n");
  const auto& late = warm.get<pl::TuFront>(tu);
  check(late.has_errors() && late.messages.size() == 1 && late.messages.front().where.ends_with(":1:32") &&
        !warm.get<pl::Tu>({tu}).object, "neither the later declaration nor the other TU supplies a visible name");
  set_c("int ledger;\nint read_ledger(int *ledger) { return ledger; }\n");
  const auto& shadowed = warm.get<pl::TuFront>(tu);
  check(shadowed.has_errors() && shadowed.messages.size() == 1 && shadowed.messages.front().where.ends_with(":2:39") &&
        !warm.get<pl::Tu>({tu}).object, "a nearer pointer parameter still hides the file-scope int");
  const std::string self = "int ledger;\nint read(void) { int ledger = ledger; return ledger; }\n";
  // N3096 §§6.2.1p7, 6.3.2.1 and 6.5.3.2 (#4353). Address-of
  // designates the newly declared automatic object without reading it.
  const auto address = [](std::string_view operand) {
    return std::format("extern int ledger;\nint present(int *);\n"
                       "int read(void) {{ int ledger = present(&{}); return ledger; }}\n", operand);
  };
  set_c(address("ledger"));
  const auto direct = warm.get<pl::Tu>({tu}).object;
  check(direct && std::ranges::none_of(direct->symbols, [](const auto& symbol) {
    return symbol.name_view() == "ledger";
  }), "passing the local address during initialization never references the shadowed extern");
  set_c(address("((ledger))"));
  const auto grouped = warm.get<pl::Tu>({tu}).object;
  pl::Session baseline;
  baseline.set_source(tu, path, address("((ledger))"), "consumer.o", {}, config);
  check(direct && grouped == direct && grouped == baseline.get<pl::Tu>({tu}).object,
        "grouping the address operand preserves the cold and resident call");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  warm.set_source(cpp, "/c23-global-read/present.cpp",
                  "extern \"C\" int present(int *p) { return p != nullptr ? 42 : 0; }\n"
                  "extern \"C\" int read(void);\nint main() { return read() != 42; }\n", "present.o", {}, config);
  config.standard = ycxx::lex::SourceStandard::c23;
  const auto& observer = warm.get<pl::Tu>({cpp}).object;
  check(grouped && observer && pl::link_executable(std::array{*grouped, *observer}, "own-address").has_value(),
        "a C++ observer accepts the address before the C store without reading through it");
  set_c(self);
  const auto& uninitialized = warm.get<pl::TuFront>(tu);
  check(uninitialized.has_errors() && uninitialized.messages.size() == 1 &&
        uninitialized.messages.front().offset == self.find("ledger; return") &&
        uninitialized.messages.front().text == "reading a C object in its own initializer is unsupported" &&
        !warm.get<pl::Tu>({tu}).object, "the new declaration hides ledger even within its own initializer");
  set_c(address("ledger"));
  check(direct && warm.get<pl::Tu>({tu}).object == direct,
        "restoring the address after a rejected read restores the original caller");
  for (const auto text : {"int ledger;\nint read(void) { return ledger = 2; }\n",
                          "int ledger;\nint read(void) { ledger = 2; return 0; }\n"}) {
    set_c(text);
    const auto& updated = warm.get<pl::TuUnit>(tu);
    check(updated.functions.size() == 1 && updated.variables.size() == 1 && warm.get<pl::Tu>({tu}).object, text);
    if (updated.functions.size() != 1) continue;
    const auto& store = warm.get<pl::FunctionIr>({tu, updated.functions.front().entity});
    namespace ir = ycxx::ir;
    check(store.body && ir::verify(*store.body) &&
          std::ranges::count(store.body->nodes, ir::Op::global, &ir::Node::op) == 1 &&
          std::ranges::count(store.body->nodes, ir::Op::store, &ir::Node::op) == 1 &&
          std::ranges::count(store.body->nodes, ir::Op::load, &ir::Node::op) == 0,
          "value and discarded assignments each write the external object once without reloading it");
  }
  set_c("int ledger;\nint read(void) { return ledger(); }\n");
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "a writable external object still cannot be called");
  set_c(c_text);
  pl::Session cold;
  cold.db().set<pp::FileContent>(pp::path_id(header), header_text);
  cold.set_source(tu, path, c_text, "consumer.o", {}, config);
  check(native && warm.get<pl::Tu>({tu}).object == native && cold.get<pl::Tu>({tu}).object == native,
        "restoring the earlier declaration reproduces the initial and cold native object");
}

void nested_global_reads() {
  pl::Session session;
  source(session, "extern int ledger; int read(void) { int before = ledger; "
                  "{ int ledger = 7; int inner = ledger; } int after = ledger; return before + after; }");
  const auto& front = session.get<pl::TuSema>(tu);
  if (front.has_errors() || front.unit.functions.size() != 1 || front.declared.size() != 2) {
    check(false, "read a global on both sides of a hiding block");
    return;
  }
  auto& in = session.interners();
  const auto slots = in.seqs.elements(front.unit.functions.front().body.locals);
  check(slots.size() == 4, "keep the nested locals distinct from file-scope objects");
  if (slots.size() == 4) {
    const auto read = [&](std::size_t index) {
      const auto local = in.ast.get<ast::LocalVar>(slots[index].decl);
      const auto conversion = in.ast.get<ast::ImplicitConversion>(local.init.id);
      check(conversion.conversion == ast::ConversionKind::lvalue_to_rvalue, "initialization reads the selected object");
      return conversion.operand.id;
    };
    const auto global = front.declared.front().first;
    check(in.ast.get<ast::DeclRef>(read(0)).entity == global && in.ast.get<ast::LocalRef>(read(2)).local == 1 &&
          in.ast.get<ast::DeclRef>(read(3)).entity == global,
          "only the inner initializer names the block-scope ledger");
  }
  for (const auto body : {"return take(take(ledger));", "int n = 0; n = ledger; return n;",
                          "int *p = &ledger; return take(*p);",
                          "if (ledger) return 2; return 1;",
                          "switch (ledger) { case 0: return 1; } return 2;"}) {
    source(session, std::format("extern int ledger; int take(int); int read(void) {{ {} }}", body));
    const auto& native = session.get<pl::Tu>({tu}).object;
    check(native && std::ranges::any_of(native->symbols, [](const auto& symbol) {
      return symbol.name_view() == "ledger" && !symbol.defined();
    }), body);
  }
  for (const auto text : {"extern int ledger; int read(void) { return sizeof ledger; }",
                          "extern int ledger; int read(int ledger) { return ledger; }"}) {
    source(session, text);
    const auto& native = session.get<pl::Tu>({tu}).object;
    check(native && std::ranges::none_of(native->symbols, [](const auto& symbol) {
      return symbol.name_view() == "ledger";
    }), "an unevaluated or shadowed external name requires no native reference");
  }
}

// N3096 §§6.2.1, 6.2.2/4, 6.2.7, 6.7, 6.7.1 and 6.9.2 (#4344).
// A block can introduce an external object without giving it file scope.
void first_block_extern(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string reader =
      "int read_pair(void) { extern int amount, *cursor; return amount + *cursor; }\n"
      "int read_amount(void) { extern int amount; return amount; }\n";
  const std::string definitions = "int amount;\nint *cursor = &amount;\n";
  const auto install = [&](pl::Session& session, std::string text) {
    session.set_source(tu, "/c23-block-extern/read.c", std::move(text), "read.o", {}, config);
  };
  const auto inspect = [&](pl::Session& session, bool defined) -> std::optional<obj::object> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (sema.has_errors() || sema.unit.variables.size() != (defined ? 2u : 0u) || !object) return std::nullopt;
    for (const std::string_view name : {"amount", "cursor"}) {
      const auto& entities = sema.unit.entities;
      const auto entity = std::ranges::find(entities, name, &pl::Entity::name);
      if (entity == entities.end() || std::ranges::count(entities, name, &pl::Entity::name) != 1 ||
          entity->lang != ast::LangLinkage::c || entity->linkage != ast::Linkage::external ||
          entity->local_function != ast::EntityId::none) return std::nullopt;
      const auto symbol = std::format("{}{}", target.object_format == ast::ObjectFormat::elf ? "" : "_", name);
      const auto found = std::ranges::find(object->symbols, symbol, &obj::symbol::name_view);
      if (found == object->symbols.end() || found->bind != obj::binding::global || found->defined() != defined ||
          std::ranges::count(object->symbols, symbol, &obj::symbol::name_view) != 1) return std::nullopt;
    }
    return object;
  };

  pl::Session warm, cold;
  install(warm, reader);
  const auto external = inspect(warm, false);
  check(external.has_value(), "separate blocks reference the same external data without allocating storage");
  if (external && &target == &ast::x86_64_linux) {
    constexpr pl::TuId peer{1};
    auto cpp = config;
    cpp.standard = ycxx::lex::SourceStandard::cxx26;
    warm.set_source(peer, "/c23-block-extern/provider.cpp",
                    "extern \"C\" { int amount = 21; int *cursor = &amount; int read_pair(); }\n"
                    "int main() { return read_pair() != 42; }\n", "provider.o", {}, cpp);
    const auto& provider = warm.get<pl::Tu>({peer}).object;
    check(provider && pl::link_executable(std::array{*external, *provider}, "block-extern").has_value(),
          "a C++ provider with C linkage resolves both block-only object references");
  }

  install(warm, reader + definitions);
  install(cold, reader + definitions);
  const auto local = inspect(warm, true);
  check(local && local == inspect(cold, true),
        "later tentative and initialized definitions resolve both objects identically in cold and resident builds");
  const auto reject = [&](const std::string& text, std::string_view name) {
    install(warm, text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(name) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  reject(reader + "int leak(void) { return amount; }\n", "amount");
  reject(reader + "int leak(void) { { extern int *cursor; } return *cursor; }\n", "cursor");
  reject(reader + "extern long amount;\n", "amount");
  install(warm, reader + "extern int amount, *cursor;\n");
  check(external && inspect(warm, false) == external,
        "compatible file declarations restore both unresolved references without supplying storage");
  install(warm, reader);
  check(external && inspect(warm, false) == external, "removing the file declarations preserves both references");

  // N3096 §§6.2.1, 6.2.2, 6.2.7, 6.7.6.2 and 6.9.2 (#4389).
  // A visible static supplies internal linkage. Otherwise the block
  // introduces the external array that the later file declaration defines.
  const std::string read_cells =
      "int read_cells(void) {\n#include \"cells.h\"\nreturn cells[1] + sizeof cells;\n}\n";
  const std::string definition = "int cells[2] = {11, 34};\n";
  const auto header = pp::path_id("/c23-block-extern/cells.h");
  for (const bool internal : {false, true}) {
    const auto root = internal ? "static " + definition + read_cells : read_cells + definition;
    install(warm, root);
    pl::Session baseline;
    install(baseline, root);
    const auto array = [&](pl::Session& session, std::string text) -> std::optional<obj::object> {
      session.db().set<pp::FileContent>(header, std::move(text));
      const auto& unit = session.get<pl::TuUnit>(tu);
      const auto& object = session.get<pl::Tu>({tu}).object;
      auto& in = session.interners();
      if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != 1 || !object ||
          !in.seqs.elements(unit.functions.front().body.locals).empty()) return std::nullopt;
      const auto entity = std::ranges::find(unit.entities, std::string_view("cells"), &pl::Entity::name);
      const auto expected = ast::array_of(in, target, ast::builtin(in, ast::Builtin::int_),
                                          ast::int_value(in, target, target.size_type, 2));
      if (entity == unit.entities.end() || entity->id != unit.variables.front().entity ||
          entity->linkage != (internal ? ast::Linkage::internal : ast::Linkage::external) ||
          in.canonical(entity->type) != expected) return std::nullopt;
      const auto name = target.object_format == ast::ObjectFormat::elf ? "cells" : "_cells";
      const auto sym = std::ranges::find(object->symbols, std::string_view(name), &obj::symbol::name_view);
      if (sym == object->symbols.end() || !sym->defined() ||
          sym->bind != (internal ? obj::binding::local : obj::binding::global)) return std::nullopt;
      return object;
    };
    constexpr auto fixed = "extern int cells[2];\n";
    const auto first = array(warm, fixed);
    check(first && first == array(baseline, fixed), "one linked array supplies the block use in both declaration orders");
    if (internal)
      check(first && array(warm, "extern int cells[];\n") == first,
            "the omitted bound inherits the visible complete type even for sizeof");
    check(first && array(warm, "typedef int Pair[2]; extern Pair cells;\n") == first,
          "a block typedef preserves the bound, linkage and native reference");
    warm.db().set<pp::FileContent>(header, std::string{"extern int cells[3];\n"});
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 &&
          bad.messages.front().where.ends_with(internal ? "cells.h:1:12" : "read.c:5:5") &&
          !warm.get<pl::Tu>({tu}).object, "a conflicting extent diagnoses the later name and drops stale output");
    check(first && array(warm, fixed) == first, "restoring the block declaration repairs the native array access");
    if (!internal && first && &target == &ast::x86_64_linux) {
      constexpr pl::TuId peer{1};
      auto cpp = config;
      cpp.standard = ycxx::lex::SourceStandard::cxx26;
      warm.set_source(peer, "/c23-block-extern/observer.cpp",
                      "extern \"C\" { extern int cells[2]; int read_cells(); }\n"
                      "int main() { cells[1] = 7; return read_cells() != 15; }\n", "observer.o", {}, cpp);
      const auto& observer = warm.get<pl::Tu>({peer}).object;
      check(observer && pl::link_executable(std::array{*first, *observer}, "block-array").has_value(),
            "a C++ caller links the later definition and the reader that first declared it");
    }
  }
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
  for (const auto& [left, right] : std::array{
           std::pair{"char", "signed char"}, std::pair{"unsigned char", "char"},
           std::pair{"bool", "unsigned char"}, std::pair{"long", "long long"},
           std::pair{"unsigned short", "short"}}) {
    const auto earlier = std::format("extern {} quota;", left);
    const auto later = std::format("{} quota;", right);
    source(session, earlier + "\n" + later);
    const auto& front = session.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C object" &&
          names_object(front.messages.front().source, 2, later) &&
          front.messages.front().notes.size() == 1 && names_object(front.messages.front().notes[0].source, 1, earlier) &&
          !session.get<pl::Tu>({tu}).object, "equal storage size does not imply C type compatibility");
  }
}

// N3096 §§6.2.8, 6.9.2. LP64 SysV AMD64 and AAPCS64 integer and pointer layout.
// A one-byte prefix makes the alignment padding independently observable.
void tentative_object_layout() {
  namespace obj = ycxx::obj;
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session session;
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = target;
    const bool darwin = target == &ast::aarch64_darwin;
    const auto arch = darwin ? obj::target::aarch64_macos :
        target == &ast::x86_64_linux ? obj::target::x86_64_linux : obj::target::aarch64_linux;
    for (const auto& [type, width] : std::array{
             std::pair{"bool", 1u}, std::pair{"char", 1u}, std::pair{"signed char", 1u},
             std::pair{"unsigned char", 1u}, std::pair{"short", 2u}, std::pair{"unsigned short", 2u},
             std::pair{"int", 4u}, std::pair{"unsigned", 4u}, std::pair{"long", 8u},
             std::pair{"unsigned long", 8u}, std::pair{"long long", 8u}, std::pair{"unsigned long long", 8u},
             std::pair{"int *", 8u}, std::pair{"void *", 8u}, std::pair{"const unsigned char *", 8u},
             std::pair{"int **", 8u}, std::pair{"int *const *", 8u}}) {
      const auto declaration = std::format("extern {} payload;", type);
      session.set_source(tu, "layout.c", declaration, "layout.o", {}, config);
      const auto& declared = session.get<pl::TuUnit>(tu);
      const auto& empty = session.get<pl::Tu>({tu}).object;
      check(!declared.front_failed && declared.entities.size() == 1 && declared.variables.empty() &&
            empty && empty->symbols.empty(), declaration);
      for (const bool local : {false, true}) {
        const auto text = std::format("char prefix; {0}{1} payload; extern {1} payload; {0}{1} payload;",
                                      local ? "static " : "", type);
        session.set_source(tu, "layout.c", text, "layout.o", {}, config);
        const auto& native = session.get<pl::Tu>({tu}).object;
        const auto description = std::format("{}: {}", target->triple, text);
        check(native && native->arch == arch && native->symbols.size() == 2, description);
        if (!native || native->symbols.size() != 2) continue;
        const auto payload = std::ranges::find_if(native->symbols, [&](const auto& symbol) {
          return symbol.name_view() == (darwin ? "_payload" : "payload");
        });
        check(payload != native->symbols.end() && payload->section && payload->offset == width &&
              payload->bind == (local ? obj::binding::local : obj::binding::global), description);
        if (payload == native->symbols.end() || !payload->section) continue;
        const auto& section = native->sections[*payload->section];
        check(section.is_zerofill() && section.size() == 2 * width &&
              section.align_log2 == std::countr_zero(width), description);
      }
    }
  }
}

// N3096 §§6.2.7, 6.7.2.1, 6.7.2.3 and 6.7.8 (#4322).
void record_typedef_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId sibling{1};
  constexpr auto header = "/c23-record/alias.h";
  const std::string original = "typedef struct { long long a; long double b; } Alias;\n";
  const std::string changed = "\ntypedef struct { long long a; char b; } Alias;\n";
  const auto setup = [&](pl::Session& session, pl::TuId id) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(id, id == tu ? "/c23-record/use.c" : "/c23-record/peer.c",
                       id == tu ? "#include \"alias.h\"\n" : original, id == tu ? "use.o" : "peer.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  using Ids = std::array<ast::EntityId, 4>;
  const auto inspect = [&](pl::Session& session, pl::TuId id, const std::string& text,
                           const Probe::Value& expected) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (front.has_errors() || front.declared.size() != 4 || !native.object || !native.errors.empty() ||
        !native.object->symbols.empty() || session.get<Probe>(id) != expected) return std::nullopt;
    const auto& classes = session.get<pl::UnitShapes>(id).classes;
    if (classes.size() != 1) return std::nullopt;
    const auto& shape = classes.front();
    auto& in = session.interners();
    if (shape.entity != front.declared.front().first || shape.field_names.size() != 2 ||
        in.names.spelling(shape.field_names[0]) != "a" || in.names.spelling(shape.field_names[1]) != "b")
      return std::nullopt;
    const std::array offsets{text.find("struct"), text.find("a;"), text.find("b;"), text.find("Alias")};
    Ids ids;
    for (std::size_t i = 0; i != ids.size(); ++i) {
      ids[i] = front.declared[i].first;
      if (ids[i] == ast::EntityId::none || session.byte_offset(id, front.declared[i].second) != offsets[i])
        return std::nullopt;
    }
    return ids;
  };
  const Probe::Value small{16, 8, 0, 8};
  const auto initial = &target == &ast::aarch64_darwin ? small : Probe::Value{32, 16, 0, 16};
  pl::Session warm, cold;
  setup(warm, tu);
  setup(warm, sibling);
  edit(warm, original);
  const auto first = inspect(warm, tu, original, initial);
  const auto peer = inspect(warm, sibling, original, initial);
  check(first && peer && (*first)[0] != (*peer)[0], "each translation unit owns its tagless type without a symbol");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  edit(warm, changed);
  const auto updated = inspect(warm, tu, changed, small);
  setup(cold, tu);
  edit(cold, changed);
  check(first && updated && (*first)[0] == (*updated)[0] && (*first)[1] == (*updated)[1] &&
        (*first)[2] != (*updated)[2] && (*first)[3] == (*updated)[3] && inspect(cold, tu, changed, small),
        "editing a field changes only its identity and yields the cold layout at the moved source sites");
  check(peer && inspect(warm, sibling, original, initial) == peer && warm.db().runs<pl::TuSema>(sibling) == runs,
        "the independent definition retains its layout and cached analysis");
  edit(warm, original + original);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 &&
        bad.messages.front().where.ends_with(std::format("alias.h:2:{}", original.find("Alias") + 1)) &&
        bad.messages.front().notes.size() == 1 && !warm.get<pl::Tu>({tu}).object,
        "a second tagless definition conflicts at the alias and identifies its earlier declaration");
  edit(warm, original);
  check(first && inspect(warm, tu, original, initial) == first, "repair restores the original identities and layout");
}

// N3096 §§6.6, 6.7.2.1, 6.7.6.2 (#3507, #3770). For byte arrays, the padding
// absorbs a one-element edit. Layout equality alone cannot prove reuse safe.
// #3866 adds a three-row control. The same header edits now change only
// the inner extent, including withdrawal and restoration after a bad bound.
void record_extent_edits(const ast::Target& target, ast::Compatibility mode, bool bytes, unsigned rows = 1) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId sibling{1};
  const std::string definition = bytes
      ? "typedef struct { unsigned char words[WIDTH]; int tag; } Key;\n"
      : std::format("typedef struct {{ const int words{}[WIDTH]; char tag; }} Key;\n",
                    rows == 1 ? std::string{} : std::format("[{}]", rows));
  const std::string root = "#include \"shape.h\"\n" + definition;
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-record/key.c", root, "key.o", {}, config);
    session.set_source(sibling, "/c23-record/other.c", "typedef int Other;\n", "other.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string_view width) {
    session.db().set<pp::FileContent>(pp::path_id("/c23-record/shape.h"), std::format("#define WIDTH {}\n", width));
  };
  struct Snapshot {
    ast::Fp128 record, words, tag, alias, array;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, unsigned count) -> std::optional<Snapshot> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    const auto tag_offset = bytes ? 4u : 4 * rows * count;
    const Probe::Value expected{tag_offset + 4, 4, 0, tag_offset};
    if (front.has_errors() || front.declared.size() != 4 || !native.object || !native.errors.empty() ||
        !native.object->symbols.empty() || session.get<Probe>(tu) != expected) return std::nullopt;
    const auto& fields = session.get<pl::UnitShapes>(tu).classes.front().fields;
    auto& in = session.interners();
    const auto element = bytes ? ast::builtin(in, ast::Builtin::unsigned_char)
                               : ast::builtin(in, ast::Builtin::int_, ast::Cv::const_);
    auto array = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
    if (rows != 1) array = ast::array_of(in, target, array, ast::int_value(in, target, target.size_type, rows));
    if (fields[0] != array ||
        session.byte_offset(tu, front.declared[1].second) != root.find("words")) return std::nullopt;
    const auto id = [&](unsigned i) { return in.entities.fp(front.declared[i].first); };
    return Snapshot{id(0), id(1), id(2), id(3), in.types.fp(fields[0])};
  };

  pl::Session warm, cold;
  setup(warm);
  edit(warm, "2");
  const auto original = inspect(warm, 2);
  check(original.has_value(), "publish a fixed array field, native offsets and a symbol-free alias object");
  check(!warm.get<pl::TuSema>(sibling).has_errors(), "the independent typedef is valid");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  edit(warm, "2U");
  check(original && inspect(warm, 2) == original, "a suffix edit preserves canonical field type and all identities");
  edit(warm, "sizeof(int) >> 1");
  check(original && inspect(warm, 2) == original,
        "a computed extent equal to the literal retains both field and canonical array identities");
  edit(warm, "sizeof(int) - 1");
  const auto changed = inspect(warm, 3);
  {
    pl::Session fresh;
    setup(fresh);
    edit(fresh, "sizeof(int) - 1");
    check(changed && inspect(fresh, 3) == changed, "the computed bound agrees with an independent cold result");
    edit(fresh, "3");
    check(changed && inspect(fresh, 3) == changed, "edited member type, layout and identities match a cold session");
  }
  check(original && changed && original->record == changed->record && original->alias == changed->alias &&
        original->tag == changed->tag && original->words != changed->words && original->array != changed->array,
        "changing only the bound refreshes the array type and member identity even when padding hides the change");
  for (const auto& [expression, message] : std::array{
           std::pair{"1 + (9 / 0)", "division by zero"},
           std::pair{"sizeof(int) - 4", "a C array bound must be positive"}}) {
    pl::Session fresh;
    setup(fresh);
    for (auto* session : {&warm, &fresh}) {
      edit(*session, expression);
      const auto& front = session->get<pl::TuFront>(tu);
      check(front.has_errors() && front.messages.size() == 1 && front.shapes.classes.empty() &&
            front.messages.front().offset == root.find("WIDTH") && front.messages.front().text.contains(message) &&
            session->get<Probe>(tu).empty() && !session->get<pl::Tu>({tu}).object,
            "a failed computed extent reports the macro use and invalidates the shape and native object");
    }
  }
  edit(warm, "0");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().offset == root.find("WIDTH") &&
        bad.shapes.classes.empty() && warm.get<Probe>(tu).empty() && !warm.get<pl::Tu>({tu}).object,
        "a zero bound diagnoses the macro use and withdraws the old shape and native object");
  edit(warm, "2 + 1 - 1");
  setup(cold);
  edit(cold, "2");
  check(original && inspect(warm, 2) == original && inspect(cold, 2) == original,
        "repair restores cold field types, identities and layout");
  check(!warm.get<pl::TuSema>(sibling).has_errors() && warm.db().runs<pl::TuSema>(sibling) == runs,
        "extent edits and recovery do not reanalyze an unrelated translation unit");
}

// N3096 §§6.2.3, 6.7.2.3 (#3521). Adapt the a5baf8a99 tag edits to
// the same layout query as the tagless typedefs.
void named_record_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId sibling{1};
  const std::string initial = "struct Stamp { char flags; int stamp; char end; };\n";
  const std::string changed = "\nstruct Stamp { char flags; long long stamp; char end; };\n";
  const auto install = [&](pl::Session& session, pl::TuId id, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(id, std::format("stamp-{}.c", id.n), std::move(text),
                       std::format("stamp-{}.o", id.n), {}, config);
  };
  const auto inspect = [&](pl::Session& session, pl::TuId id, const std::string& text,
                           const Probe::Value& expected) -> std::optional<ast::Fp128> {
    const auto& front = session.get<pl::TuFront>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (front.has_errors() || front.declared.size() != 4 || !native.object || !native.errors.empty() ||
        !native.object->symbols.empty() || session.get<Probe>(id) != expected) return std::nullopt;
    const std::array offsets{text.find("Stamp"), text.find("flags"), text.find("stamp"), text.find("end")};
    for (std::size_t i = 0; i < offsets.size(); ++i)
      if (session.byte_offset(id, front.declared[i].second) != offsets[i]) return std::nullopt;
    return session.interners().entities.fp(front.declared.front().first);
  };
  const Probe::Value narrow{12, 4, 0, 4, 8}, wide{24, 8, 0, 8, 16};
  pl::Session warm, cold;
  install(warm, tu, initial);
  install(warm, sibling, initial);
  const auto first = inspect(warm, tu, initial, narrow);
  const auto other = inspect(warm, sibling, initial, narrow);
  check(first && other && first != other, "a tag is local to its translation unit and emits no symbol");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  install(warm, tu, initial + initial);
  check(first && inspect(warm, tu, initial, narrow) == first,
        "compatible repeats publish one shape and the first definition's source anchors");
  for (const auto& text : {initial + initial + "int Stamp(void) { return 33; }\n",
                                 std::string{"struct Stamp { int words[2]; }; struct Stamp { int words[2U]; }; "
                                             "typedef int Stamp; Stamp get(void) { return 12; }\n"}}) {
    install(warm, tu, text);
    const auto& sema = warm.get<pl::TuSema>(tu);
    check(first && !sema.has_errors() && sema.shapes.classes.size() == 1 &&
          warm.interners().entities.fp(sema.shapes.classes.front().entity) == *first && sema.unit.functions.size() == 1,
          "a compatible repeat keeps one tag alongside a function or typedef of the same name");
  }
  install(warm, tu, initial + changed);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().where.ends_with(":3:8") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes[0].source && bad.messages.front().notes[0].source->first.line == 1 &&
        bad.messages.front().notes[0].source->first.column == 8 && warm.get<Probe>(tu).empty() &&
        !warm.get<pl::Tu>({tu}).object, "incompatible definitions identify both tags and withdraw stale layout");
  install(warm, tu, changed);
  install(cold, tu, changed);
  check(first && inspect(warm, tu, changed, wide) == first && inspect(cold, tu, changed, wide) == first,
        "repair preserves tag identity and publishes the cold layout after a field edit");
  install(warm, tu, "typedef int Stamp;\n");
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::UnitShapes>(tu).classes.empty(),
        "an ordinary typedef alone does not preserve a removed tag");
  install(warm, tu, initial);
  check(first && inspect(warm, tu, initial, narrow) == first && other &&
        inspect(warm, sibling, initial, narrow) == other && warm.db().runs<pl::TuSema>(sibling) == runs,
        "restoring the tag leaves the independent unit cached");
}

// N3096 §§6.7.2.1 and 6.7.6.1 (#3520). Port f14c528ec to the
// production layout query. A pointer's storage is independent of its pointee.
void pointer_member_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const auto install = [&](pl::Session& session, std::string_view field) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "handle.c",
                       std::format("struct Handle {{ char mark; {} zone; void *const payload; "
                                   "unsigned int samples[2]; char end; }};\n", field),
                       "handle.o", {}, config);
  };
  const auto inspect = [&](pl::Session& session, const Probe::Value& layout) -> std::optional<ast::Fp128> {
    const auto& front = session.get<pl::TuFront>(tu);
    if (front.has_errors() || front.declared.size() != 6 || session.get<Probe>(tu) != layout) return std::nullopt;
    return session.interners().entities.fp(front.declared[2].first);
  };
  pl::Session warm, cold;
  install(warm, "const char *volatile");
  if (target.pointer_align == 2) {
    check(inspect(warm, {24, 4, 0, 2, 6, 12, 20}).has_value(), "pointer size and alignment are independent");
    return;
  }
  const Probe::Value full{40, 8, 0, 8, 16, 24, 32}, compact{32, 8, 0, 1, 8, 16, 24};
  const auto first = inspect(warm, full);
  check(first.has_value(), "pointer, array and trailing scalar fields use their own size and alignment");
  install(warm, "volatile char *const");
  const auto qualified = inspect(warm, full);
  check(first && qualified && first != qualified, "moving qualifiers changes member identity despite equal layout");
  install(warm, "char");
  install(cold, "char");
  const auto changed = inspect(warm, compact);
  check(changed && changed == inspect(cold, compact), "replacing a pointer with a byte restores the cold offsets");
  install(warm, "void");
  check(warm.get<pl::TuFront>(tu).has_errors() && warm.get<Probe>(tu).empty() && !warm.get<pl::Tu>({tu}).object,
        "a naked void member clears the previous layout and blocks emission");
  install(warm, "const char *volatile");
  const auto& object = warm.get<pl::Tu>({tu}).object;
  check(first && inspect(warm, full) == first && object && object->symbols.empty(),
        "restoring a qualified pointer recovers its identity and emits no type-only symbol");
}

// N3096 §§6.2.3, 6.7.2.1 and 6.7.8 (#3526). Adapt 58f11abfa to
// header changes, including one edit that leaves the layout unchanged.
void member_typedef_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId other{1};
  constexpr auto header = "/c23-member/types.h";
  const std::string initial = "typedef volatile unsigned long Word;\n";
  const std::string plain = "typedef unsigned long Word;\n";
  const std::string narrow = "typedef unsigned char Word;\n";
  const std::string record = "typedef const Word CW; struct Rec { const CW Word; Word other; };\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "/c23-member/read.c", "#include \"types.h\"\n" + record, "read.o", {}, config);
    session.set_source(other, "/c23-member/other.c", initial + record, "other.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto inspect = [&](pl::Session& session, pl::TuId id, ast::Builtin base, ast::Cv first, ast::Cv second)
      -> std::optional<ast::Fp128> {
    const Probe::Value wide{16, 8, 0, 8}, small{2, 1, 0, 1};
    if (session.get<Probe>(id) != (base == ast::Builtin::unsigned_long ? wide : small)) return std::nullopt;
    const auto& shape = session.get<pl::UnitShapes>(id).classes.front();
    auto& in = session.interners();
    if (shape.fields.size() != 2 || !in.types.is<ast::STypedef>(shape.fields[0]) ||
        !in.types.is<ast::STypedef>(shape.fields[1]) ||
        in.canonical(shape.fields[0]) != ast::builtin(in, base, first) ||
        in.canonical(shape.fields[1]) != ast::builtin(in, base, second)) return std::nullopt;
    return in.entities.fp(shape.entity);
  };
  using enum ast::Cv;
  const auto word = ast::Builtin::unsigned_long;
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  edit(warm, initial);
  const auto tag = inspect(warm, tu, word, const_volatile, volatile_);
  const auto peer = inspect(warm, other, word, const_volatile, volatile_);
  check(tag && peer && tag != peer, "each TU applies use-site const to the volatile alias in its own record");
  const auto runs = warm.db().runs<pl::TuSema>(other);
  edit(warm, plain);
  edit(cold, plain);
  check(tag && inspect(warm, tu, word, const_, none) == tag && inspect(cold, tu, word, const_, none) == tag,
        "dropping volatile changes both field types while keeping const, tag identity and layout");
  edit(warm, narrow);
  pl::Session fresh;
  setup(fresh);
  edit(fresh, narrow);
  check(tag && inspect(warm, tu, ast::Builtin::unsigned_char, const_, none) == tag &&
        inspect(fresh, tu, ast::Builtin::unsigned_char, const_, none) == tag,
        "a width edit changes the offsets and size to match the cold record");
  edit(warm, "typedef unsigned long Different;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && warm.get<Probe>(tu).empty() && !warm.get<pl::Tu>({tu}).object,
        "removing the required typedef withdraws the old record");
  edit(warm, initial);
  check(tag && inspect(warm, tu, word, const_volatile, volatile_) == tag &&
        inspect(warm, other, word, const_volatile, volatile_) == peer && warm.db().runs<pl::TuSema>(other) == runs,
        "restoration recovers both qualified fields without reanalyzing the unrelated TU");
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  const auto spelling = [&](pl::Session& session, bool alias) -> std::optional<ast::Fp128> {
    session.set_source(tu, "/c23-member/read.c",
                       std::format("typedef int A; struct Label {{ {} value; }};\n", alias ? "A" : "int"),
                       "read.o", {}, config);
    if (session.get<Probe>(tu) != Probe::Value{4, 4, 0}) return std::nullopt;
    const auto& shape = session.get<pl::UnitShapes>(tu).classes.front();
    auto& in = session.interners();
    if (in.types.is<ast::STypedef>(shape.fields.front()) != alias ||
        in.canonical(shape.fields.front()) != ast::builtin(in, ast::Builtin::int_)) return std::nullopt;
    return in.entities.fp(session.get<pl::TuFront>(tu).declared[1].first);
  };
  const auto field = spelling(warm, true);
  pl::Session direct, aliased;
  check(field && spelling(warm, false) == field && spelling(direct, false) == field &&
        spelling(warm, true) == field && spelling(aliased, true) == field,
        "alias-only edits preserve the canonical member entity and reproduce the current cold spelling");
  warm.set_source(tu, "/c23-member/read.c",
                  "typedef char Byte; struct Mark { const Byte *volatile cell; Byte payload[2]; };\n",
                  "read.o", {}, config);
  check(warm.get<Probe>(tu) == Probe::Value{16, 8, 0, 8}, "the pointer and array keep their distinct placements");
}

// #3530. Ask for the outer layout first in a fresh session. Each
// enclosing record adds a byte and three bytes of tail padding.
void record_layout_depth_limit(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  std::string chain = "struct R1 { int value; };\n";
  for (unsigned i = 2; i <= 64; ++i)
    chain += std::format("struct R{} {{ struct R{} child; char tail; }};\n", i, i - 1);
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  pl::Session fresh;
  fresh.set_source(tu, "deep.c", std::move(chain), "deep.o", {}, config);
  check(fresh.get<Probe>(tu) == Probe::Value{256, 4, 0, 252},
        "the cold outer layout includes all 64 levels of the by-value chain");
}

// #3648. N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3. Adapt cd3d4003c
// to inspect the member namespace, source sites and child identities.
void inline_record_members(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  const auto install = [&](pl::Session& session, pl::TuId id, std::string text) {
    pp::Config config;
    config.target = &target;
    config.compatibility = mode;
    config.standard = ycxx::lex::SourceStandard::c23;
    session.set_source(id, id == tu ? "outer.c" : "other.c", std::move(text),
                       id == tu ? "outer.o" : "other.o", {}, config);
  };
  constexpr pl::TuId edited{0}, control{1};
  const std::string initial = "typedef struct { int count; union { int value; char bytes[4]; } const storage; } Outer;\n";
  auto changed = initial;
  changed.replace(changed.find("int value"), 3, "long");
  const std::string outer_union =
      "typedef union { unsigned int status; struct { char key; int quantity; } payload; } OuterUnion;\n";
  const Probe::Value before{{4, 4, 0, 0}, {8, 4, 0, 4}};
  const Probe::Value after{{8, 8, 0, 0}, {16, 8, 0, 8}};
  const Probe::Value union_layout{{8, 4, 0, 4}, {8, 4, 0, 0}};
  pl::Session warm;
  install(warm, edited, initial);
  install(warm, control, outer_union);
  const auto& first = warm.get<pl::TuFront>(edited);
  check(!first.has_errors() && first.shapes.classes.size() == 2 && first.declared.size() == 7 &&
        warm.get<Probe>(edited) == before,
        "publish both the named union member and the enclosing struct with shared layout");
  if (first.shapes.classes.size() != 2 || first.declared.size() != 7) return;
  const auto child_id = first.shapes.classes[0].entity;
  const auto outer_id = first.shapes.classes[1].entity;
  const auto alias_id = first.declared.back().first;
  auto& in = warm.interners();
  const auto inner_type = in.intern_type(ast::TClass{child_id});
  const auto& outer = first.shapes.classes[1];
  check(child_id != outer_id && first.shapes.classes[0].union_ && !outer.union_ &&
        outer.fields.size() == 2 && outer.fields[1] == in.qualified(inner_type, ast::Cv::const_),
        "the field names the actual published child record and retains its qualifier");
  const std::string_view anchors[]{"struct", "count", "union", "value", "bytes", "storage", "Outer"};
  for (std::size_t i = 0; i < first.declared.size(); ++i)
    check(warm.byte_offset(edited, first.declared[i].second) == initial.find(anchors[i]),
          "nested record declarations retain lexical source order and tokens");
  const auto object = warm.get<pl::Tu>({edited}).object;
  check(object && object->symbols.empty(), "inline records in a typedef emit no native symbols");

  const auto& union_front = warm.get<pl::TuFront>(control);
  check(!union_front.has_errors() && union_front.shapes.classes.size() == 2 &&
        !union_front.shapes.classes[0].union_ && union_front.shapes.classes[1].union_ &&
        warm.get<Probe>(control) == union_layout,
        "the enclosing union retains zero member offsets and the full named struct size");
  const auto control_object = warm.get<pl::Tu>({control}).object;
  check(control_object && control_object->symbols.empty(), "neither kind of enclosing record emits a native symbol");
  const auto control_runs = warm.db().runs<pl::TuSema>(control);

  install(warm, edited, changed);
  pl::Session cold;
  install(cold, edited, changed);
  const auto& updated = warm.get<pl::TuFront>(edited);
  check(!updated.has_errors() && updated.shapes.classes.size() == 2 && updated.declared.size() == 7 &&
        updated.shapes.classes[0].entity == child_id && updated.shapes.classes[1].entity == outer_id &&
        updated.declared.back().first == alias_id && warm.get<Probe>(edited) == after &&
        cold.get<Probe>(edited) == after && warm.get<pl::Tu>({edited}).object == object &&
        cold.get<pl::Tu>({edited}).object == object,
        "a child field edit keeps the nominal types and updates both layouts equally cold and resident");

  const std::string collision = "typedef struct { int storage; union { int value; } storage; } Outer;\n";
  pl::Session invalid;
  for (auto* session : {&warm, &invalid}) {
    install(*session, edited, collision);
    const auto& duplicate = session->get<pl::TuFront>(edited);
    check(duplicate.has_errors() && duplicate.shapes.classes.empty() && duplicate.messages.size() == 1 &&
          duplicate.messages.front().offset == collision.rfind("storage") &&
          duplicate.messages.front().notes.size() == 1 && duplicate.messages.front().notes.front().source &&
          duplicate.messages.front().notes.front().source->first.column == collision.find("storage") + 1 &&
          !session->get<pl::Tu>({edited}).object,
          "a duplicate enclosing member cites both names and cannot publish either shape or an object");
  }
  install(warm, edited, initial);
  const auto& restored = warm.get<pl::TuFront>(edited).shapes.classes;
  check(restored.size() == 2 && restored.front().entity == child_id && restored.back().entity == outer_id &&
        warm.get<pl::Tu>({edited}).object == object && warm.get<Probe>(edited) == before &&
        warm.get<pl::Tu>({control}).object == control_object &&
        warm.get<Probe>(control) == union_layout &&
        warm.db().runs<pl::TuSema>(control) == control_runs,
        "repair restores the initial layout and keeps the other translation unit cached");

  const std::string pair = "typedef struct { struct { int key; } first; struct { int key; } second; } Pair;\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) -> std::optional<std::array<ast::Fp128, 8>> {
    install(session, edited, text);
    const auto& siblings = session.get<pl::UnitShapes>(edited).classes;
    const auto& front = session.get<pl::TuFront>(edited);
    auto& intern = session.interners();
    if (front.has_errors() || siblings.size() != 3 || siblings[0].entity == siblings[1].entity ||
        siblings[2].fields.size() != 2 || front.declared.size() != 8 ||
        siblings[2].fields[0] != intern.intern_type(ast::TClass{siblings[0].entity}) ||
        siblings[2].fields[1] != intern.intern_type(ast::TClass{siblings[1].entity}) ||
        session.get<Probe>(edited) != Probe::Value{{4, 4, 0}, {4, 4, 0}, {8, 4, 0, 4}}) return std::nullopt;
    const std::string_view sites[]{"struct", "struct", "key", "first", "struct", "key", "second", "Pair"};
    std::array<ast::Fp128, 8> ids;
    std::size_t from = 0;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      const auto offset = text.find(sites[i], from);
      if (offset == std::string::npos || session.byte_offset(edited, front.declared[i].second) != offset)
        return std::nullopt;
      ids[i] = intern.entities.fp(front.declared[i].first);
      from = offset + sites[i].size();
    }
    return ids;
  };
  const auto matching = inspect(warm, pair);
  check(matching && (*matching)[1] != (*matching)[4] && (*matching)[2] != (*matching)[5],
        "identical children and like-named fields have distinct identities and lexical source sites");
  auto modified = pair;
  modified.insert(modified.rfind("int key"), "unsigned ");
  const auto revised = inspect(warm, modified);
  pl::Session fresh;
  check(matching && revised && revised == inspect(fresh, modified) &&
        (*matching)[1] == (*revised)[1] && (*matching)[2] == (*revised)[2] &&
        (*matching)[4] == (*revised)[4] && (*matching)[5] != (*revised)[5],
        "an equal-size field edit updates the second member without disturbing its sibling or either child type");
}

// #3868, #4420. N3096 §§6.6, 6.7.2.1, 6.7.2.3 and 6.7.6.2.
// Adapt 631bda2d8 to both direct tags and visible record synonyms.
void record_array_extents(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  using Stride = c23_tentative_object_test::RecordArrayStrideProbe;
  const auto open = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/rack/consumer.c", std::move(text), "consumer.o", {}, config);
  };
  {
    pl::Session session;
    open(session, "#define TABLE_SIZE (852 + 592)\n"
                  "typedef struct { unsigned char op; unsigned char bits; unsigned short value; } Code;\n"
                  "struct State { unsigned short work[288]; Code codes[TABLE_SIZE]; int sane; };\n");
    const auto& native = session.get<pl::Tu>({tu});
    check(native.object && native.object->symbols.empty() && session.get<Stride>(tu) == 4 &&
          session.get<Probe>(tu) == Probe::Value{{4, 2, 0, 1, 2}, {6356, 4, 0, 576, 6352}},
          "a macro-computed table of 1444 four-byte records ends immediately before the int field");
  }
  struct Snapshot {
    ast::Fp128 element, outer, member, array;
    bool operator==(const Snapshot&) const = default;
  };
  for (const bool tagged : {false, true}) {
    const std::string field = tagged ? "const struct Cell nodes[COUNT];" : "ObservedCell nodes[COUNT];";
    const auto root = "#include \"element.h\"\n#include \"count.h\"\nstruct Rack { char start; " + field + " char tail; };\n";
    const auto element = [&](pl::Session& session, bool wide) {
      const auto text = std::format("typedef struct {}{{ {} mark; char flag; }} Cell;\ntypedef const Cell ObservedCell;\n",
                                    tagged ? "Cell " : "", wide ? "long long" : "int");
      session.db().set<pp::FileContent>(pp::path_id("/rack/element.h"), text);
    };
    const auto bound = [](pl::Session& session, std::string_view expression) {
      session.db().set<pp::FileContent>(pp::path_id("/rack/count.h"), std::format("#define COUNT {}\n", expression));
    };
    const auto observe = [&](pl::Session& session, bool wide, unsigned count) -> std::optional<Snapshot> {
      const auto& front = session.get<pl::TuFront>(tu);
      const auto& shapes = front.shapes.classes;
      const auto& native = session.get<pl::Tu>({tu});
      if (front.has_errors() || shapes.size() != 2 || shapes[1].fields.size() != 3 || front.declared.size() < 4 ||
          !native.object || !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
      auto& in = session.interners();
      const auto array = shapes[1].fields[1];
      if (!in.types.is<ast::TArray>(array)) return std::nullopt;
      const auto elem = in.types.get<ast::TArray>(array).elem;
      const auto nominal = in.intern_type(ast::TClass{shapes[0].entity});
      const auto expected = ast::array_of(in, target, in.qualified(nominal, ast::Cv::const_),
                                          ast::int_value(in, target, target.size_type, count));
      const auto& member = front.declared[front.declared.size() - 2];
      const std::uint64_t align = wide ? 8 : 4;
      const auto stride = 2 * align;
      const auto tail = align + count * stride;
      if (in.types.is<ast::STypedef>(elem) == tagged || in.canonical(array) != expected ||
          session.byte_offset(tu, member.second) != root.find("nodes") ||
          session.byte_offset(tu, front.declared.back().second) != root.find("tail") ||
          session.get<Stride>(tu) != stride ||
          session.get<Probe>(tu) != Probe::Value{{stride, align, 0, align}, {tail + align, align, 0, align, tail}})
        return std::nullopt;
      return Snapshot{in.entities.fp(shapes[0].entity), in.entities.fp(shapes[1].entity),
                      in.entities.fp(member.first), in.types.fp(expected)};
    };
    pl::Session warm;
    open(warm, root);
    element(warm, false);
    bound(warm, "(1 + 2)");
    const auto first = observe(warm, false, 3);
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(first.has_value(), "the following byte is placed at the end of three padded records");
    for (const auto& [wide, count] : {std::pair{true, 3u}, std::pair{true, 4u}, std::pair{false, 4u}}) {
      pl::Session cold;
      open(cold, root);
      for (auto* session : {&warm, &cold}) {
        element(*session, wide);
        bound(*session, count == 3 ? "(1 + 2)" : "sizeof(int)");
      }
      const auto current = observe(warm, wide, count);
      check(first && current && current == observe(cold, wide, count) &&
            first->element == current->element && first->outer == current->outer &&
            (first->array == current->array) == (count == 3) && (first->member == current->member) == (count == 3),
            "the extent controls array identity while both extent and padded element size affect placement");
    }
    for (const auto invalid : {"0", "1 - 2"}) {
      bound(warm, invalid);
      const auto& bad = warm.get<pl::TuFront>(tu);
      check(bad.has_errors() && bad.messages.size() == 1 && bad.shapes.classes.empty() &&
            bad.messages.front().offset == root.find("COUNT") && !warm.get<pl::Tu>({tu}).object,
            "a nonpositive bound identifies the macro use and suppresses the previous object");
    }
    bound(warm, "3");
    check(first && observe(warm, false, 3) == first && warm.get<pl::Tu>({tu}).object == object,
          "a literal repair restores the original computed extent, identities and symbol-free object");
  }
}

// #3654, N3096 §§6.2.3, 6.7.2.1, 6.7.2.3 and 6.7.8.
// Adapt 16ae9c81a to compare warm and fresh observations on each header revision.
void by_value_record_typedef_members(const ast::Target& target, ast::Compatibility mode) {
  using RecordLayoutProbe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr auto file = "/c23-record-typedef-member/record-members.c";
  constexpr auto header = "/c23-record-typedef-member/payload.h";
  constexpr auto root =
      "#include \"payload.h\"\n"
      "struct Container {\n"
      "  char Cell;\n"
      "  const Cell left;\n"
      "  Note note;\n"
      "  Word word;\n"
      "  char end;\n"
      "};\n"
      "struct Container { char Cell; struct Cell const left; Note note; Word word; char end; };\n";
  const std::string aliases =
      "typedef struct Cell Cell;\n"
      "typedef struct { int bits; } Note;\n"
      "typedef union { unsigned int raw; unsigned short code; } Word;\n";
  const auto narrow = aliases + "struct Cell { char mark; int serial; };\n";
  const auto wide = aliases + "struct Cell { char mark; long long serial; };\n";
  const auto set_header = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto init = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, root, "record-members.o", {}, std::move(config));
    set_header(session, std::move(text));
  };
  pl::Session resident;
  init(resident, narrow);
  const auto& first = resident.get<pl::TuFront>(tu);
  const auto& shapes = first.shapes.classes;
  if (first.has_errors() || shapes.size() != 4 || shapes.back().fields.size() != 5) {
    check(false, std::format("publish the three inner records and one compatible outer record on {}", target.triple));
    return;
  }
  const auto inner = shapes[2].entity;
  const auto outer = shapes[3].entity;
  auto& in = resident.interners();
  const auto& fields = shapes.back().fields;
  const auto named = in.intern_type(ast::TClass{inner});
  const auto note = in.intern_type(ast::TClass{shapes[0].entity});
  const auto word = in.intern_type(ast::TClass{shapes[1].entity});
  const auto original = resident.get<pl::Tu>({tu}).object;
  const auto identities = [](pl::Session& session) {
    std::vector<ast::Fp128> ids;
    for (const auto& shape : session.get<pl::UnitShapes>(tu).classes)
      ids.push_back(session.interners().entities.fp(shape.entity));
    return ids;
  };
  const auto first_ids = identities(resident);
  check(!shapes[0].union_ && shapes[1].union_ && !shapes[2].union_ && !shapes[3].union_ &&
        in.types.is<ast::STypedef>(fields[1]) && in.canonical(fields[1]) == in.qualified(named, ast::Cv::const_) &&
        in.types.is<ast::STypedef>(fields[2]) && in.canonical(fields[2]) == note &&
        in.types.is<ast::STypedef>(fields[3]) && in.canonical(fields[3]) == word &&
        resident.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{24, 4, 0, 4, 12, 16, 20} &&
        original && original->symbols.empty(),
        "retain nominal type, written typedef, CV and complete geometry for each alias field");

  set_header(resident, wide);
  pl::Session fresh;
  init(fresh, wide);
  const auto& changed = resident.get<pl::TuFront>(tu);
  const auto geometry = resident.get<RecordLayoutProbe>(tu);
  check(!changed.has_errors() && changed.shapes.classes.size() == 4 &&
        changed.shapes.classes[2].entity == inner && changed.shapes.classes.back().entity == outer &&
        identities(resident) == first_ids && identities(fresh) == first_ids &&
        geometry == RecordLayoutProbe::Value{40, 8, 0, 8, 24, 28, 32} && fresh.get<RecordLayoutProbe>(tu) == geometry &&
        resident.get<pl::Tu>({tu}).object == original && fresh.get<pl::Tu>({tu}).object == original,
        "an inner header layout edit preserves both identities and agrees with the cold enclosing layout");

  set_header(resident, aliases);
  pl::Session failed;
  init(failed, aliases);
  for (auto* session : {&resident, &failed}) {
    const auto& incomplete = session->get<pl::TuFront>(tu);
    check(incomplete.has_errors() && incomplete.shapes.classes.empty() && incomplete.messages.size() == 1 &&
          incomplete.messages.front().text == "C record member has incomplete type" &&
          incomplete.messages.front().where.ends_with("record-members.c:4:9") &&
          incomplete.messages.front().notes.size() == 1 && incomplete.messages.front().notes.front().source &&
          incomplete.messages.front().notes.front().source->first.line == 1 &&
          incomplete.messages.front().notes.front().source->first.column == 21 &&
          !session->get<pl::Tu>({tu}).object,
          "an incomplete alias reports the use and earlier typedef without stale shape or object");
  }

  pl::Session repaired;
  init(repaired, narrow);
  set_header(resident, narrow);
  const auto& restored = resident.get<pl::TuFront>(tu);
  check(!restored.has_errors() && restored.shapes.classes.size() == 4 && restored.shapes.classes[2].entity == inner &&
        restored.shapes.classes.back().entity == outer &&
        identities(resident) == first_ids && identities(repaired) == first_ids &&
        repaired.get<RecordLayoutProbe>(tu) == resident.get<RecordLayoutProbe>(tu) &&
        repaired.get<pl::Tu>({tu}).object == original &&
        resident.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{24, 4, 0, 4, 12, 16, 20} &&
        resident.get<pl::Tu>({tu}).object == original,
        "restoring the header restores the original layout, identities and symbol-free object");
}

// N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3 (#3530). Adapt ef8cdc7a9
// to two kinds of header changes: layout alone and nominal type alone.
void nested_record_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId sibling{1};
  constexpr auto header = "/nested/shape.h";
  const std::string records =
      "struct Element { BASE count; char tail; }; struct Alternate { int count; char tail; };\n"
      "typedef int Element;\n"
      "struct Box { char head; const struct PICK first; Element gap; struct Element volatile second; char end; };\n";
  const std::string initial = "#define BASE int\n#define PICK Element\n";
  const std::string wide = "#define BASE long long\n#define PICK Element\n";
  const std::string alternate = "#define BASE int\n#define PICK Alternate\n";
  const auto setup = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "/nested/use.c", "#include \"shape.h\"\n" + records, "use.o", {}, config);
    session.set_source(sibling, "/nested/other.c", initial + records, "other.o", {}, config);
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  // The three tags and all five fields of Box have source identities.
  using Ids = std::array<ast::Fp128, 8>;
  const auto inspect = [&](pl::Session& session, pl::TuId id, unsigned selected,
                           const Probe::Value& expected) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (front.has_errors() || front.declared.size() != 12 || !native.object || !native.errors.empty() ||
        !native.object->symbols.empty() || session.get<Probe>(id) != expected) return std::nullopt;
    const auto& classes = session.get<pl::UnitShapes>(id).classes;
    if (classes.size() != 3 || classes[2].fields.size() != 5) return std::nullopt;
    const auto& fields = classes[2].fields;
    auto& in = session.interners();
    const auto first = in.intern_type(ast::TClass{classes[selected].entity});
    const auto second = in.intern_type(ast::TClass{classes[0].entity});
    if (fields[1] != in.qualified(first, ast::Cv::const_) || fields[3] != in.qualified(second, ast::Cv::volatile_) ||
        in.canonical(fields[2]) != ast::builtin(in, ast::Builtin::int_)) return std::nullopt;
    Ids ids;
    for (std::size_t i = 0; i < classes.size(); ++i) ids[i] = in.entities.fp(classes[i].entity);
    for (std::size_t i = 0; i < fields.size(); ++i) ids[3 + i] = in.entities.fp(front.declared[7 + i].first);
    return ids;
  };
  const Probe::Value small{28, 4, 0, 4, 12, 16, 24}, large{56, 8, 0, 8, 24, 32, 48};
  pl::Session warm;
  setup(warm, initial);
  const auto original = inspect(warm, tu, 0, small);
  const auto other = inspect(warm, sibling, 0, small);
  check(original && other && (*original)[0] != (*other)[0] && (*original)[2] != (*other)[2],
        "each TU places qualified nested records with their full tail padding and distinct tag identities");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  const auto cold = [&](const std::string& text, unsigned selected, const Probe::Value& expected) {
    pl::Session fresh;
    setup(fresh, text);
    return inspect(fresh, tu, selected, expected);
  };
  const auto edit = [&](std::string text) {
    warm.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  edit(wide);
  check(original && inspect(warm, tu, 0, large) == original && cold(wide, 0, large) == original,
        "widening only the inner field invalidates the outer layout and preserves tag and outer member identities");
  edit(initial);
  check(original && inspect(warm, tu, 0, small) == original, "narrowing the inner record restores the offsets");
  edit(alternate);
  auto changed = inspect(warm, tu, 1, small);
  check(original && changed && changed == cold(alternate, 1, small) && (*changed)[4] != (*original)[4],
        "switching between equal-layout tags changes the selected member's identity and matches cold");
  if (original && changed) {
    (*changed)[4] = (*original)[4];
    check(changed == original, "the type substitution leaves every tag and unrelated outer member intact");
  }
  edit("#define BASE int\n#define PICK Missing\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().where.ends_with("use.c:4:31") && warm.get<Probe>(tu).empty() &&
        !warm.get<pl::Tu>({tu}).object,
        "the missing tag reports its struct specifier and withdraws the stale shape and object");
  edit(initial);
  check(original && inspect(warm, tu, 0, small) == original && cold(initial, 0, small) == original,
        "repair restores the original nominal member type, identities and layout");
  check(other && inspect(warm, sibling, 0, small) == other && warm.db().runs<pl::TuSema>(sibling) == runs,
        "inner record edits do not reanalyze an unrelated translation unit");
}

// #4405. N3096 §§6.2.7, 6.7.2.3. Clang retains the first Pack
// definition even when the second names a different nested structure.
void nested_tag_mismatch(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto file = "/pack/use.c";
  constexpr auto header = "/pack/types.h";
  const std::string root =
      "#include \"types.h\"\n"
      "unsigned long extent(void) { return sizeof(struct Pack); }\n"
      "int read_count(struct Pack *p) { return p->item.count; }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, bool wide) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& records = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 2 || records.size() != 3) return false;
    auto& in = session.interners();
    const auto first = in.intern_type(ast::TClass{records[0].entity});
    const auto second = in.intern_type(ast::TClass{records[1].entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto layout = wide ? Probe::Value{{4, 4, 0}, {8, 8, 0}, {8, 4, 0, 4}}
                             : Probe::Value{{4, 4, 0}, {4, 4, 0}, {8, 4, 0, 4}};
    if (in.same_type(first, second) || records[2].fields != std::vector{first, integer} ||
        session.get<Probe>(tu) != layout) return false;
    const auto& tree = in.ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto value = tree.get<ast::Return>(stmts.front().id).value.id;
    if (!tree.is<ast::Literal>(value)) return false;
    const auto folded = tree.get<ast::Literal>(value);
    const auto size = ast::builtin(in, target.size_type);
    return folded.info.type == size && folded.value == ast::int_value(in, target, size, 8);
  };
  pl::Session warm;
  warm.set_source(tu, file, root, "pack.o", {}, config);
  const auto edit = [&](bool wide, std::string_view tag, std::string_view marker, bool accept) {
    const auto text = std::format(
        "struct Unit {{ int count; }};\nstruct Lot {{ {}; }};\n"
        "struct Pack {{ struct Unit item; int marker; }};\n"
        "struct Pack {{ struct {} item; {} marker; }};\n", wide ? "long other" : "int count", tag, marker);
    pl::Session cold;
    cold.set_source(tu, file, root, "pack.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (accept) {
        check(!front.has_errors() && inspect(*session, wide) && session->get<pl::Tu>({tu}).object,
              "Pack keeps the original Unit field, count access and size while Lot retains its own layout");
      } else {
        check(front.has_errors() && front.shapes.classes.empty() && front.messages.size() == 1 &&
              front.messages.front().where.ends_with("types.h:4:8") && front.messages.front().notes.size() == 1 &&
              front.messages.front().notes.front().source && front.messages.front().notes.front().source->file == header &&
              front.messages.front().notes.front().source->first.line == 3 &&
              front.messages.front().notes.front().source->first.column == 8 && !session->get<pl::Tu>({tu}).object,
              "a conflicting definition reports both Pack identifiers and withdraws the object");
      }
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "resident edits to the second definition agree with cold compilation");
  };
  edit(false, "Unit", "int", true);
  const auto original = warm.get<pl::Tu>({tu}).object;
  const bool clang = mode == ast::Compatibility::clang;
  edit(false, "Lot", "int", clang);
  edit(true, "Lot", "int", clang);
  edit(true, "Lot const", "int", false);
  edit(true, "Lot", "unsigned int", false);
  edit(true, "Unit", "unsigned int", false);
  edit(false, "Unit", "int", true);
  check(original && original == warm.get<pl::Tu>({tu}).object,
        "repairing the repeated definition restores the original object");
}

// N3096 §§6.2.3, 6.7.2.1/3 and 6.7.2.3 (#3535). Adapt 5fe65ffc3
// to the current declaration, shape and native object queries.
void forward_struct_tags(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId sibling{1};
  const std::string forward = "struct Inner;\n";
  const std::string definition = "struct Inner { int n; char tail; };\n";
  const std::string use = "struct Outer { struct Inner field; char end; };\n";
  const auto install = [&](pl::Session& session, pl::TuId id, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(id, id == tu ? "forward.c" : "sibling.c", std::move(text),
                       id == tu ? "forward.o" : "sibling.o", {}, config);
  };
  pl::Session warm;
  const auto incomplete = [&](pl::TuId id) -> std::optional<ast::EntityId> {
    const auto& front = warm.get<pl::TuFront>(id);
    const auto& native = warm.get<pl::Tu>({id});
    if (front.has_errors() || front.declared.size() != 1 || front.declared.front().first == ast::EntityId::none ||
        warm.byte_offset(id, front.declared.front().second) != forward.find("Inner") ||
        !warm.get<pl::UnitShapes>(id).classes.empty() || !warm.get<Probe>(id).empty() ||
        !native.errors.empty() || !native.object || !native.object->symbols.empty()) return std::nullopt;
    return front.declared.front().first;
  };
  install(warm, tu, forward + forward);
  install(warm, sibling, forward);
  const auto inner = incomplete(tu);
  const auto other = incomplete(sibling);
  check(inner && other && inner != other, "forward tags have one TU-local source anchor, no layout and no symbol");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);

  const auto interleaved = forward + "int Inner(void);\n" + forward + definition + forward + use;
  install(warm, tu, interleaved);
  const auto& ready = warm.get<pl::TuFront>(tu);
  check(!ready.has_errors() && ready.shapes.classes.size() == 2 && ready.shapes.classes.front().entity == inner &&
        ready.declared.size() == 7 && ready.declared.front().first == inner && ready.declared[1].first != inner &&
        warm.byte_offset(tu, ready.declared.front().second) == interleaved.find("Inner") &&
        warm.byte_offset(tu, ready.declared[1].second) == interleaved.find("Inner(void)") &&
        warm.byte_offset(tu, ready.declared[2].second) == interleaved.find("n;"),
        "the ordinary function interleaves the first tag anchor and the members introduced at completion");

  const auto completed = forward + forward + definition + forward + use;
  const auto inspect = [&](pl::Session& session, const std::string& text) -> std::optional<ast::Fp128> {
    install(session, tu, text);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || front.shapes.classes.size() != 2 || front.declared.size() != 6 ||
        front.shapes.classes.front().entity != front.declared.front().first ||
        !inner || session.interners().entities.fp(front.shapes.classes.front().entity) !=
                      warm.interners().entities.fp(*inner) ||
        session.byte_offset(tu, front.declared.front().second) != text.find("Inner") ||
        session.get<Probe>(tu) != Probe::Value{12, 4, 0, 8} || !native.object || !native.object->symbols.empty())
      return std::nullopt;
    return session.interners().entities.fp(front.shapes.classes.back().entity);
  };
  const auto outer = inspect(warm, completed);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(outer.has_value(), "forwards before and after completion retain one shape and usable nested layout");
  const auto valid = forward + definition + use;
  check(outer && inspect(warm, valid) == outer, "a single initial forward suffices");
  pl::Session cold;
  for (auto* session : {&warm, &cold}) {
    install(*session, tu, forward + use + definition);
    const auto& bad = session->get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.shapes.classes.empty() &&
          bad.messages.front().where.ends_with("forward.c:2:16") &&
          bad.messages.front().text == "C record member has incomplete type" &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->first.line == 1 &&
          bad.messages.front().notes.front().source->first.column == 8 &&
          session->get<Probe>(tu).empty() && !session->get<pl::Tu>({tu}).object,
          "moving completion past a by-value use reports both sites and withdraws the layout and object");
  }
  check(outer && inspect(warm, valid) == outer, "moving completion before use repairs the record");
  const auto no_forward = "\n" + definition + use;
  pl::Session fresh;
  check(outer && inspect(warm, no_forward) == outer && inspect(fresh, no_forward) == outer,
        "removing the initial forward moves the anchor to the surviving definition without changing layout");
  install(warm, tu, forward);
  check(inner && incomplete(tu) == inner, "removing completion withdraws the stale shape but retains the tag");
  check(outer && inspect(warm, completed) == outer && warm.get<pl::Tu>({tu}).object == object &&
        other && incomplete(sibling) == other && warm.db().runs<pl::TuSema>(sibling) == runs,
        "restoring completion recovers the original object and leaves the sibling untouched");
}

// #3798. N3096 §§6.7.2.1, 6.7.6.1 and 6.7.8. Replay 227872bcd through
// the common layout query for each target and compatibility profile.
void record_typedef_pointer_members(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::InlineRecordLayoutsProbe;
  const auto specimen = [](std::string_view referent) {
    return std::format("typedef struct Node Node; typedef struct Spare Spare;\n"
                       "typedef const Node Frozen; typedef const volatile {} View;\n"
                       "struct Rack {{ char lead; View *const *volatile slots[2]; int tail; }};\n"
                       "struct Node {{ Frozen *previous; int marker; }};\n"
                       "struct Spare {{ const struct Spare *previous; int marker; }};\n", referent);
  };
  const auto initial = specimen("Node");
  const auto changed = specimen("Spare");
  const InlineRecordLayoutsProbe::Value layout{{32, 8, 0, 8, 24}, {16, 8, 0, 8}, {16, 8, 0, 8}};
  using Fingerprints = std::pair<ast::Fp128, ast::Fp128>;
  const auto observe = [&](pl::Session& session, const std::string& text, std::size_t referent)
      -> std::optional<Fingerprints> {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "rack.c", text, "rack.o", {}, config);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto object = session.get<pl::Tu>({tu}).object;
    const auto& records = front.shapes.classes;
    if (front.has_errors() || records.size() != 3 || records[0].fields.size() != 3 || records[1].fields.size() != 2) {
      check(false, "record pointer synonyms can appear before completion or in the referent's own definition");
      return std::nullopt;
    }
    auto& in = session.interners();
    const auto node = in.intern_type(ast::TClass{records[1].entity});
    const auto pointed = in.qualified(in.intern_type(ast::TClass{records[referent].entity}), ast::Cv::const_volatile);
    const auto chain = ast::pointer_to(in, ast::pointer_to(in, pointed, ast::Cv::const_), ast::Cv::volatile_);
    const auto slots = in.canonical(records.front().fields[1]);
    const auto anchors = std::ranges::count_if(front.declared, [&](const auto& declaration) {
      return session.byte_offset(tu, declaration.second) == text.find("slots");
    });
    check(in.types.is<ast::TArray>(slots) && in.types.get<ast::TArray>(slots).elem == chain &&
          in.canonical(records[1].fields.front()) == ast::pointer_to(in, in.qualified(node, ast::Cv::const_)) &&
          session.get<InlineRecordLayoutsProbe>(tu) == layout && object && object->symbols.empty() && anchors == 1,
          "publish the canonical field and source anchor with pointer layout independent of referent identity");
    return Fingerprints{in.entities.fp(records.front().entity), in.types.fp(slots)};
  };

  pl::Session warm;
  pl::Session cold;
  const auto first = observe(warm, initial, 1);
  const auto rebound = observe(warm, changed, 2);
  const auto fresh = observe(cold, changed, 2);
  const auto edited = warm.get<pl::Tu>({tu}).object;
  check(edited && edited == cold.get<pl::Tu>({tu}).object, "cold and resident retargets agree on native output");
  const auto restored = observe(warm, initial, 1);
  check(first && rebound && first->first == rebound->first && first->second != rebound->second &&
        rebound == fresh && restored == first,
        "retarget an equal-layout referent without changing the enclosing tag and recover its original type on restore");
}

// #3759, N3096 §§6.7.2.1, 6.7.2.3 and 6.7.6.1. Adapt 86708da4a to
// all target/profile pairs, including recovery from an incompatible repeat.
void named_struct_pointer_chains(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::InlineRecordLayoutsProbe;
  using c23_tentative_object_test::PublishedPreviousMemberProbe;
  const auto install = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "chain.c", std::move(text), "chain.o", {}, config);
  };
  const std::string records =
      "struct Node { struct Node *const *volatile previous; int marker; };\n"
      "struct Wrapper { char prefix; struct Node value; const struct Entry *volatile **const slots[2];"
      " struct Entry *next; unsigned char tail; };\n";
  const auto initial = "struct Entry;\n" + records;
  pl::Session warm;
  install(warm, initial);
  const auto& first = warm.get<pl::TuFront>(tu);
  if (first.has_errors() || first.shapes.classes.size() != 2 || first.declared.size() != 10) {
    check(false, "a qualified self pointer chain and a prior incomplete tag produce both enclosing record shapes");
    return;
  }
  const auto entry = first.declared.front().first;
  const auto node = first.shapes.classes.front().entity;
  const auto wrapper = first.shapes.classes.back().entity;
  const auto original_member = warm.get<PublishedPreviousMemberProbe>(tu);
  if (!original_member) {
    check(false, "the self pointer field has its own declaration anchor");
    return;
  }
  const auto before = warm.get<InlineRecordLayoutsProbe>(tu);
  check(before == InlineRecordLayoutsProbe::Value{{16, 8, 0, 8}, {56, 8, 0, 8, 24, 40, 48}} &&
        warm.byte_offset(tu, original_member->at) == initial.find("previous"),
        "all pointer levels use one pointer's ABI size and the field anchor names the declarator");

  auto& in = warm.interners();
  const auto node_type = in.intern_type(ast::TClass{node});
  const auto entry_type = in.intern_type(ast::TClass{entry});
  const auto self = ast::pointer_to(in, ast::pointer_to(in, node_type, ast::Cv::const_), ast::Cv::volatile_);
  const auto base = ast::pointer_to(in, in.qualified(entry_type, ast::Cv::const_), ast::Cv::volatile_);
  const auto chain = ast::pointer_to(in, ast::pointer_to(in, base), ast::Cv::const_);
  const auto wrapper_fields = first.shapes.classes.back().fields;
  check(original_member->type == self && first.shapes.classes.front().fields.size() == 2 &&
        first.shapes.classes.front().fields[0] == self &&
        wrapper_fields.size() == 5 && wrapper_fields[1] == node_type && in.types.is<ast::TArray>(wrapper_fields[2]) &&
        in.types.get<ast::TArray>(wrapper_fields[2]).elem == chain &&
        ast::int_bits(in, in.types.get<ast::TArray>(wrapper_fields[2]).bound).lo == 2 &&
        wrapper_fields[3] == ast::pointer_to(in, entry_type),
        "self, incomplete tag, and one-star fields use the same nominal types with per-level qualifications");

  std::string edited = "struct Entry { long long key; char end; };\n" + records;
  edited.insert(edited.find(" previous"), " *");
  install(warm, edited);
  pl::Session cold;
  install(cold, edited);
  const auto& updated = warm.get<pl::TuFront>(tu);
  const auto member = warm.get<PublishedPreviousMemberProbe>(tu);
  const auto edited_type = ast::pointer_to(in, self);
  const auto after = warm.get<InlineRecordLayoutsProbe>(tu);
  const auto& native = warm.get<pl::Tu>({tu});
  check(!updated.has_errors() && updated.shapes.classes.size() == 3 &&
        updated.shapes.classes[0].entity == entry && updated.shapes.classes[1].entity == node &&
        updated.shapes.classes[2].entity == wrapper && updated.shapes.classes[2].fields == wrapper_fields,
        "completing a referent and adding a star preserve the three nominal record identities");
  check(member && member->entity != original_member->entity && member->type == edited_type &&
        updated.shapes.classes.size() == 3 && updated.shapes.classes[1].fields.size() == 2 &&
        in.canonical(updated.shapes.classes[1].fields[0]) == edited_type &&
        warm.byte_offset(tu, member->at) == edited.find("previous"),
        "the edited member has a distinct typed identity and the written field anchor moves to the new offset");
  check(after == InlineRecordLayoutsProbe::Value{{16, 8, 0, 8}, {16, 8, 0, 8}, {56, 8, 0, 8, 24, 40, 48}} &&
        cold.get<InlineRecordLayoutsProbe>(tu) == after && native.errors.empty() && native.object &&
        native.object->symbols.empty() && cold.get<pl::Tu>({tu}).object == native.object,
        "a cold build agrees with resident layout and symbol-free native output after the edit");
  install(warm, initial + "struct Node { struct Node **previous; int marker; };\n");
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object &&
        !warm.get<PublishedPreviousMemberProbe>(tu), "a conflicting repeat cannot publish stale chain facts");
  install(warm, initial);
  check(warm.get<PublishedPreviousMemberProbe>(tu) == original_member &&
        warm.get<InlineRecordLayoutsProbe>(tu) == before && warm.get<pl::Tu>({tu}).object,
        "repair restores the qualified member identity, source site, layout and object");
}

// N3096 §§6.2.1, 6.7.2.1, 6.7.2.3, 6.7.6.1–2 (#3538, #3542).
// Adapt 8de1402e5 and 95de895aa to the same placement and identity probes.
void pointer_array_member_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const auto install = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "registry.c", std::move(text), "registry.o", {}, config);
  };
  struct Snapshot {
    ast::Fp128 tag, member, type, unchanged;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, bool named, ast::Cv cv,
                           unsigned count, const Probe::Value& expected) -> std::optional<Snapshot> {
    install(session, text);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || front.shapes.classes.empty() || !native.object || !native.object->symbols.empty() ||
        !native.errors.empty() || session.get<Probe>(tu) != expected) return std::nullopt;
    const auto& shape = session.get<pl::UnitShapes>(tu).classes.back();
    if (shape.fields.size() != 4) return std::nullopt;
    auto& in = session.interners();
    const auto find = [&](std::string_view name) {
      for (const auto& [entity, at] : front.declared)
        if (session.byte_offset(tu, at) == text.find(name)) return entity;
      return ast::EntityId::none;
    };
    const auto member = find("slots");
    const auto next = find("next");
    if (member == ast::EntityId::none || next == ast::EntityId::none) return std::nullopt;
    const auto array = [&](ast::QualType element, unsigned size) {
      return ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, size));
    };
    auto base = ast::builtin(in, ast::Builtin::char_);
    if (named) {
      const auto pointee = find(text.contains("Alternate") ? "Alternate" : "Entry");
      if (pointee == ast::EntityId::none) return std::nullopt;
      base = in.intern_type(ast::TClass{pointee});
    }
    const auto pointer = ast::with_cv(ast::pointer_to(in, in.qualified(base, ast::Cv::const_)), cv);
    const auto tail = named ? ast::pointer_to(in, in.intern_type(ast::TClass{shape.entity}))
                            : array(ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)), 2);
    if (shape.fields[1] != array(pointer, count) || shape.fields[2] != tail) return std::nullopt;
    return Snapshot{in.entities.fp(shape.entity), in.entities.fp(member), in.types.fp(shape.fields[1]),
                    in.entities.fp(next)};
  };
  const auto run = [&](const std::string& text, bool named, ast::Cv cv, unsigned count,
                       const Probe::Value& expected, pl::Session& warm) {
    auto current = inspect(warm, text, named, cv, count, expected);
    pl::Session cold;
    check(current && current == inspect(cold, text, named, cv, count, expected),
          "pointer array identity, qualifiers, offsets and object publication match cold");
    return current;
  };
  const auto changed = [](const auto& a, const auto& b) {
    return a && b && a->tag == b->tag && a->unchanged == b->unchanged && a->member != b->member && a->type != b->type;
  };
  using enum ast::Cv;
  pl::Session warm;
  const Probe::Value registry{48, 8, 0, 8, 32, 40};
  const std::string body =
      "struct Registry { int head; const struct Entry *volatile slots[3]; struct Registry *next; char end; };\n";
  const auto before = run("struct Entry;\n" + body, true, volatile_, 3, registry, warm);
  const auto complete = run("struct Entry { double bits; char tail; };\n" + body, true, volatile_, 3, registry, warm);
  const auto implicit = run(body, true, volatile_, 3, registry, warm);
  check(before && before == complete && complete == implicit,
        "explicit, complete and implicit pointees give the same field identities and geometry");
  auto alternate = body;
  alternate.replace(alternate.find("Entry"), 5, "Alternate");
  check(changed(implicit, run(alternate, true, volatile_, 3, registry, warm)),
        "changing a pointee tag alone refreshes just the array field at the same offsets");

  const std::string completed = body + "struct Sibling { struct Entry *value; };\nstruct Entry { int data; };\n";
  install(warm, completed);
  const auto& front = warm.get<pl::TuFront>(tu);
  if (front.has_errors() || front.shapes.classes.size() != 3 || front.declared.size() != 9) {
    check(false, "the implicit tag is reused by a sibling record and by its completion");
  } else {
    const auto entry = front.shapes.classes[2].entity;
    const auto& fields = front.shapes.classes[1].fields;
    auto& in = warm.interners();
    check(front.declared[2].first == entry &&
          warm.byte_offset(tu, front.declared[2].second) == completed.find("Entry") &&
          std::ranges::is_sorted(front.declared, {}, [&](const auto& d) { return warm.byte_offset(tu, d.second); }) &&
          fields.size() == 1 && fields[0] == ast::pointer_to(in, in.intern_type(ast::TClass{entry})),
          "the first tag anchor precedes its field and later uses denote the same nominal type");
  }
  install(warm, "struct Registry { struct Entry *slots[2]; struct Entry invalid; };\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.declared.empty() && bad.messages.size() == 1 &&
        bad.messages.front().notes.size() == 1 && !warm.get<pl::Tu>({tu}).object,
        "the implicit tag remains incomplete for by-value use and no stale record survives");
  check(implicit && inspect(warm, body, true, volatile_, 3, registry) == implicit,
        "repair restores the pointer array with the original implicit tag");

  const auto strings = [](std::string_view cv, unsigned count) {
    return std::format("struct Strings {{ char head; const char *{} slots[{}]; void *next[2]; char end; }};\n",
                       cv, count);
  };
  const Probe::Value short_table{56, 8, 0, 8, 32, 48};
  const auto original = run(strings("volatile", 3), false, volatile_, 3, short_table, warm);
  const auto qualified = run(strings("const", 3), false, const_, 3, short_table, warm);
  const auto extended = run(strings("const", 5), false, const_, 5, {72, 8, 0, 8, 48, 64}, warm);
  check(changed(original, qualified) && changed(qualified, extended),
        "pointer CV alone changes the member type while only the extent edit moves the following void pointer array");
}

// N3096 §§6.2.1/7, 6.7.2.3 and 6.7.8 (#3595). Adapt 96c8e069e
// and 4b3d62a41 to the current tag and field publication queries.
void named_record_typedefs(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  using Aliases = c23_tentative_object_test::PublishedTaggedAliasesProbe;
  constexpr pl::TuId sibling{1};
  const std::string forward = "struct Cell;\n";
  const auto specimen = [](std::string_view type) {
    const auto body = std::format("typedef struct Cell {{ struct Cell *next; {} value; {} flags; }} ", type, type);
    return body + "Cell;\n" + body + "Cell;\n" + body + "View;\n";
  };
  const auto initial = forward + specimen("char");
  const auto expanded = forward + specimen("long long");
  const Probe::Value small{16, 8, 0, 8, 9}, large{24, 8, 0, 8, 16};
  const auto install = [&](pl::Session& session, pl::TuId id, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(id, id == tu ? "cell.c" : "sibling.c", std::move(text),
                       id == tu ? "cell.o" : "sibling.o", {}, config);
  };
  using Ids = std::array<ast::Fp128, 3>;
  const auto inspect = [&](pl::Session& session, pl::TuId id, const std::string& text,
                           const Probe::Value& expected) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (front.has_errors() || !session.get<Aliases>(id) || session.get<Probe>(id) != expected ||
        !native.object || !native.errors.empty() || !native.object->symbols.empty()) return std::nullopt;
    const auto& shape = front.shapes.classes.front();
    auto& in = session.interners();
    if (shape.fields.size() != 3 || shape.entity != front.declared[0].first ||
        shape.fields[0] != ast::pointer_to(in, in.intern_type(ast::TClass{shape.entity}))) return std::nullopt;
    const std::array offsets{text.find("Cell"), text.find("next"), text.find("value"), text.find("flags"),
                             text.find("} Cell") + 2, text.find("View")};
    for (std::size_t i = 0; i != offsets.size(); ++i)
      if (session.byte_offset(id, front.declared[i].second) != offsets[i]) return std::nullopt;
    return Ids{in.entities.fp(shape.entity), in.entities.fp(front.declared[4].first),
               in.entities.fp(front.declared[5].first)};
  };
  pl::Session warm, cold;
  install(warm, tu, initial);
  install(warm, sibling, initial);
  const auto first = inspect(warm, tu, initial, small);
  const auto other = inspect(warm, sibling, initial, small);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first && other && (*first)[0] != (*other)[0] && (*first)[1] != (*other)[1] && (*first)[2] != (*other)[2],
        "a forward, self pointer, matching repeat and new alias yield one shape with TU-local anchors");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  // The first View may be an ordinary synonym rather than a repeated
  // body. Only its source anchor changes when that line appears or goes.
  auto earlier = initial;
  earlier.insert(earlier.rfind("typedef struct"), "typedef Cell View;\n");
  const auto spelling = [&](const std::string& text) {
    pl::Session fresh;
    install(fresh, tu, text);
    install(warm, tu, text);
    return first && inspect(warm, tu, text, small) == first && inspect(fresh, tu, text, small) == first;
  };
  check(earlier.find("View") < initial.find("View") && spelling(earlier),
        "the single View declaration follows the earlier synonym in warm and cold sessions");
  check(spelling(initial), "removing the synonym restores View at the repeated body without changing its identity");
  const auto direct = specimen("char");
  install(warm, tu, direct);
  check(first && inspect(warm, tu, direct, small) == first, "the typedef definition can itself introduce the tag");
  install(warm, tu, expanded);
  install(cold, tu, expanded);
  check(first && inspect(warm, tu, expanded, large) == first && inspect(cold, tu, expanded, large) == first,
        "changing field widths refreshes layout and preserves the tag and both aliases");
  install(warm, tu, expanded + "typedef struct Cell { int value; } Conflict;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.declared.empty() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().where.ends_with("cell.c:5:16") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 2 &&
        bad.messages.front().notes.front().source->first.column == 16 && !warm.get<pl::Tu>({tu}).object,
        "a conflicting body notes the first definition even when an earlier forward anchors the tag");
  install(warm, tu, forward);
  const auto& removed = warm.get<pl::TuFront>(tu);
  check(first && !removed.has_errors() && removed.shapes.classes.empty() && removed.declared.size() == 1 &&
        warm.interners().entities.fp(removed.declared.front().first) == first->front(),
        "removing completion preserves only the original tag");
  install(warm, tu, initial);
  check(first && inspect(warm, tu, initial, small) == first && warm.get<pl::Tu>({tu}).object == object &&
        other && inspect(warm, sibling, initial, small) == other && warm.db().runs<pl::TuSema>(sibling) == runs,
        "repair recovers the original identities and object without reanalyzing a sibling");
}

// N3096 §§6.2.3, 6.7.2.3 and 6.7.6.1 (#3544). The tag, equally
// spelled pointer alias and adjusted prototype keep distinct source sites.
void named_pointer_alias_edits(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const std::string declarations =
      "typedef const struct Node *Node;\ntypedef Node View;\nint probe(View const);\n";
  const std::string definition = "struct Node { int value[WIDTH]; };\n";
  const auto complete = declarations + definition + "typedef const struct Node *Node;\nint probe(Node);\n";
  const auto install = [&](pl::Session& session, const std::string& text, unsigned width) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "/nodes/node.c", "#include \"shape.h\"\n" + text, "node.o", {}, config);
    session.db().set<pp::FileContent>(pp::path_id("/nodes/shape.h"), std::format("#define WIDTH {}\n", width));
  };
  using Ids = std::array<ast::Fp128, 5>;
  const auto inspect = [&](pl::Session& session, const std::string& text, unsigned width) -> std::optional<Ids> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.declared.size() != (width ? 5u : 4u) || sema.unit.entities.size() != 1 ||
        !native.object || !native.errors.empty() || !native.object->symbols.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto tag = sema.declared.front().first;
    const auto& fn = sema.unit.entities.front();
    const auto type = in.canonical(fn.type);
    const auto params = in.seqs.elements(in.types.get<ast::TFunction>(type).params);
    const auto node = in.intern_type(ast::TClass{tag});
    if (params.size() != 1 || params[0] != ast::pointer_to(in, in.qualified(node, ast::Cv::const_)))
      return std::nullopt;
    if (width) {
      if (sema.shapes.classes.size() != 1 || sema.shapes.classes.front().entity != tag ||
          session.get<Probe>(tu) != Probe::Value{4 * width, 4, 0}) return std::nullopt;
    } else if (!sema.shapes.classes.empty()) return std::nullopt;
    const auto root = "#include \"shape.h\"\n" + text;
    const std::array anchors{root.find("Node"), root.find("*Node") + 1, root.find("View"), root.find("probe")};
    Ids result;
    for (std::size_t i = 0; i != anchors.size(); ++i) {
      const auto site = std::ranges::find_if(sema.declared, [&](const auto& declaration) {
        return session.byte_offset(tu, declaration.second) == anchors[i];
      });
      if (site == sema.declared.end() || (i == 3 && site->first != fn.id)) return std::nullopt;
      result[i] = in.entities.fp(site->first);
    }
    if (result[0] == result[1] || result[1] == result[2]) return std::nullopt;
    result.back() = in.types.fp(type);
    return result;
  };
  pl::Session warm;
  install(warm, declarations, 2);
  const auto initial = inspect(warm, declarations, 0);
  check(initial.has_value(), "a pointer typedef introduces a tag without layout or native symbols");
  for (const auto& text : {definition + declarations, complete}) {
    install(warm, text, 2);
    check(initial && inspect(warm, text, 2) == initial,
          "completion order changes the tag anchor but preserves both pointer aliases and the adjusted prototype");
  }
  const auto object = warm.get<pl::Tu>({tu}).object;
  for (unsigned width : {3u, 2u}) {
    pl::Session cold;
    install(cold, complete, width);
    warm.db().set<pp::FileContent>(pp::path_id("/nodes/shape.h"), std::format("#define WIDTH {}\n", width));
    check(initial && inspect(warm, complete, width) == initial && inspect(cold, complete, width) == initial &&
          warm.get<pl::Tu>({tu}).object == object, "a header edit refreshes only the pointed-to layout as in cold");
  }
  install(warm, complete + "struct Other { int value[WIDTH]; }; typedef const struct Other *Node;\n", 2);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 2 &&
        bad.messages.front().notes.front().source->first.column == 28 && !warm.get<pl::Tu>({tu}).object,
        "an equally sized distinct pointee cannot replace the earlier ordinary Node alias");
  install(warm, complete, 2);
  check(initial && inspect(warm, complete, 2) == initial && warm.get<pl::Tu>({tu}).object == object,
        "repair restores the original alias, function type and object");
}

// #4518. N3096 §§6.2.1, 6.2.3 and 6.7.2.3. The implicit Payload
// tag is declared once, before either field that uses its pointer type.
void record_link_lists(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const auto open = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/links/use.c", "#include \"node.h\"\n", "use.o", {}, config);
  };
  const auto inspect = [](pl::Session& session, const std::string& text, unsigned offset) {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    constexpr std::array names{"Node", "pad", "id", "prev", "next", "Payload", "first", "last"};
    if (front.has_errors() || front.declared.size() != names.size() || front.shapes.classes.size() != 1 ||
        !native.object || !native.object->symbols.empty() || !native.errors.empty() ||
        session.get<Probe>(tu) != Probe::Value{offset + 32, 8, 0, offset - 4, offset, offset + 8,
                                              offset + 16, offset + 24}) return false;
    for (unsigned i = 0; i < names.size(); ++i)
      if (session.byte_offset(tu, front.declared[i].second) != text.find(names[i])) return false;
    auto& in = session.interners();
    const auto self = ast::pointer_to(in, in.intern_type(ast::TClass{front.declared[0].first}));
    const auto payload = ast::pointer_to(in, in.intern_type(ast::TClass{front.declared[5].first}));
    const auto& fields = front.shapes.classes.front().fields;
    return self != payload && fields.size() == 6 && fields[2] == self && fields[3] == self &&
           fields[4] == payload && fields[5] == payload;
  };
  pl::Session warm;
  open(warm);
  for (unsigned width : {1u, 25u, 0u, 1u}) {
    const auto text = std::format("struct Node {{ char pad[{}]; int id; struct Node *prev, *next; "
                                  "struct Payload *first, *{}; }};\n", width ? width : 25, width ? "last" : "first");
    pl::Session cold;
    open(cold);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id("/links/node.h"), text);
      if (width) {
        check(inspect(*session, text, width == 1 ? 8 : 32), "each grouped link follows its current record layout");
      } else {
        const auto& bad = session->get<pl::TuFront>(tu);
        check(bad.has_errors() && bad.messages.size() == 1 && !session->get<pl::Tu>({tu}).object &&
              bad.messages.front().source && bad.messages.front().source->first.column == text.rfind("first") + 1 &&
              bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
              bad.messages.front().notes.front().source->first.column == text.find("first") + 1,
              "a duplicate after tag introduction retains both physical name sites");
      }
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object, "link list edits match cold after repair");
  }
}

// #4458. N3096 §§6.7.2.1, 6.7.6.1 and 6.7.8. A pointer typedef
// supplies the complete type of every direct declarator in the list.
void pointer_alias_lists(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const std::string prefix = "typedef const int *Data; typedef int (*Hook)(int);\n";
  const auto grouped = prefix + "struct Slots { Data const left, right; Hook first, spare; };\n";
  const auto split = prefix + "struct Slots { Data const left; Data const right; Hook first; Hook spare; };\n";
  const auto duplicate = prefix + "struct Slots { Data const left, right; Hook first, first; };\n";
  const auto open = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/slots/read.c", "#include \"slots.h\"\n", "read.o", {}, config);
  };
  const auto edit = [](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id("/slots/slots.h"), text);
  };
  using Members = std::array<ast::Fp128, 4>;
  const auto inspect = [](pl::Session& session, const std::string& text) -> std::optional<Members> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || front.shapes.classes.size() != 1 || front.declared.size() != 5 ||
        !native.object || !native.object->symbols.empty() ||
        session.get<Probe>(tu) != Probe::Value{32, 8, 0, 8, 16, 24}) return std::nullopt;
    auto& in = session.interners();
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto data = ast::pointer_to(in, ast::with_cv(integer, ast::Cv::const_), ast::Cv::const_);
    const auto hook = ast::pointer_to(in, ast::function_type(in, integer, std::array{integer},
                                                            {.linkage = ast::LangLinkage::c}));
    const auto& fields = session.get<pl::UnitShapes>(tu).classes.front().fields;
    constexpr std::array names{"left", "right", "first", "spare"};
    Members members;
    if (fields.size() != names.size()) return std::nullopt;
    for (std::size_t i = 0; i < names.size(); ++i) {
      const auto& [entity, loc] = front.declared[i + 1];
      if (!in.types.is<ast::STypedef>(fields[i]) || in.canonical(fields[i]) != (i < 2 ? data : hook) ||
          session.byte_offset(tu, loc) != text.find(names[i])) return std::nullopt;
      members[i] = in.entities.fp(entity);
    }
    if (members[0] == members[1] || members[2] == members[3]) return std::nullopt;
    return members;
  };
  pl::Session warm;
  open(warm);
  edit(warm, split);
  const auto original = inspect(warm, split);
  for (const auto& text : {grouped, duplicate, grouped}) {
    pl::Session cold;
    open(cold);
    for (auto* session : {&warm, &cold}) {
      edit(*session, text);
      if (text == grouped) {
        check(original && inspect(*session, text) == original, "grouped fields retain separate identities and offsets");
      } else {
        const auto& bad = session->get<pl::TuFront>(tu);
        check(bad.has_errors() && bad.messages.size() == 1 && bad.shapes.classes.empty() &&
              bad.messages.front().text == "duplicate C record member name" &&
              bad.messages.front().where.ends_with("slots.h:2:52") && bad.messages.front().notes.size() == 1 &&
              bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 2 &&
              bad.messages.front().notes.front().source->first.column == 45 && !session->get<pl::Tu>({tu}).object,
              "duplicate callback names identify both declarations and invalidate the record");
      }
    }
  }
}

// N3096 §§6.7.2.1, 6.7.3 and 6.7.6.1–2 (#3601). Adapt 14db5c0f4
// to check a callback signature independently of pointer CV and array extent.
void pointer_alias_members(const ast::Target& target) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const auto specimen = [](std::string_view cv, unsigned count) {
    return std::format("#include \"call.h\"\ntypedef const char *Label; typedef void *Original; typedef Original Handle;\n"
                       "struct Rack {{ char mark; Label {0} label; Handle slots[{1}]; Dispatch call; int tail; }};\n"
                       "struct Rack {{ char mark; const char *{0} label; void *slots[{1}]; Dispatch call; int tail; }};\n",
                       cv, count);
  };
  const auto initial = specimen("volatile", 2);
  const auto changed = specimen("const", 3);
  const auto install = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.target = &target;
    config.standard = ycxx::lex::SourceStandard::c23;
    session.set_source(tu, "/rack/use.c", std::move(text), "use.o", {}, config);
  };
  const auto signature = [](pl::Session& session, std::string_view parameter) {
    session.db().set<pp::FileContent>(pp::path_id("/rack/call.h"),
                                      std::format("typedef int (*Dispatch)({});\n", parameter));
  };
  using Ids = std::array<ast::Fp128, 6>;
  const auto inspect = [&](pl::Session& session, ast::Builtin arg, ast::Cv cv, unsigned count) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    const Probe::Value expected = count == 2 ? Probe::Value{48, 8, 0, 8, 16, 32, 40}
                                             : Probe::Value{56, 8, 0, 8, 16, 40, 48};
    if (front.has_errors() || front.shapes.classes.size() != 1 || front.declared.size() != 6 ||
        !native.object || !native.object->symbols.empty() || session.get<Probe>(tu) != expected) return std::nullopt;
    const auto& fields = session.get<pl::UnitShapes>(tu).classes.front().fields;
    auto& in = session.interners();
    const auto fn = ast::function_type(in, ast::builtin(in, ast::Builtin::int_), std::array{ast::builtin(in, arg)},
                                       {.linkage = ast::LangLinkage::c});
    const auto label = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_));
    const auto handle = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto extent = ast::int_value(in, target, target.size_type, count);
    if (fields.size() != 5 || !in.types.is<ast::STypedef>(fields[1]) || !in.types.is<ast::STypedef>(fields[3]) ||
        in.canonical(fields[1]) != ast::with_cv(label, cv) || in.canonical(fields[3]) != ast::pointer_to(in, fn) ||
        !in.types.is<ast::TArray>(fields[2]) || !in.types.is<ast::STypedef>(in.types.get<ast::TArray>(fields[2]).elem) ||
        in.canonical(fields[2]) != ast::array_of(in, target, handle, extent)) return std::nullopt;
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = in.entities.fp(front.declared[i].first);
    return ids;
  };
  pl::Session warm, cold;
  install(warm, initial);
  signature(warm, "int");
  const auto first = inspect(warm, ast::Builtin::int_, ast::Cv::volatile_, 2);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first.has_value(), "a matching raw pointer repeat retains the original aliases and emits no symbols");
  signature(warm, "long");
  install(cold, initial);
  signature(cold, "long");
  const auto edited = inspect(warm, ast::Builtin::long_, ast::Cv::volatile_, 2);
  check(first && edited && (*first)[4] != (*edited)[4] && (*first)[0] == (*edited)[0] &&
        edited == inspect(cold, ast::Builtin::long_, ast::Cv::volatile_, 2),
        "changing a callback parameter alone refreshes its type and identity at the same offsets");
  install(warm, changed);
  const auto wider = inspect(warm, ast::Builtin::long_, ast::Cv::const_, 3);
  check(edited && wider && (*edited)[0] == (*wider)[0] && (*edited)[2] != (*wider)[2] &&
        (*edited)[3] != (*wider)[3] && (*edited)[4] == (*wider)[4],
        "pointer CV and array extent edits preserve the callback and update the enclosing layout");
  install(warm, changed + "struct Rack { char mark; char *const label; void *slots[3]; Dispatch call; int tail; };\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().where.ends_with("use.c:5:8") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 3 &&
        !warm.get<pl::Tu>({tu}).object, "incompatible pointee qualification reports both declarations");
  install(warm, initial);
  signature(warm, "int");
  check(first && inspect(warm, ast::Builtin::int_, ast::Cv::volatile_, 2) == first &&
        warm.get<pl::Tu>({tu}).object == object, "repair restores the original aliases, layout and native object");
}

// #3794. N3096 §§6.2.1/7, 6.7.2.3, 6.7.8/3. Completion of First
// must never supply a layout for Second, even after a synonym edit.
void bare_record_alias_rebinding(const ast::Target& target, ast::Compatibility mode) {
  using Layout = c23_tentative_object_test::RecordLayoutProbe;
  using Targets = c23_tentative_object_test::RecordSynonymTargets;
  const std::string tags = "typedef struct First First;\ntypedef struct Second Second;\n";
  const std::string body = "struct First { int value; };\n";
  const std::string suffix = "typedef Alias View;\n";
  const auto opaque = tags + "typedef First Alias;\n" + suffix;
  const auto complete = opaque + body;
  const auto qualified = tags + "typedef const First Alias;\n" + suffix + body;
  const auto rebound = tags + "typedef const Second Alias;\n" + suffix + body;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  using Ids = std::array<ast::Fp128, 6>;
  const auto observe = [&](pl::Session& session, const std::string& text, bool second, ast::Cv cv)
      -> std::optional<Ids> {
    session.set_source(tu, "synonym.c", text, "synonym.o", {}, config);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    const bool defined = text.ends_with(body);
    if (front.has_errors() || front.declared.size() != (defined ? 7u : 6u) || !native.errors.empty() ||
        !native.object || !native.object->symbols.empty() ||
        std::ranges::any_of(native.object->sections, [](const auto& section) { return !section.relocs.empty(); }))
      return std::nullopt;
    const std::array sites{text.find("First"), text.find("First;"), text.find("Second"),
                           text.find("Second;"), text.find("Alias;"), text.find("View;")};
    auto& in = session.interners();
    Ids ids;
    for (std::size_t i = 0; i < sites.size(); ++i) {
      const auto& [entity, at] = front.declared[i];
      if (session.byte_offset(tu, at) != sites[i]) return std::nullopt;
      ids[i] = in.entities.fp(entity);
    }
    const auto resolves = [&](std::string_view use, std::size_t declaration) {
      const auto site = session.get<pl::DefinitionAt>(
          {tu, pp::path_id("synonym.c"), ast::u32(text.find(use))});
      return site && site->path == "synonym.c" && site->offset == declaration;
    };
    if (!resolves(second ? "Second Alias;" : "First Alias;", sites[second ? 3 : 1]) ||
        !resolves("Alias View;", sites[4])) return std::nullopt;
    const auto a = in.intern_type(ast::TClass{front.declared[0].first});
    const auto b = in.intern_type(ast::TClass{front.declared[2].first});
    const auto selected = in.qualified(second ? b : a, cv);
    if (in.same_type(a, b) || ids[4] == ids[5] || session.get<Targets>(tu) != Targets::Value{a, b, selected, selected})
      return std::nullopt;
    const auto& shapes = front.shapes.classes;
    if (defined) {
      if (shapes.size() != 1 || shapes.front().entity != front.declared[0].first ||
          session.get<Layout>(tu) != Layout::Value{4, 4, 0}) return std::nullopt;
    } else if (!shapes.empty()) return std::nullopt;
    return ids;
  };
  pl::Session warm;
  const auto edit = [&](const std::string& text, bool second, ast::Cv cv) {
    pl::Session cold;
    const auto ids = observe(warm, text, second, cv);
    check(ids && ids == observe(cold, text, second, cv) &&
          warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "cold and resident tags and synonyms retain their own sites, canonical targets and empty objects");
    return ids;
  };
  const auto first = edit(opaque, false, ast::Cv::none);
  const auto completed = edit(complete, false, ast::Cv::none);
  const auto frozen = edit(qualified, false, ast::Cv::const_);
  const auto other = edit(rebound, true, ast::Cv::const_);
  const auto rebinds = [](Ids before, const Ids& after) {
    if (before[4] == after[4] || before[5] == after[5]) return false;
    before[4] = after[4];
    before[5] = after[5];
    return before == after;
  };
  check(first && completed == first && frozen && other && rebinds(*first, *frozen) && rebinds(*frozen, *other),
        "completion preserves the chain while CV and nominal changes rebind both synonyms alone");
  check(edit(complete, false, ast::Cv::none) == completed && edit(opaque, false, ast::Cv::none) == first,
        "removing the qualifier, retargeting and withdrawing completion restore the initial bindings");
}

// #3641, N3096 §§6.2.3, 6.7.2.3 and 6.7.8. Adapt 2269e9e9f
// with both a tag-only first declaration and a previously defined tag.
void opaque_record_typedef(const ast::Target& target) {
  using Layout = c23_tentative_object_test::RecordLayoutProbe;
  using Aliases = c23_tentative_object_test::PublishedRecordAliasProbe;
  const auto install = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    session.set_source(tu, "opaque.c", std::move(text), "opaque.o", {}, config);
  };
  using Ids = std::array<ast::Fp128, 3>;
  const auto inspect = [&](pl::Session& session, const std::string& text, std::string_view tag,
                           std::string_view alias, bool defined) -> std::optional<Ids> {
    install(session, text);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (!session.get<Aliases>(tu) || front.declared.size() != (defined ? 4u : 3u) ||
        !native.object || !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
    if (defined) {
      if (front.shapes.classes.size() != 1 || front.shapes.classes.front().entity != front.declared.front().first ||
          session.get<Layout>(tu) != Layout::Value{4, 4, 0}) return std::nullopt;
    } else if (!front.shapes.classes.empty()) return std::nullopt;
    const std::array offsets{text.find(tag), text.find(std::string(alias) + ";", text.find("typedef")),
                             text.find("Handle")};
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      const auto site = std::ranges::find_if(front.declared, [&](const auto& declaration) {
        return session.byte_offset(tu, declaration.second) == offsets[i];
      });
      if (site == front.declared.end()) return std::nullopt;
      ids[i] = session.interners().entities.fp(site->first);
    }
    if (ids[0] == ids[1] || ids[0] == ids[2] || ids[1] == ids[2]) return std::nullopt;
    return ids;
  };
  const std::string opaque = "typedef struct State State;\ntypedef const State *Handle;\n";
  const std::string body = "struct State { int value; };\n";
  pl::Session warm;
  const auto first = inspect(warm, opaque, "State", "State", false);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first.has_value(), "publish both State anchors and a qualified pointer target before layout");
  for (const auto& text : {"struct State;\n" + opaque + body, opaque + body, body + opaque,
                           std::string{"typedef struct State { int value; } State;\ntypedef const struct State *Handle;\n"}}) {
    pl::Session cold;
    check(first && inspect(warm, text, "State", "State", true) == first &&
          inspect(cold, text, "State", "State", true) == first,
          "completion and equivalent tag spellings preserve the original alias targets and layout");
  }
  for (const bool complete : {false, true}) {
    const auto specimen = [&](std::string_view name) {
      return std::format("typedef struct {}{} Alias;\ntypedef const Alias *Handle;\n",
                         name, complete ? " { int value; }" : "");
    };
    const auto initial = specimen("First");
    const auto rebound = "\n" + specimen("Second");
    const auto before = inspect(warm, initial, "First", "Alias", complete);
    const auto after = inspect(warm, rebound, "Second", "Alias", complete);
    pl::Session cold;
    check(before && after && (*before)[0] != (*after)[0] && (*before)[1] != (*after)[1] &&
          (*before)[2] != (*after)[2] && after == inspect(cold, rebound, "Second", "Alias", complete),
          "retargeting the same ordinary names replaces both immutable aliases and moves their anchors");
    install(warm, rebound + "typedef struct First Alias;\n");
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("opaque.c:4:22") &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->first.line == 2 && !warm.get<pl::Tu>({tu}).object,
          "the conflicting alias points back to the current target, suppressing native output");
    check(before && inspect(warm, initial, "First", "Alias", complete) == before,
          "restoration recovers both original type targets and their source locations");
  }
  check(first && inspect(warm, opaque, "State", "State", false) == first && warm.get<pl::Tu>({tu}).object == object,
        "removing completion restores the opaque aliases and original declaration-only object");
}

// #3664, N3096 §§6.2.7, 6.7.2/7, 6.7.2.1/4–5,11–14.
// Adapt 0909d1c33 to the registered Session test and its shared record probe.
void bit_field_source(pl::Session& session, std::string text, const ast::Target& target,
                      ast::Compatibility mode = ast::Compatibility::spec) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  session.set_source(tu, "/c23-named-int-bit-fields/status.c", std::move(text), "status.o", {}, config);
}

const pl::ClassShape* bit_field_shape(pl::Session& session, pl::TuId unit) {
  return c23_tentative_object_test::only_bit_field_record(session.get<pl::UnitShapes>(unit));
}

void named_int_bit_fields(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::RecordBitFieldProbe;
  using c23_tentative_object_test::RecordLayoutProbe;
  constexpr auto header = "/c23-named-int-bit-fields/bit-field-width.h";
  const std::string initial = "#define FLAG_WIDTH 24\n";
  const std::string updated = "#define FLAG_WIDTH 25U\n";
  const std::string record = "#include \"bit-field-width.h\"\n"
      "struct Status { int lead; const int flag:FLAG_WIDTH; char mark[1]; long next; };\n";
  const auto set_root = [&](pl::Session& session, const std::string& width) {
    bit_field_source(session, record, target, mode);
    session.db().set<pp::FileContent>(pp::path_id(header), width);
  };
  pl::Session warm;
  set_root(warm, initial);
  const auto* first = bit_field_shape(warm, tu);
  const auto object = warm.get<pl::Tu>({tu}).object;
  const auto first_layout = RecordLayoutProbe::Value{16, 8, 0, 4, 7, 8};
  const auto first_fields = RecordBitFieldProbe::Value{{0, 0, 0}, {4, 0, 24}, {7, 0, 0}, {8, 0, 0}};
  check(first && first->fields.size() == 4 && first->bit_widths == std::vector<ast::u8>{0, 24, 0, 0} &&
        warm.get<RecordLayoutProbe>(tu) == first_layout && warm.get<RecordBitFieldProbe>(tu) == first_fields &&
        object && object->symbols.empty(), "publish dense bit widths and use the physical end of the 24-bit field");
  if (!first || first->fields.size() != 4) return;
  const auto entity = first->entity;
  const auto& declarations = warm.get<pl::TuFront>(tu).declared;
  const auto field = declarations.size() == 5 ? declarations[2].first : ast::EntityId::none;
  check(declarations.size() == 5 && warm.byte_offset(tu, declarations[2].second) == record.find("flag"),
        "keep the bit-field declaration anchored to its written identifier");

  const bool unsigned_plain = mode == ast::Compatibility::spec && target.architecture == ast::Architecture::x86_64;
  const auto plain = unsigned_plain ? ast::Builtin::unsigned_int : ast::Builtin::int_;
  auto& in = warm.interners();
  check(first->fields[0] == ast::builtin(in, ast::Builtin::int_) &&
        first->fields[1] == ast::builtin(in, plain, ast::Cv::const_),
        "choose the target/profile plain-int bit-field type without changing ordinary int or dropping CV");

  warm.db().set<pp::FileContent>(pp::path_id(header), updated);
  pl::Session cold;
  set_root(cold, updated);
  const auto* changed = bit_field_shape(warm, tu);
  const auto new_layout = RecordLayoutProbe::Value{24, 8, 0, 4, 8, 16};
  const auto new_fields = RecordBitFieldProbe::Value{{0, 0, 0}, {4, 0, 25}, {8, 0, 0}, {16, 0, 0}};
  const auto& moved = warm.get<pl::TuFront>(tu).declared;
  check(moved.size() == 5 && moved[2].first == field, "a width-only edit keeps the declared field identity");
  check(changed && changed->entity == entity && changed->bit_widths == std::vector<ast::u8>{0, 25, 0, 0} &&
        warm.get<RecordLayoutProbe>(tu) == new_layout && cold.get<RecordLayoutProbe>(tu) == new_layout &&
        warm.get<RecordBitFieldProbe>(tu) == new_fields && cold.get<RecordBitFieldProbe>(tu) == new_fields &&
        warm.get<pl::Tu>({tu}).object == object && cold.get<pl::Tu>({tu}).object == object,
        "a resident header width edit recomputes geometry with the same tag and empty native object");

  warm.db().set<pp::FileContent>(pp::path_id(header), std::string("#define FLAG_WIDTH 0\n"));
  check(warm.get<pl::UnitShapes>(tu).classes.empty() && !warm.get<pl::Tu>({tu}).object, "a zero-width header edit discards the named field shape");
  warm.db().set<pp::FileContent>(pp::path_id(header), initial);
  const auto* restored = bit_field_shape(warm, tu);
  check(restored && restored->entity == entity && warm.get<RecordLayoutProbe>(tu) == first_layout &&
        warm.get<RecordBitFieldProbe>(tu) == first_fields && warm.get<pl::Tu>({tu}).object == object,
        "restoring the width restores the original resident shape");

  // #4822. Widths and array bounds share the ordinary enumerator
  // namespace, even when the field has the very same spelling.
  const std::string computed = "#include \"bit-field-width.h\"\n"
      "struct Computed { unsigned Width : Width + 1; };\n";
  bit_field_source(warm, computed, target, mode);
  for (const auto n : {3, 19, 32, 3}) {
    const auto text = std::format("enum {{ Width = {} }};\n", n);
    warm.db().set<pp::FileContent>(pp::path_id(header), text);
    pl::Session fresh;
    bit_field_source(fresh, computed, target, mode);
    fresh.db().set<pp::FileContent>(pp::path_id(header), text);
    const auto emitted = warm.get<pl::Tu>({tu}).object;
    check(emitted == fresh.get<pl::Tu>({tu}).object && emitted.has_value() == (n < 32),
          "computed widths agree after a header edit, rejection and repair");
    if (!emitted) continue;
    const auto ref = warm.get<pl::DefinitionAt>({tu, pp::path_id("/c23-named-int-bit-fields/status.c"),
                                                static_cast<ast::u32>(computed.rfind("Width"))});
    const auto* shape = bit_field_shape(warm, tu);
    check(shape && shape->bit_widths == std::vector<ast::u8>{ast::u8(n + 1)} &&
          ref && ref->path == header && ref->offset == text.find("Width"),
          "the computed width links to the header enumerator and updates its field layout");
  }

  bit_field_source(warm, "struct Groups { unsigned first:3; signed int second:5; unsigned int next:24; "
                   "int spill:7; int last:1; char tail; };\n", target, mode);
  check(warm.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{8, 4, 0, 0, 1, 4, 4, 5} &&
        warm.get<RecordBitFieldProbe>(tu) == RecordBitFieldProbe::Value{
            {0, 0, 3}, {0, 3, 5}, {1, 0, 24}, {4, 0, 7}, {4, 7, 1}, {5, 0, 0}},
        "keep byte-relative shifts within the same allocation unit and start a new one at the boundary");
  bit_field_source(warm, "struct Spill { unsigned first:27; signed int second:7; char tail; };\n", target, mode);
  check(warm.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{8, 4, 0, 4, 5} &&
        warm.get<RecordBitFieldProbe>(tu) == RecordBitFieldProbe::Value{{0, 0, 27}, {4, 0, 7}, {5, 0, 0}},
        "do not straddle allocation units when the remaining bits cannot fit the next field");
  bit_field_source(warm, "struct Full { volatile unsigned all:32U; };\n", target, mode);
  const auto* full = bit_field_shape(warm, tu);
  check(full && full->fields == std::vector{ast::builtin(in, ast::Builtin::unsigned_int, ast::Cv::volatile_)} &&
        warm.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{4, 4, 0} &&
        warm.get<RecordBitFieldProbe>(tu) == RecordBitFieldProbe::Value{{0, 0, 32}},
        "accept the full width of unsigned int and preserve volatile");

  const std::string definition = "struct Repeat { const int field:24; char tail; };\n";
  const std::string signed_repeat = "struct Repeat { signed const int field:24; char tail; };\n";
  const std::string unsigned_repeat = "struct Repeat { unsigned const int field:24; char tail; };\n";
  bit_field_source(warm, definition + (unsigned_plain ? unsigned_repeat : signed_repeat), target, mode);
  check(bit_field_shape(warm, tu) && !warm.get<pl::TuFront>(tu).has_errors(),
        "same-tag compatibility uses the normalized plain-int bit-field type");
  for (const auto& repeat : {unsigned_plain ? signed_repeat : unsigned_repeat,
                            std::string("struct Repeat { const int field:23; char tail; };\n")}) {
    bit_field_source(warm, definition + repeat, target, mode);
    const auto& invalid = warm.get<pl::TuFront>(tu);
    check(invalid.has_errors() && invalid.messages.size() == 1 && invalid.messages.front().source &&
          invalid.messages.front().source->first.line == 2 && invalid.messages.front().notes.size() == 1 &&
          invalid.messages.front().notes.front().source && invalid.messages.front().notes.front().source->first.line == 1 &&
          warm.get<pl::UnitShapes>(tu).classes.empty() && !warm.get<pl::Tu>({tu}).object,
          "same tag and geometry still conflict when the corresponding bit-field type or width differs");
  }
}

// N3096 §6.7.2/7 and AMD64 psABI e1ce098, Bit-Field Ranges.
// Layout alone cannot distinguish these modes. Keep a C++26 owner of
// the same physical header live while changing only the C root's profile.
void bit_field_profile_edits(const ast::Target& target) {
  using c23_tentative_object_test::RecordBitFieldProbe;
  using c23_tentative_object_test::RecordLayoutProbe;
  constexpr pl::TuId cpp{1};
  constexpr auto path = "/c23-named-int-bit-fields/bits.h";
  const std::string header = "struct Bits { int plain:24; signed int s:24; unsigned int u:24; };\n";
  const std::string include = "#include \"bits.h\"\n";
  const auto load_header = [&](pl::Session& session) {
    session.db().set<pp::FileContent>(pp::path_id(path), header);
  };
  const auto matches = [&](pl::Session& session, pl::TuId id, bool plain_unsigned) {
    const auto* shape = bit_field_shape(session, id);
    if (!shape || shape->bit_widths != std::vector<ast::u8>{24, 24, 24}) return false;
    auto& in = session.interners();
    const auto signed_type = ast::builtin(in, ast::Builtin::int_);
    const auto unsigned_type = ast::builtin(in, ast::Builtin::unsigned_int);
    return shape->fields == std::vector{plain_unsigned ? unsigned_type : signed_type, signed_type, unsigned_type} &&
           session.get<RecordBitFieldProbe>(id) == RecordBitFieldProbe::Value{{0, 0, 24}, {4, 0, 24}, {8, 0, 24}};
  };
  using Ids = std::array<ast::Fp128, 4>;
  const auto inspect = [&](pl::Session& session, bool plain_unsigned) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (front.has_errors() || front.declared.size() != 4 || !object || !object->symbols.empty() ||
        !matches(session, tu, plain_unsigned) ||
        session.get<RecordLayoutProbe>(tu) != RecordLayoutProbe::Value{12, 4, 0, 4, 8}) return std::nullopt;
    constexpr std::array names{"Bits", "plain", "s:24", "u:24"};
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      if (session.byte_offset(tu, front.declared[i].second) != header.find(names[i])) return std::nullopt;
      ids[i] = session.interners().entities.fp(front.declared[i].first);
    }
    return ids;
  };
  pl::Session warm;
  load_header(warm);
  pp::Config config;
  config.target = &target;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  warm.set_source(cpp, "/c23-named-int-bit-fields/control.cpp", include, "control.o", {}, config);
  const auto* control = bit_field_shape(warm, cpp);
  const auto cpp_id = control ? control->entity : ast::EntityId::none;
  check(control && matches(warm, cpp, false), "the C++ control has a signed plain int bit-field");
  Ids original{};
  bool first_profile = true;
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc,
                          ast::Compatibility::clang, ast::Compatibility::spec}) {
    const bool plain_unsigned = mode == ast::Compatibility::spec && target.architecture == ast::Architecture::x86_64;
    bit_field_source(warm, include, target, mode);
    pl::Session cold;
    load_header(cold);
    bit_field_source(cold, include, target, mode);
    const auto current = inspect(warm, plain_unsigned);
    check(current && current == inspect(cold, plain_unsigned) &&
          warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          std::format("a profile-only edit matches cold bit-field types, owners, sites and object on {}", target.triple));
    const auto* c_shape = bit_field_shape(warm, tu);
    const auto* cpp_shape = bit_field_shape(warm, cpp);
    check(c_shape && cpp_shape && cpp_shape->entity == cpp_id && c_shape->entity != cpp_id && matches(warm, cpp, false),
          "changing C signedness does not rebind the shared header's C++ type");
    warm.db().reset_stats();
    check(inspect(warm, plain_unsigned) == current && warm.db().stats().executed == 0,
          "an unchanged bit-field request reuses the current profile");
    if (!current) return; // The cold comparison above already reported the missing result.
    if (first_profile) {
      original = *current;
      first_profile = false;
    } else if (mode == ast::Compatibility::spec) {
      check(original == *current, "returning to spec restores the initial record and member identities");
    }
  }
}

// #4793. N3096 §§6.7.2.1/3,20,24–29 and 7.21. With a byte
// tail the first element's address falls inside trailing padding.
// A one-element array happens to have identical enclosing geometry.
void flexible_record_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto file = "/flex/read.c";
  constexpr auto header = "/flex/packet.h";
  const std::string root =
      "#include \"packet.h\"\n"
      "unsigned long extent(void) { return sizeof(struct Packet); }\n"
      "unsigned long alignment(void) { return alignof(struct Packet); }\n"
      "unsigned long start(void) { return __builtin_offsetof(struct Packet, data); }\n";
  const std::string cell = "struct Cell { long value; };\n";
  const std::string bytes = "struct Packet { short n; char code; char data[]; };\n";
  const std::string one = "struct Packet { short n; char code; char data[1]; };\n";
  const std::string rows = "struct Packet { short n; char code; struct Cell data[]; };\n";
  const std::string broken = "struct Packet { short n; char code; char data[]; int extra; };\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, const std::string& packet) {
    const bool wide = packet == rows;
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& records = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 3 || records.size() != 2 ||
        records[1].fields.size() != 3) return false;
    auto& in = session.interners();
    const auto tail = records[1].fields.back();
    if (!in.types.is<ast::TArray>(tail)) return false;
    const auto array = in.types.get<ast::TArray>(tail);
    const auto element = wide ? in.intern_type(ast::TClass{records[0].entity}) : ast::builtin(in, ast::Builtin::char_);
    if (in.canonical(array.elem) != element) return false;
    if (packet == one) {
      if (array.bound == ast::ConstId::none || ast::int_bits(in, array.bound).lo != 1) return false;
    } else if (array.bound != ast::ConstId::none) return false;
    const auto layout = wide ? Probe::Value{{8, 8, 0}, {8, 8, 0, 2, 8}} : Probe::Value{{8, 8, 0}, {4, 2, 0, 2, 3}};
    if (session.get<Probe>(tu) != layout) return false;
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find("data"))});
    if (!site || site->path != header || site->offset != cell.size() + packet.find("data")) return false;
    const auto type = ast::builtin(in, target.size_type);
    const auto& tree = in.ast;
    const auto& record = layout.back();
    unsigned i = 0;
    for (const auto expected : {record[0], record[1], record.back()}) {
      const auto& fn = unit.functions[i++];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.size() != 1 || !tree.is<ast::Return>(body.front().id)) return false;
      const auto operand = tree.get<ast::Return>(body.front().id).value.id;
      if (!tree.is<ast::Literal>(operand)) return false;
      const auto folded = tree.get<ast::Literal>(operand);
      if (folded.info.type != type || folded.value != ast::int_value(in, target, type, expected)) return false;
    }
    return true;
  };
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& packet) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), cell + packet);
      const auto& front = session->get<pl::TuFront>(tu);
      if (packet == broken) {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().source &&
              front.messages.front().source->first.line == 2 &&
              front.messages.front().source->first.column == broken.find('[') + 1 &&
              !session->get<pl::Tu>({tu}).object, "a nonfinal flexible member diagnoses its opening bracket");
      } else {
        check(!front.has_errors() && inspect(*session, packet) && session->get<pl::Tu>({tu}).object,
              "the declared array bound and the three layout queries reflect the current header");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "cold and resident flexible array objects agree");
    return object;
  };
  const auto original = edit(bytes);
  edit(one);
  edit(bytes);
  const auto changed = edit(rows);
  check(original && changed && original != changed, "record element alignment affects the emitted constants");
  edit(broken);
  check(edit(bytes) == original, "repair restores the incomplete array and the original layout constants");

  const auto source = [&](const std::string& text) { warm.set_source(tu, file, text, "read.o", {}, config); };
  source(bytes + bytes + "struct Holder { struct Packet *value; };\n");
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object &&
        warm.get<Probe>(tu) == Probe::Value{{4, 2, 0, 2, 3}, {8, 8, 0}},
        "matching flexible tails permit repetition and pointer containment");
  const auto reject = [&](const std::string& text, std::string_view at) {
    source(text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(at) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  reject("struct Bad { char data[]; };", "[");
  reject("struct Bad { unsigned : 3; char data[]; };", "[");
  reject(bytes + one, "Packet");
  reject(bytes + "struct Holder { struct Packet value; };", "struct Packet");
  reject(bytes + "struct Holder { struct Packet values[2]; };", "struct Packet");
  const auto accept = [&](const std::string& text) {
    source(text);
    check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object, text);
  };
  accept(bytes + "int f(struct Packet *d, struct Packet *s) { d[0] = s[0]; return 0; }");
  // Reject forbidden arrays even in abstract operands.
  reject(bytes + "int f(void) { struct Packet a[2]; return 0; }", "a[");
  accept(bytes + "struct Packet global = { 1 };");
  reject(bytes + "unsigned long f(void) { return sizeof(struct Packet[2]); }", "struct Packet");
  reject(bytes + "unsigned long f(void) { return alignof(struct Packet[2]); }", "Packet");
  accept(bytes + "int f(struct Packet *s) { return s->data[0]; }");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "fixed.cpp", one + "static_assert(sizeof(Packet) == 4 && alignof(Packet) == 2);"
                 "static_assert(sizeof(Packet::data) == 1);", "fixed.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "the fixed C++ member retains its explicit one-element bound");
}

// #4792. N3096 §§6.2.3, 6.5.3.4, 6.6, 6.7.2.3. Row names
// different types in the tag and ordinary identifier namespaces.
void record_alignment_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  namespace ir = ycxx::ir;
  constexpr auto file = "/alignment/read.c";
  constexpr auto header = "/alignment/types.h";
  const std::string root =
      "#include \"types.h\"\n"
      "unsigned long tagged(int Row) { return alignof(struct Row); }\n"
      "unsigned long qualified(void) { return alignof(Frozen); }\n"
      "unsigned long overlay(void) { return alignof(union Choice); }\n"
      "unsigned long ordinary(void) { return alignof(Row); }\n";
  const std::string assertions =
      "static_assert(alignof(Frozen) == alignof(struct Row));\n"
      "static_assert(alignof(Row) == alignof(union Choice));\n";
  const std::string aliases = "typedef const struct Row Frozen;\ntypedef union Choice Row;\n";
  const auto initial = "struct Row { char lead; int last; };\n"
                       "union Choice { char data[15]; long word; };\n" + aliases + assertions;
  const auto changed = "\nstruct Row { char lead; long last; };\n"
                       "union Choice { char data[15]; int word; };\n" + aliases + assertions;
  const auto incomplete = "struct Row;\nunion Choice { char data[15]; int word; };\n" + aliases;
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const bool moved = text == changed;
    const auto layout = moved ? Probe::Value{{16, 8, 0, 8}, {16, 4, 0, 0}}
                              : Probe::Value{{8, 4, 0, 4}, {16, 8, 0, 0}};
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 4 || session.get<Probe>(tu) != layout) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = ast::builtin(in, target.size_type);
    auto at = root.find("alignof");
    const std::array<std::string_view, 4> names{"Row", "Frozen", "Choice", "Row"};
    const std::array<std::string_view, 4> declarations{"Row {", "Frozen;", "Choice {", "Row;"};
    for (std::size_t i = 0; i < names.size(); ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.size() != 1 || !tree.is<ast::Return>(body.front().id)) return false;
      const auto result = tree.get<ast::Return>(body.front().id).value;
      if (!tree.is<ast::Literal>(result.id)) return false;
      const auto literal = tree.get<ast::Literal>(result.id);
      const auto expected = ast::int_value(in, target, type, layout[i / 2][1]);
      const auto offset = fn.body_offset + body.front().at + result.at;
      if (literal.info.type != type || literal.value != expected ||
          session.byte_offset(tu, {fn.item, offset}) != at ||
          session.byte_offset(tu, {fn.item, offset + tree.width(result.id) - 1}) != root.find(')', at)) return false;
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find(names[i], at))});
      if (!site || site->path != header || site->offset != text.find(declarations[i])) return false;
      at = root.find("alignof", at + 1);
      const auto& lower = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lower.body || !ir::verify(*lower.body)) return false;
      const auto& graph = *lower.body;
      const auto ret = std::ranges::find(graph.nodes, ir::Op::ret, &ir::Node::op);
      if (ret == graph.nodes.end() || std::ranges::contains(graph.nodes, ir::Op::load, &ir::Node::op)) return false;
      const auto value = graph.value(graph.operands_of(ir::NodeId(ret - graph.nodes.begin())).back());
      if (value.param || value.type != ir::Ty::of(type) || graph.node(ir::NodeId(value.def)).op != ir::Op::const_ ||
          graph.imms_of(ir::NodeId(value.def)).front() != std::to_underlying(expected)) return false;
    }
    return true;
  };
  pp::Config config;
  config.target = &target;
  config.compatibility = mode;
  config.standard = ycxx::lex::SourceStandard::c23;
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == incomplete) {
        check(front.has_errors() && !front.messages.empty() &&
              front.messages.front().offset == root.find("Row);") &&
              !session->get<pl::Tu>({tu}).object, "alignof rejects the incomplete tag at its use");
      } else {
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "alignof follows tag and typedef bindings and folds the shared alignment to size_t");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident alignment queries match cold output");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(changed);
  check(before && after && before != after, "a header edit changes both record alignment constants");
  edit(incomplete);
  check(edit(initial) == before, "restoring the definitions restores alignments and object bytes");

  const std::string hidden = "#include \"types.h\"\nunsigned long bad(int Row) { return alignof(Row); }\n";
  warm.set_source(tu, file, hidden, "read.o", {}, config);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == hidden.rfind("Row") &&
        !warm.get<pl::Tu>({tu}).object, "the parameter hides the union alias but leaves struct Row visible");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "read.cpp", "struct Row { char lead; int last; }; union Choice { char data[15]; long word; };"
                 "static_assert(alignof(Row) == 4 && alignof(Choice) == 8);", "read.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ retains its ordinary class name alignment queries");
}

// #4791. N3096 §§6.7.2.1, 6.7.2.3, 6.7.10 and 7.21.
// The final int keeps the enclosing alignment independent of whether
// an unnamed field contributes alignment on this target.
void unnamed_int_bit_fields(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::RecordLayoutProbe;
  using c23_tentative_object_test::RecordBitFieldProbe;
  constexpr auto header = "/c23-named-int-bit-fields/row.h";
  const std::string root =
      "#include \"row.h\"\n"
      "typedef struct Row Item;\n"
      "static_assert(sizeof(Item) == SIZE);\n"
      "static_assert(__builtin_offsetof(struct Row, b) == OFFSET);\n"
      "struct Row row = {1, 2, 3};\n"
      "unsigned long position(void) { return __builtin_offsetof(Item, end); }\n";
  const std::string zero = "struct Row { char a; unsigned : 0; char b; int end; };\n";
  const std::string pad = "struct Row { char a; unsigned : 3; char b; int end; };\n";
  const std::string invalid = "struct Row { char a; unsigned : 33; char b; int end; };\n"
                              "#define OFFSET 4\n#define SIZE 12\n";
  const auto initial = zero + "#define OFFSET 4\n#define SIZE 12\n";
  const auto changed = pad + "#define OFFSET 2\n#define SIZE 8\n";
  const auto fields = [](bool padded) {
    return RecordBitFieldProbe::Value{{0, 0, 0}, {padded ? 2u : 4u, 0, 0}, {padded ? 4u : 8u, 0, 0}};
  };
  const auto inspect = [&](pl::Session& session, bool padded) {
    const auto* shape = bit_field_shape(session, tu);
    const auto& unit = session.get<pl::TuUnit>(tu);
    auto& in = session.interners();
    const auto character = ast::builtin(in, ast::Builtin::char_);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    if (!shape || shape->fields != std::vector{character, character, integer} ||
        shape->unnamed_bit_fields.size() != 1 || unit.front_failed || unit.variables.size() != 1) return false;
    const auto& gap = shape->unnamed_bit_fields.front();
    const auto layout = padded ? RecordLayoutProbe::Value{8, 4, 0, 2, 4} : RecordLayoutProbe::Value{12, 4, 0, 4, 8};
    if (gap.before != 1 || gap.type != ast::builtin(in, ast::Builtin::unsigned_int) ||
        gap.bit_width != (padded ? 3 : 0) || gap.wide_bit_width ||
        session.get<RecordLayoutProbe>(tu) != layout || session.get<RecordBitFieldProbe>(tu) != fields(padded))
      return false;
    const auto init = unit.variables.front().init;
    if (init == ast::ConstId::none || !in.values.is<ast::VAggregate>(init)) return false;
    const auto elems = in.values.get<ast::VAggregate>(init).elems;
    return in.seqs.size(elems) == 3 && in.seqs.at(elems, 0) == ast::int_value(in, target, character, 1) &&
           in.seqs.at(elems, 1) == ast::int_value(in, target, character, 2) &&
           in.seqs.at(elems, 2) == ast::int_value(in, target, integer, 3);
  };
  pl::Session warm;
  bit_field_source(warm, root, target, mode);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    bit_field_source(cold, root, target, mode);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == invalid) {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().source &&
              front.messages.front().source->first.column == invalid.find("33") + 1 &&
              front.messages.front().text == "unnamed C bit-field width exceeds its declared type width" &&
              session->get<pl::UnitShapes>(tu).classes.empty() && !session->get<pl::Tu>({tu}).object,
              "an oversized unnamed width diagnoses its literal and withdraws the previous shape");
      } else {
        check(!front.has_errors() && inspect(*session, text == changed) && session->get<pl::Tu>({tu}).object,
              "unnamed padding changes layout without consuming a positional initializer");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident and cold unnamed bit-field objects agree");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(changed);
  check(before && after && before != after, "the changed field offsets reach native code and data");
  edit(invalid);
  check(edit(initial) == before, "repair restores the zero-width boundary and original object");

  bit_field_source(warm, pad + pad, target, mode);
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<RecordBitFieldProbe>(tu) == fields(true),
        "matching repetitions keep one set of unnamed layout entries");
  for (const auto repeat : {"struct Row { char a; unsigned : 4; char b; int end; };\n",
                            "struct Row { char a; char b; unsigned : 3; int end; };\n"}) {
    bit_field_source(warm, pad + repeat, target, mode);
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().source &&
          bad.messages.front().source->first.line == 2 && bad.messages.front().notes.size() == 1 &&
          bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 1 &&
          !warm.get<pl::Tu>({tu}).object, "compatibility considers the width and position of unnamed fields");
  }
  const bool unsigned_plain = mode == ast::Compatibility::spec && target.architecture == ast::Architecture::x86_64;
  for (const bool use_unsigned : {true, false}) {
    const auto text = std::string("struct S { char x; int : 3; }; struct S { char x; ") +
                      (use_unsigned ? "unsigned" : "signed") + " int : 3; };";
    bit_field_source(warm, text, target, mode);
    check(warm.get<pl::TuFront>(tu).has_errors() == (use_unsigned != unsigned_plain),
          "plain int padding follows the same target signedness as named fields");
  }
  bit_field_source(warm, "typedef struct { char a; unsigned : 0; char b; int end; } Item;\n", target, mode);
  check(warm.get<RecordLayoutProbe>(tu) == RecordLayoutProbe::Value{12, 4, 0, 4, 8},
        "a tagless typedef uses the same zero-width placement");
  pp::Config config;
  config.target = &target;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "row.cpp", zero, "row.o", {}, config);
  check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<RecordBitFieldProbe>(tu) == fields(false),
        "the C++ layout control retains its own unnamed field");
}

void named_int_bit_field_constraints() {
  pl::Session session;
  const auto reject = [&](const std::string& spelling, const std::string_view marker, std::string_view message,
                          const ast::Target& target = ast::x86_64_linux) {
    bit_field_source(session, spelling, target);
    const auto& invalid = session.get<pl::TuFront>(tu);
    check(invalid.has_errors() && invalid.messages.size() == 1 && invalid.messages.front().text == message &&
          invalid.messages.front().source && invalid.messages.front().source->first.column == spelling.find(marker) + 1 &&
          session.get<pl::UnitShapes>(tu).classes.empty() && !session.get<pl::Tu>({tu}).object, spelling);
  };
  constexpr auto invalid = "named C bit-field width must be positive and not exceed its declared type width";
  constexpr auto deferred = "C bit-field width requires a supported integer constant expression";
  reject("struct Bad { int field:0; };\n", "0", invalid);
  reject("struct Bad { unsigned int field:33; };\n", "33", invalid);
  reject("struct Bad { int field:-1; };\n", "-", invalid);
  reject("struct Bad { int field:1+32; };\n", "1", invalid);
  reject("struct Bad { int field:missing; };\n", "missing", deferred);
  reject("struct Bad { int : 3; };\n", ":", "C structure with only unnamed bit-fields is not supported");
  reject("typedef union { int :3; int other; } Bad;\n", ":", "unnamed C union bit-fields are not supported");
  reject("struct Bad { _Bool field:2; };\n", "2", invalid);
  reject("struct Bad { bool :2; int ok; };\n", "2", "unnamed C bit-field width exceeds its declared type width");
  reject("typedef int Word; struct Bad { Word field:3; };\n", ":",
         "C bit-fields currently require a directly written bool, signed int, unsigned int or plain int base");
  reject("struct Bad { int field:3; };\n", ":", "C bit-field layout is unavailable on this target", ast::wasm32_unknown);
}

// #3661, #3824. N3096 §§6.2.3, 6.7.2.1, 6.7.2.3 and 6.7.8.
// Adapt baeb30e09 and b900e84b5 to the shared layout and declaration probes.
void named_union_layout(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const std::string opaque = "typedef union Cache Cache;\n";
  const std::string complete = opaque + "union Cache;\nunion Cache { unsigned char bytes[9]; unsigned long long word; };\n";
  const std::string resized = "union Cache { unsigned char bytes[17]; unsigned long long word; };\n" + opaque;
  const std::string combined = "typedef union Cache { unsigned char bytes[17]; unsigned long long word; } Cache;\n";
  const std::string structure = "typedef struct Cache { unsigned char bytes[17]; unsigned long long word; } Cache;\n";
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.target = &target;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    session.set_source(tu, "cache.c", text, "cache.o", {}, config);
  };
  using Ids = std::array<ast::Fp128, 2>;
  const auto inspect = [&](pl::Session& session, const std::string& text, std::size_t alias_offset,
                           bool overlap, const Probe::Value& layout) -> std::optional<Ids> {
    install(session, text);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || !native.errors.empty() || !native.object || !native.object->symbols.empty() ||
        std::ranges::any_of(native.object->sections, [](const auto& section) { return !section.relocs.empty(); }) ||
        front.declared.size() != (layout.empty() ? 2u : 4u) || front.shapes.classes.size() != (layout.empty() ? 0u : 1u) ||
        session.get<Probe>(tu) != layout) return std::nullopt;
    const auto& tag = front.declared.front();
    const auto fields_before_alias = !layout.empty() && text.find("word") < alias_offset;
    const auto& alias = front.declared[fields_before_alias ? 3 : 1];
    if (tag.first == alias.first || session.byte_offset(tu, tag.second) != text.find("Cache") ||
        session.byte_offset(tu, alias.second) != alias_offset) return std::nullopt;
    if (!layout.empty()) {
      const auto& shape = front.shapes.classes.front();
      if (shape.entity != tag.first || shape.union_ != overlap ||
          session.byte_offset(tu, front.declared[fields_before_alias ? 1 : 2].second) != text.find("bytes") ||
          session.byte_offset(tu, front.declared[fields_before_alias ? 2 : 3].second) != text.find("word"))
        return std::nullopt;
    }
    auto& in = session.interners();
    return Ids{in.entities.fp(tag.first), in.entities.fp(alias.first)};
  };
  pl::Session warm, cold;
  const auto initial = inspect(warm, opaque, opaque.rfind("Cache"), true, {});
  check(initial && (*initial)[0] != (*initial)[1], "an opaque union and its alias have distinct anchors and no layout");
  check(initial && inspect(warm, complete, opaque.rfind("Cache"), true, {16, 8, 0, 0}) == initial,
        "completion preserves both opaque anchors and publishes one overlapping union layout");
  const Probe::Value wider{24, 8, 0, 0};
  const auto changed = inspect(warm, resized, resized.rfind("Cache"), true, wider);
  check(initial && changed == initial && changed == inspect(cold, resized, resized.rfind("Cache"), true, wider) &&
        warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
        "a bound and source-order edit keeps identity and matches cold layout and object");
  check(changed && inspect(warm, combined, combined.rfind("Cache"), true, wider) == changed &&
        warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
        "a combined definition moves the ordinary alias and preserves the split declaration's layout and object");
  check(changed && inspect(warm, opaque + combined, opaque.rfind("Cache"), true, wider) == changed,
        "a combined definition after an opaque typedef retains the original ordinary declaration");
  const auto collision = complete + "struct Cache;\n";
  install(warm, collision);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().text == "a C tag is used with a different tag kind" &&
        bad.messages.front().offset == collision.rfind("Cache") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->first.line == 1 &&
        bad.messages.front().notes.front().source->first.column == opaque.find("Cache") + 1 &&
        !warm.get<pl::Tu>({tu}).object, "a kind conflict cites the original tag and discards stale shapes and output");
  const auto replacement = inspect(warm, structure, structure.rfind("Cache"), false, {32, 8, 0, 24});
  check(initial && replacement && (*initial)[0] != (*replacement)[0] && (*initial)[1] != (*replacement)[1],
        "changing the tag kind invalidates both the nominal type and the immutable typedef binding");
  check(changed && inspect(warm, combined, combined.rfind("Cache"), true, wider) == changed &&
        warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
        "restoring the combined union recovers the original identity, layout, source anchors and symbol-free object");
}

// #3756. N3096 §6.7.2.1. The AMD64 SysV, AAPCS64 and Darwin arm64
// layouts round the 17-byte array up to the structure's alignment.
void union_structure_members(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto header = "/slots/layout.h";
  const std::string initial = "struct Slot { char mark; long value; };\n";
  const std::string changed = "struct Slot { char mark; long value; unsigned char extra[16]; };\n";
  const std::string incomplete = "struct Slot;\n";
  const std::string root =
      "#include \"layout.h\"\ntypedef struct Slot Slot;\n"
      "typedef union { const struct Slot by_tag; volatile Slot by_alias; unsigned char bytes[17]; short align; } U;\n";
  const auto open = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/slots/use.c", root, "use.o", {}, config);
  };
  const Probe::Value before{{16, 8, 0, 8}, {24, 8, 0, 0, 0, 0}};
  const Probe::Value after{{32, 8, 0, 8, 16}, {32, 8, 0, 0, 0, 0}};
  using Ids = std::array<ast::Fp128, 4>;
  const auto inspect = [&](pl::Session& session, const Probe::Value& expected) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || front.shapes.classes.size() != 2 || !front.shapes.classes.back().union_ ||
        !native.errors.empty() || !native.object || !native.object->symbols.empty() ||
        session.get<Probe>(tu) != expected) return std::nullopt;
    auto& in = session.interners();
    Ids ids{in.entities.fp(front.shapes.classes[0].entity), in.entities.fp(front.shapes.classes[1].entity)};
    constexpr std::array names{"by_tag", "by_alias"};
    for (std::size_t i = 0; i < names.size(); ++i) {
      const auto field = std::ranges::find_if(front.declared, [&](const auto& decl) {
        return session.byte_offset(tu, decl.second) == root.find(names[i]);
      });
      if (field == front.declared.end()) return std::nullopt;
      ids[i + 2] = in.entities.fp(field->first);
    }
    return ids;
  };
  pl::Session warm;
  open(warm);
  warm.db().set<pp::FileContent>(pp::path_id(header), initial);
  const auto ids = inspect(warm, before);
  check(ids && (*ids)[2] != (*ids)[3], "distinct fields overlap at zero and inherit the structure alignment");
  for (const auto* layout : {&changed, &incomplete, &initial}) {
    pl::Session cold;
    open(cold);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), *layout);
      if (layout == &incomplete) {
        const auto& front = session->get<pl::TuFront>(tu);
        check(front.has_errors() && !front.messages.empty() &&
              front.messages.front().offset == root.find("struct Slot by_tag") && !session->get<pl::Tu>({tu}).object,
              "removing completion diagnoses the first by-value type and clears the object");
      } else {
        check(ids && inspect(*session, layout == &changed ? after : before) == ids,
              "cold and resident layout follow the current member size while keeping nominal and field identities");
      }
    }
  }
}

// #4523. N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3. The array initially
// determines the extent, the structure the alignment. Then Pair grows.
void tagged_union_structure_members(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto header = "/value/pair.h";
  constexpr auto file = "/value/expr.c";
  const std::string initial =
      "struct Expr;\nstruct Pair { struct Expr *left; struct Expr *right; };\n"
      "typedef struct Pair Duplex;\ntypedef Duplex View;\n";
  auto changed = "\n" + initial;
  changed.insert(changed.find("};"), "unsigned char extra[9]; ");
  const std::string incomplete = "struct Pair;\ntypedef struct Pair Duplex;\ntypedef Duplex View;\n";
  const std::string root =
      "#include \"pair.h\"\nunion Value { const struct Pair pair; volatile View other; "
      "unsigned long scalar; unsigned char bytes[19]; };\n";
  const Probe::Value before{{16, 8, 0, 8}, {24, 8, 0, 0, 0, 0}};
  const Probe::Value after{{32, 8, 0, 8, 16}, {32, 8, 0, 0, 0, 0}};
  const auto open = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, root, "expr.o", {}, config);
  };
  pl::Session warm;
  open(warm);
  std::array<ast::Fp128, 2> original{};
  bool have_original = false;
  for (const auto* text : std::array<const std::string*, 4>{&initial, &changed, &incomplete, &initial}) {
    pl::Session cold;
    open(cold);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), *text);
      const auto& front = session->get<pl::TuFront>(tu);
      const auto& native = session->get<pl::Tu>({tu});
      if (text == &incomplete) {
        check(front.has_errors() && !native.object && !front.messages.empty() &&
              front.messages.front().offset == root.find("struct Pair") &&
              front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
              front.messages.front().notes.front().source->file == header &&
              front.messages.front().notes.front().source->first.line == 1 &&
              front.messages.front().notes.front().source->first.column == 8,
              "incomplete by-value member cites the type specifier and the original tag in the header");
        continue;
      }
      const auto& records = front.shapes.classes;
      if (front.has_errors() || records.size() != 2 || records[0].union_ || !records[1].union_ ||
          records[1].fields.size() != 4) {
        check(false, "publish the completed structure and its enclosing tagged union");
        continue;
      }
      auto& in = session->interners();
      const auto pair = in.intern_type(ast::TClass{records[0].entity});
      const auto& fields = records[1].fields;
      const std::array ids{in.entities.fp(records[0].entity), in.entities.fp(records[1].entity)};
      if (!have_original) {
        original = ids;
        have_original = true;
      }
      check(ids == original && ids[0] != ids[1] && fields[0] == in.qualified(pair, ast::Cv::const_) &&
            in.types.is<ast::STypedef>(fields[1]) &&
            in.canonical(fields[1]) == in.qualified(pair, ast::Cv::volatile_) &&
            fields[2] == ast::builtin(in, ast::Builtin::unsigned_long),
            "both fields retain their written types and share Pair independently of the enclosing Value");
      const auto resolves = [&](std::string_view use, std::string_view declaration) {
        const auto def = session->get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(use))});
        return def && def->path == header && def->offset == text->find(declaration);
      };
      check(resolves("Pair pair", "Pair {") && resolves("View other", "View;"),
            "the direct tag and the written synonym navigate to their own relocated declarations");
      check(session->get<Probe>(tu) == (text == &changed ? after : before) &&
            native.errors.empty() && native.object && native.object->symbols.empty(),
            "all alternatives start at zero and the maximum size is rounded to the shared alignment");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "record completion edits and recovery agree with an isolated translation");
  }
}

// #4540. N3096 §§6.2.3, 6.7.2.1 and 6.7.2.3. The array controls
// extent and the scalar controls alignment, including in the outer struct.
void structure_union_members(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto file = "/expr/use.c";
  constexpr auto header = "/expr/value.h";
  const std::string root = "#include \"value.h\"\n"
      "struct Expr { char head; const union Value value; volatile View copy; char tail; };\n";
  const std::string forward = "union Value;\ntypedef union Value View;\n";
  const std::string initial = forward + "union Value { unsigned long word; unsigned char bytes[9]; };\n";
  const std::string changed = "\n" + forward + "union Value { unsigned int word; unsigned char bytes[25]; };\n";
  const Probe::Value before{{16, 8, 0, 0}, {48, 8, 0, 8, 24, 40}};
  const Probe::Value after{{28, 4, 0, 0}, {64, 4, 0, 4, 32, 60}};
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.compatibility = mode;
  config.target = &target;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  std::array<ast::Fp128, 2> identity{};
  bool have_identity = false;
  for (auto text : {&initial, &changed, &forward, &initial}) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(pp::path_id(header), *text);
      const auto& front = s->get<pl::TuFront>(tu);
      const auto& native = s->get<pl::Tu>({tu});
      if (text == &forward) {
        check(front.has_errors() && !native.object && !front.messages.empty() &&
              front.messages.front().offset == root.find("union Value") &&
              front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
              front.messages.front().notes.front().source->file == header &&
              front.messages.front().notes.front().source->first.line == 1 &&
              front.messages.front().notes.front().source->first.column == 7,
              "a forward alone does not complete the union at the point of use");
        continue;
      }
      const auto& classes = front.shapes.classes;
      if (front.has_errors() || classes.size() != 2 || !classes[0].union_ || classes[1].union_ ||
          classes[1].fields.size() != 4) {
        check(false, "publish the two records and preserve the distinct tag kinds");
        continue;
      }
      auto& in = s->interners();
      const auto type = in.intern_type(ast::TClass{classes[0].entity});
      const auto& fields = classes[1].fields;
      const std::array ids{in.entities.fp(classes[0].entity), in.entities.fp(classes[1].entity)};
      if (!have_identity) {
        identity = ids;
        have_identity = true;
      }
      check(ids == identity && ids[0] != ids[1] && fields[1] == in.qualified(type, ast::Cv::const_) &&
            in.types.is<ast::STypedef>(fields[2]) &&
            in.canonical(fields[2]) == in.qualified(type, ast::Cv::volatile_),
            "direct and typedef members preserve qualification and the same nominal union across edits");
      for (auto name : {"Value", "View"}) {
        const auto def = s->get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<ast::u32>(root.find(name))});
        check(def && def->path == header && def->offset == text->find(name),
              "each spelling navigates to its first declaration after relocation");
      }
      check(s->get<Probe>(tu) == (text == &initial ? before : after) &&
            native.object && native.errors.empty() && native.object->symbols.empty(),
            "overlapping variants and outer padding follow both size and alignment changes");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "header completion, removal and repair agree cold and resident");
  }
  const auto reject = [&](const std::string& text, std::string_view token, bool conflict) {
    warm.set_source(tu, file, text, "use.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(token) &&
          !warm.get<pl::Tu>({tu}).object && (!conflict ||
          (front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
           front.messages.front().notes.front().source->first.column == text.find(token) + 1)), text);
  };
  reject("struct Value; struct Expr { union Value value; };", "Value", true);
  reject("union Value; struct Expr { struct Value value; };", "Value", true);
  // This spelling is outside the direct union-by-value slice. It must
  // never take the implicit structure-pointer declaration path.
  reject("union Value { int word; }; struct Expr { union Value *ptr; };", "*", false);
}

// #3639, N3096 §6.7.2.1. Adapt 352649bb8 to query the published
// field entities and real native layout across same-path edits.
void tagless_union_layout(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  const std::string original = "typedef union { unsigned char bytes[9]; unsigned long long word; } Overlay;\n";
  const std::string larger = "typedef union { unsigned char bytes[17]; unsigned long long word; } Overlay;\n";
  const std::string structure = "typedef struct { unsigned char bytes[9]; unsigned long long word; } Overlay;\n";
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.target = &target;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.compatibility = mode;
    session.set_source(tu, "overlay.c", text, "overlay.o", {}, config);
  };
  using Ids = std::array<ast::Fp128, 4>;
  const auto inspect = [&](pl::Session& session, const std::string& text, bool overlap,
                           const Probe::Value& layout) -> std::optional<Ids> {
    install(session, text);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (front.has_errors() || front.shapes.classes.size() != 1 || front.declared.size() != 4 ||
        !native.errors.empty() || !native.object || !native.object->symbols.empty() ||
        session.get<Probe>(tu) != layout) return std::nullopt;
    const auto& shape = front.shapes.classes.front();
    auto& in = session.interners();
    if (shape.fields.size() != 2 || shape.fields[1] != ast::builtin(in, ast::Builtin::unsigned_long_long) ||
        shape.union_ != overlap || shape.entity != front.declared.front().first ||
        session.get<pl::UnitShapes>(tu).classes.front().union_ != overlap) return std::nullopt;
    const std::array offsets{text.find(overlap ? "union" : "struct"), text.find("bytes"),
                             text.find("word"), text.find("Overlay")};
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      if (session.byte_offset(tu, front.declared[i].second) != offsets[i]) return std::nullopt;
      ids[i] = session.interners().entities.fp(front.declared[i].first);
    }
    return ids;
  };
  pl::Session warm;
  const Probe::Value initial{16, 8, 0, 0}, widened{24, 8, 0, 0}, sequential{24, 8, 0, 16};
  const auto first = inspect(warm, original, true, initial);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first.has_value(), "publish an overlapping union with source anchors and no native symbols");
  const auto changed = inspect(warm, larger, true, widened);
  pl::Session cold;
  check(first && changed && (*first)[0] == (*changed)[0] && (*first)[1] != (*changed)[1] &&
        (*first)[2] == (*changed)[2] && (*first)[3] == (*changed)[3] && changed == inspect(cold, larger, true, widened),
        "the larger array changes only its member identity and agrees with cold layout");
  const auto replaced = inspect(warm, structure, false, sequential);
  pl::Session separate;
  check(first && replaced && (*first)[0] != (*replaced)[0] && (*first)[3] != (*replaced)[3] &&
        replaced == inspect(separate, structure, false, sequential),
        "switching to struct changes the nominal identity and offsets even at equal size and alignment");
  // #3646. GNU member prefixes leave the N3096 §6.7.2.1 record
  // unchanged. Source anchors must still follow each written declarator.
  const auto marked = [](const std::string& plain) {
    auto text = plain;
    text.insert(text.find("unsigned long long"), "__extension__ LEAD ");
    text.insert(text.find("unsigned char"), "LEAD LEAD ");
    return "#define LEAD __extension__\n" + text;
  };
  const auto marked_union = marked(original);
  const auto marked_struct = marked(structure);
  pl::Session fresh;
  check(replaced && inspect(warm, marked_struct, false, sequential) == replaced &&
        inspect(fresh, marked_struct, false, sequential) == replaced,
        "direct and macro prefixes preserve the struct fields, canonical types and offsets");
  check(first && inspect(warm, marked_union, true, initial) == first && warm.get<pl::Tu>({tu}).object == object,
        "the same marker handling preserves both overlapping fields and the declaration-only object");
  for (const std::string token : {"__extension__", "LEAD"}) {
    auto misplaced = marked_union;
    misplaced.insert(misplaced.find("word"), token + " ");
    install(warm, misplaced);
    const auto& rejected = warm.get<pl::TuFront>(tu);
    check(rejected.has_errors() && rejected.messages.size() == 1 && rejected.shapes.classes.empty() &&
          rejected.messages.front().offset == misplaced.rfind(token) && !warm.get<pl::Tu>({tu}).object,
          "a post-type marker diagnoses the misplaced token or macro invocation without stale output");
    check(first && inspect(warm, marked_union, true, initial) == first && warm.get<pl::Tu>({tu}).object == object,
          "repair restores the original union layout, anchors, identities and object");
  }
  const std::string duplicate = "typedef union { int code; long code; } Overlay;\n";
  install(warm, duplicate);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.classes.empty() && bad.messages.size() == 1 &&
        bad.messages.front().text == "duplicate C record member name" &&
        bad.messages.front().offset == duplicate.rfind("code") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->first.column == duplicate.find("code") + 1 &&
        !warm.get<pl::Tu>({tu}).object, "the duplicate member cites both spellings and removes stale output");
  check(first && inspect(warm, original, true, initial) == first && warm.get<pl::Tu>({tu}).object == object,
        "repair restores the union's original identity, layout, anchors and object");
}

// #3635, N3096 §§6.7.6.1 and 6.7.8. Two independent consumers
// share one header, but the anonymous record identities belong to their TUs.
void record_pointer_alias_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId sibling{1};
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/image/a.c", "#include \"image.h\"\nint read_image(View view);\n", "a.o", {}, config);
    session.set_source(sibling, "/image/b.c", "#include \"image.h\"\nint size_image(View);\n", "b.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id("/image/image.h"), std::move(header));
  };
  struct Snapshot {
    ast::Fp128 record, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session, pl::TuId id) -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(id);
    const auto& native = session.get<pl::Tu>({id});
    if (sema.has_errors() || sema.shapes.classes.size() != 1 || sema.unit.entities.size() != 1 ||
        !native.object || !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto record = sema.shapes.classes.front().entity;
    const auto image = in.intern_type(ast::TClass{record});
    const auto view = ast::pointer_to(in, in.qualified(image, ast::Cv::const_));
    const auto type = ast::function_type(in, ast::builtin(in, ast::Builtin::int_), std::array{view},
                                         {.linkage = ast::LangLinkage::c});
    if (in.canonical(sema.unit.entities.front().type) != type) return std::nullopt;
    return Snapshot{in.entities.fp(record), in.types.fp(type), *native.object};
  };
  const std::string body = "typedef struct { int value; } Image;\n";
  const auto initial = body + "typedef const Image *volatile View;\n";
  const auto reordered = body + "typedef Image const *volatile View;\n";
  const std::string conflict = "typedef Image *volatile View;\n";
  pl::Session warm;
  install(warm);
  edit(warm, initial);
  const auto a = snapshot(warm, tu), b = snapshot(warm, sibling);
  check(a && b && a->record != b->record && a->type != b->type,
        "a shared anonymous record yields distinct local identities and zero-symbol objects");
  for (const auto& text : {reordered, reordered + conflict, initial}) {
    pl::Session cold;
    install(cold);
    edit(cold, text);
    edit(warm, text);
    for (const auto id : {tu, sibling}) {
      const auto& expected = id == tu ? a : b;
      if (!text.ends_with(conflict)) {
        check(expected && snapshot(warm, id) == expected && snapshot(cold, id) == expected,
              "moving const across the record alias and restoring it preserves the C signature and object");
        continue;
      }
      for (auto* session : {&warm, &cold}) {
        const auto& front = session->get<pl::TuFront>(id);
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().text == "conflicting types for C typedef" &&
              front.messages.front().where.ends_with(std::format("image.h:3:{}", conflict.find("View") + 1)) &&
              front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
              front.messages.front().notes.front().source->first.line == 2 && !session->get<pl::Tu>({id}).object,
              "an incompatible pointee cites both header typedefs and suppresses output in both units");
      }
    }
  }
}

// #3826. N3096 §§6.7.2.1, 6.7.6.1 and 6.7.8. Equal pointer geometry
// must not hide a changed function signature or a moved alias declaration.
void function_member_edits(const ast::Target& target, ast::Compatibility mode) {
  using Layout = c23_tentative_object_test::RecordLayoutProbe;
  constexpr auto root = "/c23-hooks/consumer.c";
  constexpr auto path = "/c23-hooks/signature.h";
  const std::string source = "#include \"signature.h\"\nstruct Hooks {\n"
      "  Hook *load;\n  Hook *const store;\n  Hook *volatile flush;\n  Hook *close;\n};\n";
  const std::string initial = "typedef int Hook(int);\n";
  const std::string synonym = "typedef int Base(int);\ntypedef Base Hook;\n";
  const std::string changed = "\ntypedef long Hook(int);\n";
  const auto setup = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, root, text, "consumer.o", {}, config);
  };
  using Ids = std::array<ast::Fp128, 5>;
  const auto inspect = [&](pl::Session& session, const std::string& header, unsigned line,
                           ast::Builtin result) -> std::optional<Ids> {
    session.db().set<pp::FileContent>(pp::path_id(path), header);
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (front.has_errors() || front.shapes.classes.size() != 1 || front.shapes.classes.front().fields.size() != 4 ||
        front.declared.size() < 6 || !object || !object->symbols.empty() ||
        std::ranges::any_of(object->sections, [](const auto& part) { return !part.relocs.empty(); }) ||
        session.get<Layout>(tu) != Layout::Value{32, 8, 0, 8, 16, 24}) return std::nullopt;
    auto& in = session.interners();
    const auto signature = ast::function_type(in, ast::builtin(in, result),
        std::array{ast::builtin(in, ast::Builtin::int_)}, {.linkage = ast::LangLinkage::c});
    const auto pointer = ast::pointer_to(in, signature);
    const auto& record = front.shapes.classes.front();
    const auto trace = pl::TuFront::show(front);
    const auto declaration = header.find("Hook");
    const auto column = line == 1 ? declaration + 1 : declaration - header.rfind('\n', declaration);
    constexpr std::array names{"load", "store", "flush", "close"};
    constexpr std::array qualifiers{ast::Cv::none, ast::Cv::const_, ast::Cv::volatile_, ast::Cv::none};
    Ids ids;
    ids[0] = in.entities.fp(record.entity);
    auto use = source.find("  Hook") + 2;
    for (std::size_t index = 0; index < names.size(); ++index) {
      const auto& field = front.declared[front.declared.size() - 4 + index];
      const auto reference = session.get<pl::DefinitionAt>({tu, pp::path_id(root), static_cast<ast::u32>(use)});
      if (!reference || reference->path != path || reference->offset != declaration ||
          !trace.contains(std::format("C function member typedef Hook at {}:{}:3 declared at {}:{}:{}",
                                      root, index + 3, path, line, column)) ||
          session.byte_offset(tu, field.second) != source.find(names[index]) ||
          in.canonical(record.fields[index]) != ast::with_cv(pointer, qualifiers[index])) return std::nullopt;
      ids[index + 1] = in.entities.fp(field.first);
      use = source.find("Hook", use + 4);
    }
    return ids;
  };
  pl::Session warm, cold;
  setup(warm, source);
  const auto first = inspect(warm, initial, 1, ast::Builtin::int_);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first && inspect(warm, synonym, 2, ast::Builtin::int_) == first,
        "introducing a synonym moves the four typedef destinations and preserves canonical field identities");
  setup(cold, source);
  const auto updated = inspect(warm, changed, 2, ast::Builtin::long_);
  check(first && updated && updated->front() == first->front() && (*updated)[1] != (*first)[1] &&
        updated == inspect(cold, changed, 2, ast::Builtin::long_) &&
        warm.get<pl::Tu>({tu}).object == object && cold.get<pl::Tu>({tu}).object == object,
        "a changed result type refreshes the field identity and agrees with cold layout and object bytes");
  auto bare = source;
  bare.erase(bare.find("*load"), 1);
  setup(warm, bare);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().source &&
        bad.messages.front().source->file == root && bad.messages.front().source->first.line == 3 &&
        bad.messages.front().source->first.column == 8 && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes.front().source && bad.messages.front().notes.front().source->file == path &&
        bad.messages.front().notes.front().source->first.line == 2 &&
        bad.messages.front().notes.front().source->first.column == 14 && !warm.get<pl::Tu>({tu}).object,
        "the bare function member cites the current header alias and suppresses output");
  setup(warm, source);
  check(first && inspect(warm, initial, 1, ast::Builtin::int_) == first && warm.get<pl::Tu>({tu}).object == object,
        "restoring the star and header restores the original layout, navigation, identities and object");
}

// #3665. N3096 §§6.2.1, 6.2.7, 6.7.6.1 and 6.7.6.3.
// Adapt fde7c999b to edit only the included declaration, then change
// the nested signature while keeping the outer pointer geometry fixed.
void grouped_callback_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/callbacks/provider.h";
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/callbacks/request.c", "#include \"provider.h\"\n", "request.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  struct Snapshot {
    ast::Fp128 entity, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, ast::Cv pointee) -> std::optional<Snapshot> {
    edit(session, text);
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.unit.entities.size() != 1 || !sema.unit.functions.empty() ||
        !native.errors.empty() || !native.object || !native.object->symbols.empty() ||
        std::ranges::any_of(native.object->sections, [](const auto& section) { return !section.relocs.empty(); }))
      return std::nullopt;
    const auto& fn = sema.unit.entities.front();
    auto& in = session.interners();
    const auto context = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, pointee));
    const auto result = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto nested = ast::function_type(in, result, std::array{context}, {.linkage = ast::LangLinkage::c});
    const auto outer = ast::function_type(in, ast::builtin(in, ast::Builtin::int_),
        std::array{ast::pointer_to(in, nested)}, {.linkage = ast::LangLinkage::c});
    const auto& declarations = session.get<pl::TuFront>(tu).declared;
    const auto site = std::ranges::find_if(declarations, [&](const auto& entry) { return entry.first == fn.id; });
    if (fn.lang != ast::LangLinkage::c || in.canonical(fn.type) != outer || site == declarations.end() ||
        session.byte_offset(tu, site->second) != text.find("inspect")) return std::nullopt;
    return Snapshot{in.entities.fp(fn.id), in.types.fp(outer), *native.object};
  };
  const std::string initial = "typedef void *(*Choose)(void *);\nint inspect(Choose selected);\n";
  const std::string qualified = "typedef void *(*const Choose)(void *);\nint inspect(Choose selected);\n";
  const std::string grouped = "int inspect(void *(*const selected)(void *context));\n";
  const std::string abstract = "int inspect(void *(*)(void *));\n";
  const std::string changed = "  int inspect(void *(*selected)(const void *context));\n";
  pl::Session warm;
  install(warm);
  const auto first = inspect(warm, initial, ast::Cv::none);
  check(first.has_value(), "an ordinary callback typedef names a nested C function type without native references");
  for (const auto& spelling : {qualified, grouped, abstract, initial + grouped}) {
    pl::Session cold;
    install(cold);
    check(first && inspect(warm, spelling, ast::Cv::none) == first && inspect(cold, spelling, ast::Cv::none) == first,
          "typedef CV, named and abstract grouped spellings retain identity, current source and cold object");
  }
  pl::Session fresh;
  install(fresh);
  const auto replacement = inspect(warm, changed, ast::Cv::const_);
  check(first && replacement && first->type != replacement->type && first->object == replacement->object &&
        replacement == inspect(fresh, changed, ast::Cv::const_),
        "a nested pointee CV edit changes the signature even with the same outer C name and empty object");
  for (auto* session : {&warm, &fresh}) {
    edit(*session, initial + changed);
    const auto& bad = session->get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("provider.h:3:7") &&
          bad.messages.front().text == "incompatible declarations of C function" &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->file == header &&
          bad.messages.front().notes.front().source->first.line == 2 &&
          bad.messages.front().notes.front().source->first.column == 5 && !session->get<pl::Tu>({tu}).object,
          "conflicting typedef and grouped callback declarations cite both header names and discard old output");
    check(first && inspect(*session, grouped, ast::Cv::none) == first,
          "repair restores the grouped callback and its original symbol-free object");
  }
}

// #3554, N3096 §§6.7.3/2 and 6.7.6.3/14. Removing the outer
// qualification must leave both the inner pointer CV and pointee CV intact.
void prototype_restrict_edits(const ast::Target& target, ast::Compatibility mode) {
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/reader/use.c", "#include \"api.h\"\n", "use.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id("/reader/api.h"), std::move(header));
  };
  struct Snapshot {
    ast::Fp128 entity, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session) -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.unit.entities.size() != 1 || !native.object ||
        !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
    const auto& fn = sema.unit.entities.front();
    auto& in = session.interners();
    const auto inner = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_), ast::Cv::const_);
    const auto context = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_));
    const auto type = ast::function_type(in, ast::builtin(in, ast::Builtin::int_),
                                         std::array{ast::pointer_to(in, inner), context}, {.linkage = ast::LangLinkage::c});
    if (in.canonical(fn.type) != type) return std::nullopt;
    return Snapshot{in.entities.fp(fn.id), in.types.fp(type), *native.object};
  };
  const std::string plain = "int read_text(const char *const *, void *);\n";
  pl::Session warm;
  install(warm);
  edit(warm, plain);
  const auto first = snapshot(warm);
  check(first.has_value(), "the plain prototype preserves nested pointer qualification");
  for (const auto spelling : {"restrict", "__restrict", "__restrict__"}) {
    const auto text = std::format("#define OUTER {}\nint read_text(const char *const *OUTER src, void *{});\n",
                                  spelling, spelling) + plain;
    pl::Session cold;
    install(cold);
    edit(cold, text);
    edit(warm, text);
    check(first && snapshot(warm) == first && snapshot(cold) == first,
          "raw and macro outer spellings preserve the C entity, nested CV and declaration-only object");
  }
  const std::string bad = "int read_text(const char *const restrict *src, void *);\n";
  pl::Session failed;
  install(failed);
  for (auto* session : {&warm, &failed}) {
    edit(*session, bad);
    const auto& front = session->get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("api.h:1:{}", bad.find("restrict") + 1)) &&
          front.messages.front().text == "C restrict is supported only on the outermost pointer in a direct prototype parameter" &&
          !session->get<pl::Tu>({tu}).object, "an inner restriction must be diagnosed at the qualifier");
  }
  edit(warm, plain);
  check(first && snapshot(warm) == first, "repair restores the original declaration and object");
}

// #3656, N3096 §§6.3.2.1, 6.5.2.2 and 6.5.16.1. Keep the
// receiving declaration fixed while editing the second argument's type.
void record_pointer_forwarding(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId provider{1};
  const std::string body = "int relay(int value, Observe const slot) { return inspect(value, slot); }";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/relay/caller.c",
        "#include \"view.h\"\nstruct Beacon;\nint inspect(int, const struct Beacon *);\n" + body +
        "\nint main(void) { return relay(29, 0); }\n", "caller.o", {}, config);
    session.set_source(provider, "/relay/provider.c",
        "struct Beacon; int inspect(int value, const struct Beacon *input) { return value; }\n",
        "provider.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id("/relay/view.h"), std::move(header));
  };
  const std::string original = "typedef const struct Beacon *Observe;\n";
  const std::string equivalent = "typedef struct Beacon const *Observe;\n";
  const std::string conflict = "typedef const struct Other *Observe;\n";
  pl::Session warm;
  setup(warm);
  edit(warm, original);
  const auto first = warm.get<pl::Tu>({tu}).object;
  const auto receiver = warm.get<pl::Tu>({provider}).object;
  check(first && receiver, "emit both the two-slot forwarding caller and its provider");
  if (first && receiver && &target == &ast::x86_64_linux)
    check(pl::link_executable(std::array{*first, *receiver}, "relay").has_value(),
          "link a null call through the record pointer relay to the separate provider");
  for (const auto& header : {equivalent, conflict, original}) {
    pl::Session fresh;
    setup(fresh);
    for (auto* session : {&warm, &fresh}) {
      edit(*session, header);
      const auto& front = session->get<pl::TuFront>(tu);
      const auto& native = session->get<pl::Tu>({tu});
      if (header == conflict) {
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().where.ends_with(std::format("caller.c:4:{}", body.rfind("slot") + 1)) &&
              front.messages.front().text == "C address argument needs a matching pointer parameter" && !native.object,
              "a mismatched header tag diagnoses the second argument and suppresses the old object");
      } else {
        check(first && !front.has_errors() && native.errors.empty() && native.object == first,
              "equivalent qualification and restoration yield identical cold and resident objects");
      }
    }
    check(receiver && warm.get<pl::Tu>({provider}).object == receiver, "the provider is independent of view.h");
  }
}

// #3662, N3096 §§6.2.3, 6.7.6.1, 6.7.6.3 and 6.7.8. A header
// edit can change the written result without changing the C signature.
void alias_result_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  constexpr auto header = "/ports/api.h";
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/ports/use.c", "#include \"api.h\"\n", "use.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  struct Snapshot {
    ast::Fp128 tag, alias, function, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, ast::Cv cv,
                           const Probe::Value& layout) -> std::optional<Snapshot> {
    edit(session, text);
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.unit.entities.size() != 1 || !sema.unit.functions.empty() ||
        sema.declared.size() < 3 || !native.errors.empty() || !native.object || !native.object->symbols.empty() ||
        std::ranges::any_of(native.object->sections, [](const auto& section) { return !section.relocs.empty(); }) ||
        session.get<Probe>(tu) != layout) return std::nullopt;
    const auto& tag = sema.declared[0];
    const auto& alias = sema.declared[1];
    const auto& fn = sema.unit.entities.front();
    auto& in = session.interners();
    const auto nominal = in.intern_type(ast::TClass{tag.first});
    const auto pointer = ast::pointer_to(in, in.qualified(nominal, cv));
    const auto expected = ast::function_type(in, pointer, std::array{ast::builtin(in, ast::Builtin::int_)},
                                             {.linkage = ast::LangLinkage::c});
    const auto site = std::ranges::find_if(sema.declared, [&](const auto& entry) { return entry.first == fn.id; });
    if (in.canonical(fn.type) != expected || fn.lang != ast::LangLinkage::c || tag.first == alias.first ||
        site == sema.declared.end() || session.byte_offset(tu, site->second) != text.find("open_port") ||
        session.byte_offset(tu, tag.second) != text.find("Port") ||
        session.byte_offset(tu, alias.second) != text.find("Handle")) return std::nullopt;
    return Snapshot{in.entities.fp(tag.first), in.entities.fp(alias.first), in.entities.fp(fn.id),
                    in.types.fp(expected), *native.object};
  };
  const std::string alias = "typedef struct Port Handle;\n";
  const std::string prototype = "const Handle *open_port(int);\n";
  const std::string body = "struct Port { int value; };\n";
  const std::string equivalent = "const struct Port *open_port(int);\n"
                                 "typedef const struct Port *Reader; Reader open_port(int);\n";
  const std::string wide = "struct Port { long long value; };\n";
  pl::Session warm;
  install(warm);
  const auto initial = inspect(warm, alias + prototype, ast::Cv::const_, {});
  check(initial.has_value(), "a named opaque alias forms a qualified result with separate tag and typedef anchors");
  for (const auto& [text, layout] : std::array{
           std::pair{alias + prototype + body + equivalent, Probe::Value{4, 4, 0}},
           std::pair{"\n" + alias + wide + equivalent + prototype, Probe::Value{8, 8, 0}}}) {
    pl::Session cold;
    install(cold);
    check(initial && inspect(warm, text, ast::Cv::const_, layout) == initial &&
          inspect(cold, text, ast::Cv::const_, layout) == initial,
          "completion and layout edits retain the canonical pointer, current declaration sites and cold object");
  }
  // #3663, N3096 §6.7.6/1,6. Change the declaration name's
  // grouping and source position without changing its type or entity.
  const std::string grouped = "extern const Handle *(open_port)(int) __attribute__((nothrow));\n";
  const std::string raw = "const struct Port *(open_port)(int);\n";
  for (const auto& spelling : {grouped + prototype, raw + grouped, prototype + grouped}) {
    pl::Session fresh;
    install(fresh);
    check(initial && inspect(warm, alias + spelling, ast::Cv::const_, {}) == initial &&
          inspect(fresh, alias + spelling, ast::Cv::const_, {}) == initial,
          "grouping a prototype name retains its C function identity, current identifier and cold object");
  }
  const std::string mismatch = "const Handle *(open_port)(unsigned);\n";
  pl::Session failed;
  install(failed);
  for (auto* session : {&warm, &failed}) {
    edit(*session, alias + grouped + mismatch);
    const auto& bad = session->get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 &&
          bad.messages.front().text == "incompatible declarations of C function" &&
          bad.messages.front().where.ends_with(std::format("api.h:3:{}", mismatch.find("open_port") + 1)) &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->file == header &&
          bad.messages.front().notes.front().source->first.line == 2 &&
          bad.messages.front().notes.front().source->first.column == grouped.find("open_port") + 1 &&
          !session->get<pl::Tu>({tu}).object,
          "a grouped prototype mismatch points to both identifiers and suppresses output cold and resident");
    check(initial && inspect(*session, alias + grouped + raw, ast::Cv::const_, {}) == initial,
          "repairing the second declaration recovers the grouped prototype and symbol-free object");
  }
  const auto adjusted = alias + "volatile Handle *open_port(int);\n";
  pl::Session cold;
  install(cold);
  const auto changed = inspect(warm, adjusted, ast::Cv::volatile_, {});
  check(initial && changed && initial->tag == changed->tag && initial->alias == changed->alias &&
        initial->type != changed->type && changed == inspect(cold, adjusted, ast::Cv::volatile_, {}),
        "a qualifier-only header edit changes the signature and preserves the ordinary binding");
  for (const std::string_view conflict : {"volatile Handle *open_port(int);", "const struct Other *open_port(int);"}) {
    const auto text = alias + prototype + "struct Other;\n" + std::string(conflict) + "\n";
    edit(warm, text);
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().text == "incompatible declarations of C function" &&
          bad.messages.front().where.ends_with(std::format("api.h:4:{}", conflict.find("open_port") + 1)) &&
          bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
          bad.messages.front().notes.front().source->file == header &&
          bad.messages.front().notes.front().source->first.line == 2 &&
          bad.messages.front().notes.front().source->first.column == prototype.find("open_port") + 1 &&
          !warm.get<pl::Tu>({tu}).object, "a return conflict cites both header names and removes the old object");
    check(initial && inspect(warm, alias + prototype, ast::Cv::const_, {}) == initial,
          "restoring the incomplete declaration recovers its original type, locations and native object");
  }
}

// #3841. N3096 §§6.2.7 and 6.7.6.3. Adapt c477aba56 to all native profiles.
void tagless_prototype_pointer_header(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/c23-tagless-parameter/consumer.c";
  constexpr auto header = "/c23-tagless-parameter/api.h";
  constexpr std::string_view root =
      "#include \"api.h\"\n"
      "int save(const View *state);\n"
      "int save(Packet const *);\n";
  const std::string definitions =
      "typedef struct { int value; } Packet;\n"
      "typedef struct { int value; } Other;\n";
  const auto original = definitions + "typedef Packet View;\n";
  const auto moved = "\n" + original;
  const auto prepare = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, std::string(root), "tagless-parameter.o", {}, config);
  };
  const auto set_header = [&](pl::Session& session, std::string content) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(content));
  };
  const auto navigation = [&](pl::Session& session) {
    return session.get<pl::DefinitionAt>({tu, pp::path_id(file), static_cast<std::uint32_t>(root.find("View"))});
  };
  const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({tu}).object; };
  const auto trace = [&](pl::Session& session) { return session.get<pl::TuFront>(tu).source_declaration_trace; };

  pl::Session warm;
  prepare(warm);
  set_header(warm, original);
  const auto initial_object = object(warm);
  const auto initial_location = navigation(warm);
  const auto initial_trace = trace(warm);
  check(initial_object && initial_object->symbols.empty() &&
        std::ranges::all_of(initial_object->sections, [](const auto& section) { return section.relocs.empty(); }) &&
        initial_location &&
        initial_location->path == header && initial_location->offset == original.find("View") &&
        initial_trace.contains("C prototype record typedef View at /c23-tagless-parameter/consumer.c:2:16"
                               " declared at /c23-tagless-parameter/api.h:3:16"),
        "navigate from a written anonymous record synonym and emit a declaration-only object");

  set_header(warm, moved);
  pl::Session cold;
  prepare(cold);
  set_header(cold, moved);
  const auto warm_location = navigation(warm);
  const auto cold_location = navigation(cold);
  const auto moved_object = object(warm);
  check(warm_location && warm_location->path == header && warm_location->offset == moved.find("View") &&
        cold_location && cold_location->path == warm_location->path && cold_location->offset == warm_location->offset &&
        moved_object && moved_object->symbols.empty() && moved_object == object(cold) &&
        trace(warm) == trace(cold) && trace(warm).contains("declared at /c23-tagless-parameter/api.h:4:16"),
        "move the typedef declaration site without changing cold and resident agreement");

  set_header(warm, definitions + "typedef Other View;\n");
  const auto& errors = warm.get<pl::TuFront>(tu).messages;
  check(errors.size() == 1 && errors.front().text == "incompatible declarations of C function" &&
        errors.front().source && errors.front().source->first.line == 3 && errors.front().source->first.column == 5 &&
        errors.front().notes.size() == 1 && errors.front().notes.front().source &&
        errors.front().notes.front().source->first.line == 2 &&
        errors.front().notes.front().source->first.column == 5 && !object(warm),
        "an anonymous record of the same layout conflicts at the two prototype sites");

  set_header(warm, original);
  const auto restored = navigation(warm);
  check(initial_location && restored && restored->path == initial_location->path &&
        restored->offset == initial_location->offset && object(warm) == initial_object &&
        trace(warm) == initial_trace, "recover the original source reference and object after the conflicting header edit");
}

// #3650, N3096 §§6.2.7, 6.7.6.1, 6.7.6.3 and 6.7.8.
// Adapt c863b216e to the resident record and prototype probes.
void edit_record_parameter_header(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto root = "#include \"number.h\"\nint close(const Port *);\n";
  constexpr auto path = "/c23-alias/record-parameter.c";
  constexpr auto opaque = "typedef struct Holder Port;\n";
  constexpr auto complete = "typedef struct Holder { int index; } Port;\n";
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, path, root, "record-parameter.o", {}, config);
  };
  const auto header = [](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id("/c23-alias/number.h"), std::move(text));
  };
  const auto signature = [](pl::Session& session) -> std::optional<ast::Fp128> {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.entities.size() != 1) return std::nullopt;
    const auto& in = session.interners();
    const auto type = in.canonical(unit.entities.front().type);
    const auto function = in.types.get<ast::TFunction>(type);
    const auto params = in.seqs.elements(function.params);
    if (function.linkage != ast::LangLinkage::c || params.size() != 1 || !ast::is_pointer(in, params.front()))
      return std::nullopt;
    const auto pointee = ast::pointee_of(in, params.front());
    if (!in.types.is<ast::TClass>(pointee) || ast::cv_of(pointee) != ast::Cv::const_) return std::nullopt;
    return in.types.fp(type);
  };
  pl::Session resident;
  install(resident);
  header(resident, opaque);
  const auto original_type = signature(resident);
  const auto original_object = resident.get<pl::Tu>({tu}).object;
  check(original_type && original_object && original_object->symbols.empty(),
        "publish a const pointer-to-opaque record prototype without a native symbol");

  header(resident, complete);
  pl::Session fresh;
  install(fresh);
  header(fresh, complete);
  check(original_type && signature(resident) == original_type && signature(fresh) == original_type &&
        resident.get<pl::Tu>({tu}).object == original_object &&
        fresh.get<pl::Tu>({tu}).object == original_object,
        "completing the tagged record at the original include path keeps its exact pointer signature and object");

  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  check(resident.get<Probe>(tu) == Probe::Value{4, 4, 0} && fresh.get<Probe>(tu) == Probe::Value{4, 4, 0},
        "both sessions expose the completed nominal pointee layout");
  const std::string equivalent = std::string(opaque) +
      "typedef const struct Holder *View;\nint close(View);\nint close(const struct Holder *);\n";
  header(resident, equivalent);
  check(original_type && signature(resident) == original_type && resident.get<Probe>(tu).empty() &&
        resident.get<pl::Tu>({tu}).object == original_object,
        "pointer typedef, ordinary alias and raw tag reconcile after removing the complete definition");
  const std::string changed = "typedef struct Alternate Port;\n";
  header(resident, changed);
  pl::Session cold;
  install(cold);
  header(cold, changed);
  const auto retargeted = signature(resident);
  check(original_type && retargeted && retargeted != original_type && retargeted == signature(cold) &&
        resident.get<pl::Tu>({tu}).object == original_object && cold.get<pl::Tu>({tu}).object == original_object,
        "a different opaque tag changes the signature even with identical pointer geometry and no symbols");
  const std::string conflict = std::string(opaque) + "int close(volatile Port *);\n";
  header(resident, conflict);
  const auto& bad = resident.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("record-parameter.c:2:5") &&
        bad.messages.front().text == "incompatible declarations of C function" &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->file == "/c23-alias/number.h" &&
        bad.messages.front().notes.front().source->first.line == 2 &&
        bad.messages.front().notes.front().source->first.column == 5 && !resident.get<pl::Tu>({tu}).object,
        "a pointee CV conflict cites the root and previous header name and suppresses stale output");

  header(resident, "struct Holder;\n");
  const auto& missing = resident.get<pl::TuFront>(tu);
  check(missing.has_errors() && missing.messages.size() == 1 &&
        missing.messages.front().where.ends_with("record-parameter.c:2:17") &&
        !resident.get<pl::Tu>({tu}).object, "the tag alone cannot bind the missing ordinary typedef use");

  header(resident, opaque);
  check(original_type && signature(resident) == original_type && resident.get<pl::Tu>({tu}).object == original_object,
        "restoring the typedef recovers the original canonical signature and symbol-free native object");
}

// #3551, N3096 §§6.2.1, 6.7.2.3 and 6.7.6.3. Only the included
// header changes. A later completion cannot make the tag visible earlier.
void direct_tag_parameter_edits(const ast::Target& target, ast::Compatibility mode) {
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/frames/use.c", "#include \"api.h\"\n", "use.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id("/frames/api.h"), std::move(header));
  };
  struct Snapshot {
    ast::Fp128 tag, function, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session, ast::Cv cv, bool complete) -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.declared.empty() || sema.unit.entities.size() != 1 ||
        !native.object || !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto tag = sema.declared.front().first;
    if (complete) {
      if (sema.shapes.classes.size() != 1 || sema.shapes.classes.front().entity != tag) return std::nullopt;
    } else if (!sema.shapes.classes.empty()) return std::nullopt;
    const auto& fn = sema.unit.entities.front();
    const auto param = ast::pointer_to(in, ast::with_cv(in.intern_type(ast::TClass{tag}), cv));
    const auto type = ast::function_type(in, ast::builtin(in, ast::Builtin::long_), std::array{param},
                                         {.linkage = ast::LangLinkage::c});
    if (in.canonical(fn.type) != type) return std::nullopt;
    return Snapshot{in.entities.fp(tag), in.entities.fp(fn.id), in.types.fp(type), *native.object};
  };
  const std::string forward = "struct Frame;\n";
  const std::string body = "struct Frame { int ticks; };\n";
  const std::string use = "extern long tick(struct Frame *volatile value) __attribute__((__nothrow__));\n";
  pl::Session warm;
  install(warm);
  edit(warm, forward + use);
  const auto first = snapshot(warm, ast::Cv::none, false);
  check(first.has_value(), "a visible forward suffices for a direct pointer parameter and emits no symbols");
  for (const auto& text : {forward + use + body, body + use}) {
    pl::Session cold;
    install(cold);
    edit(cold, text);
    edit(warm, text);
    check(first && snapshot(warm, ast::Cv::none, true) == first && snapshot(cold, ast::Cv::none, true) == first,
          "completion on either side of the prototype preserves tag, C signature, external entity and object");
  }
  pl::Session missing;
  install(missing);
  for (auto* session : {&warm, &missing}) {
    edit(*session, use + body);
    const auto& front = session->get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("api.h:1:{}", use.find("Frame") + 1)) &&
          front.messages.front().text == "C struct parameter needs a prior visible tag declaration" &&
          !session->get<pl::Tu>({tu}).object, "a trailing definition cannot repair missing prototype scope lookup");
  }
  edit(warm, forward + "extern long tick(const struct Frame *);\n");
  const auto qualified = snapshot(warm, ast::Cv::const_, false);
  check(first && qualified && first->tag == qualified->tag && first->type != qualified->type,
        "changing pointee qualification changes the function type and retains the tag");
  edit(warm, forward + use);
  check(first && snapshot(warm, ast::Cv::none, false) == first, "restoring the header recovers the original result");
}

// #3546 and #3559, N3096 §6.7.6.3. Editing a GNU prototype attribute
// must not change the external C entity, its type or the declaration-only object.
void gnu_prototype_header_edits(const ast::Target& target, ast::Compatibility mode) {
  const auto install = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/ticks/use.c", "#include \"clock.h\"\n", "use.o", {}, config);
  };
  const auto edit = [](pl::Session& session, std::string header) {
    session.db().set<pp::FileContent>(pp::path_id("/ticks/clock.h"), std::move(header));
  };
  struct Snapshot {
    ast::Fp128 entity, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session) -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.unit.entities.size() != 1 || !native.object ||
        !native.object->symbols.empty() || !native.errors.empty()) return std::nullopt;
    const auto& fn = sema.unit.entities.front();
    if (fn.lang != ast::LangLinkage::c || fn.linkage != ast::Linkage::external) return std::nullopt;
    auto& in = session.interners();
    return Snapshot{in.entities.fp(fn.id), in.types.fp(in.canonical(fn.type)), *native.object};
  };
  const std::string plain = "extern long time_ticks(void);\n";
  const std::string annotated = "#define PROMISE __attribute__((__nothrow__))\nextern long time_ticks(void) PROMISE;\n";
  const std::string bad = "extern long time_ticks(void) __attribute__((__nothrow__(1)));\n";
  pl::Session warm, cold, failed;
  install(warm);
  edit(warm, plain);
  const auto baseline = snapshot(warm);
  install(cold);
  edit(cold, annotated);
  edit(warm, annotated);
  check(baseline && snapshot(warm) == baseline && snapshot(cold) == baseline,
        "macro annotation agrees with a fresh session and preserves plain C identity and object");
  install(failed);
  for (auto* session : {&warm, &failed}) {
    edit(*session, bad);
    const auto& front = session->get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("clock.h:1:{}", bad.find('1') + 1)) &&
          front.messages.front().text == "the GNU nothrow attribute takes no arguments" &&
          !session->get<pl::Tu>({tu}).object, "bad attribute argument identifies the header token and suppresses output");
  }
  edit(warm, annotated);
  check(baseline && snapshot(warm) == baseline, "repair restores the declaration-only object");
  edit(warm, plain);
  check(baseline && snapshot(warm) == baseline, "removing the promise restores the original plain prototype");

  // Index fixed parameters after adjustment. Editing the last ordinal
  // to the intervening scalar must invalidate an otherwise unchanged TU.
  const std::string prototype = "int consume(char *restrict, int, void *);\n";
  const std::string suffix = "int consume(char *restrict, int, void *) __attribute__((nothrow, nonnull(1, ";
  const auto raw = suffix + "3)));\n";
  const auto invalid = suffix + "2)));\n";
  const std::string expanded =
      "#define CONTRACT(args) __attribute__((__nonnull__ args))\n"
      "#define SLOT 3U\n"
      "int consume(char *restrict, int, void *) __attribute__((__nothrow__)) CONTRACT((SLOT, 1, SLOT));\n";
  edit(warm, prototype);
  const auto unmarked = snapshot(warm);
  check(unmarked.has_value(), "the declaration-only pointer prototype has no native symbols");
  for (const auto& header : {expanded, raw, invalid, raw, prototype}) {
    pl::Session fresh;
    install(fresh);
    for (auto* session : {&warm, &fresh}) {
      edit(*session, header);
      if (header == invalid) {
        const auto& front = session->get<pl::TuFront>(tu);
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().where.ends_with(std::format("clock.h:1:{}", suffix.size() + 1)) &&
              front.messages.front().text == "GNU nonnull parameter index must select a pointer parameter" &&
              !session->get<pl::Tu>({tu}).object,
              "an ordinal naming the scalar identifies the edited header token and suppresses native output");
      } else {
        check(unmarked && snapshot(*session) == unmarked,
              "macro, raw, repaired and plain prototypes agree on C identity, type and native object");
      }
    }
  }
}

// N3096 §§6.2.2, 6.7.6.1, 6.9.2, 7.23.1 (#3799).
void declaration_only_stream_pointers(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto main_path = "/c23-extern-pointers/streams.c";
  constexpr auto header_path = "/c23-extern-pointers/provider.h";
  const std::string provider = "typedef struct StreamState FILE;\nextern FILE *stdin;\n"
                               "extern FILE *stdout;\nextern FILE *stderr;\n#define stdin stdin\n";
  const std::string include = "#include \"provider.h\"\n";
  const std::string source_text = include + "extern struct StreamState *stdin;\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto set_inputs = [&](pl::Session& session, const std::string& header, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header_path), header);
    session.set_source(tu, main_path, text, "streams.o", {}, config);
  };
  const auto input_entity = [](const pl::SemaResult& sema) {
    return std::ranges::find_if(sema.unit.entities, [](const auto& entity) { return entity.name == "stdin"; });
  };
  pl::Session warm;
  set_inputs(warm, provider, source_text);
  const auto& opaque = warm.get<pl::TuSema>(tu);
  const auto input = input_entity(opaque);
  if (opaque.has_errors() || input == opaque.unit.entities.end()) {
    check(false, "the C provider declares an opaque stream pointer");
    return;
  }
  const auto entity = input->id;
  const auto type = input->type;
  const auto first_object = warm.get<pl::Tu>({tu}).object;
  const auto streams = std::ranges::count_if(opaque.unit.entities, [](const auto& value) {
    return value.name == "stdin" || value.name == "stdout" || value.name == "stderr";
  });
  check(streams == 3 && warm.interners().types.is<ast::TPointer>(type) &&
        input->lang == ast::LangLinkage::c && input->linkage == ast::Linkage::external &&
        opaque.unit.variables.empty() && first_object && first_object->symbols.empty() &&
        std::ranges::all_of(first_object->sections, [](const auto& section) { return section.relocs.empty(); }),
        "three C extern pointer declarations publish types without objects, references or relocations");

  const auto completed = provider + "struct StreamState { int position; };\n";
  set_inputs(warm, completed, source_text);
  const auto& warm_sema = warm.get<pl::TuSema>(tu);
  const auto completed_input = input_entity(warm_sema);
  pl::Session cold;
  set_inputs(cold, completed, source_text);
  check(!warm_sema.has_errors() && completed_input != warm_sema.unit.entities.end() &&
        completed_input->id == entity && completed_input->type == type && warm_sema.unit.variables.empty() &&
        first_object && warm.get<pl::Tu>({tu}).object == first_object && cold.get<pl::Tu>({tu}).object == first_object,
        "completing the pointee retains the C entity and matches the cold empty object");

  set_inputs(warm, "\n" + completed, include + "extern const FILE *stdin;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  if (bad.has_errors() && bad.messages.size() == 1) {
    const auto& message = bad.messages.front();
    check(message.source && message.source->first.line == 2 && message.source->first.column == 20 &&
          message.notes.size() == 1 && message.notes.front().source &&
          message.notes.front().source->first.line == 3 && message.notes.front().source->first.column == 14 &&
          !warm.get<pl::Tu>({tu}).object,
          "a new qualifier conflict and its moved header declaration retain their physical sites");
  } else {
    check(false, "a pointee qualifier conflict yields one diagnostic");
  }

  set_inputs(warm, provider, source_text);
  const auto& restored = warm.get<pl::TuSema>(tu);
  const auto restored_input = input_entity(restored);
  check(!restored.has_errors() && restored_input != restored.unit.entities.end() &&
        restored_input->id == entity && restored_input->type == type && first_object &&
        warm.get<pl::Tu>({tu}).object == first_object, "restoring the opaque declarations recovers their native object");
}

// N3096 §§6.2.2, 6.2.7, 6.7.6.1–2 and 6.9.2 (#3576).
// Adapt the declaration and qualifier edits from f98953ade and bf05cb172.
void declaration_only_pointer_arrays(const ast::Target& target, ast::Compatibility mode) {
  using enum ast::Cv;
  const std::string two = "#define POINTER_CV const volatile\n"
                          "typedef const char ZoneCode;\n"
                          "extern ZoneCode * POINTER_CV zone_labels[2];\n"
                          "extern const char * volatile const zone_labels[02U];\n";
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "zones.c", text, "zones.o", {}, config);
  };
  struct Snapshot {
    ast::Fp128 entity, type;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, ast::Cv pointee, ast::Cv element,
                           unsigned extent) -> std::optional<Snapshot> {
    install(session, text);
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (sema.has_errors() || sema.unit.entities.size() != 1 || !sema.unit.variables.empty() ||
        !object || !object->symbols.empty() || std::ranges::any_of(object->sections, [](const auto& section) {
          return !section.relocs.empty() || (section.segment == "__DATA" && section.size() != 0);
        })) return std::nullopt;
    auto& in = session.interners();
    const auto& entity = sema.unit.entities.front();
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, pointee), element);
    const auto bound = ast::int_value(in, target, target.size_type, extent);
    const auto expected = ast::array_of(in, target, pointer, bound);
    const auto site = std::ranges::find_if(sema.declared, [&](const auto& entry) { return entry.first == entity.id; });
    if (entity.name != "zone_labels" || entity.lang != ast::LangLinkage::c ||
        entity.linkage != ast::Linkage::external || in.canonical(entity.type) != expected ||
        site == sema.declared.end() || session.byte_offset(tu, site->second) != text.find("zone_labels"))
      return std::nullopt;
    return Snapshot{in.entities.fp(entity.id), in.types.fp(expected), *object};
  };

  pl::Session warm;
  const auto first = inspect(warm, two, const_, const_volatile, 2);
  check(first.has_value(), "compatible extern pointer arrays publish one binding and no native storage or reference");
  for (const auto& [text, pointee, element, extent] : std::array{
           std::tuple{"extern const char * const volatile zone_labels[3];\n", const_, const_volatile, 3u},
           std::tuple{"extern const char * const zone_labels[2];\n", const_, const_, 2u},
           std::tuple{"extern char * const volatile zone_labels[2];\n", none, const_volatile, 2u},
           std::tuple{"extern volatile const char * const volatile zone_labels[2];\n",
                      const_volatile, const_volatile, 2u}}) {
    const auto edited = inspect(warm, text, pointee, element, extent);
    pl::Session cold;
    check(first && edited && edited->entity == first->entity && edited->type != first->type &&
          edited->object == first->object && edited == inspect(cold, text, pointee, element, extent),
          "extent and per-level qualifier edits update only the type and agree with a cold build");

    install(warm, two + text);
    const auto& front = warm.get<pl::TuFront>(tu);
    const auto first_column = std::string_view("extern ZoneCode * POINTER_CV ").size() + 1;
    const auto later_column = std::string_view(text).find("zone_labels") + 1;
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C object" &&
          front.messages.front().source && front.messages.front().source->first.line == 5 &&
          front.messages.front().source->first.column == later_column &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->first.line == 3 &&
          front.messages.front().notes.front().source->first.column == first_column &&
          !warm.get<pl::Tu>({tu}).object,
          "a conflict points to both written names despite the expanded pointer qualifiers");
  }
  check(first && inspect(warm, two, const_, const_volatile, 2) == first,
        "repair restores the original qualified array declaration and empty object");
}

// N3096 §§6.2.2, 6.7.6.1 and 6.9.2 (#4261). Changing only the
// pointee changes the semantic type even though the storage is identical.
void pointer_header_objects() {
  constexpr pl::TuId right{1};
  constexpr auto header = "/c23-pointer/state.h";
  const std::string local = "static Ptr slot;\nextern Ptr slot;\n";
  const auto initial = "typedef int *Ptr;\n" + local;
  const auto changed = "typedef void *Ptr;\n" + local;
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    for (const auto id : {tu, right})
      session.set_source(id, std::format("/c23-pointer/{}.c", id.n), "#include \"state.h\"\n",
                         std::format("{}.o", id.n), {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto identity = [](pl::Session& session, pl::TuId id, ast::Builtin base, bool internal) {
    auto& in = session.interners();
    const auto type = ast::pointer_to(in, ast::builtin(in, base));
    const auto& unit = session.get<pl::TuUnit>(id);
    const auto& object = session.get<pl::Tu>({id}).object;
    if (unit.front_failed || unit.entities.size() != 1 || !object) {
      check(false, "publish the header pointer and compile both translation units");
      return ast::EntityId::none;
    }
    const auto& slot = unit.entities.front();
    check(slot.name == "slot" && slot.type == type && slot.lang == ast::LangLinkage::c &&
          slot.linkage == (internal ? ast::Linkage::internal : ast::Linkage::external),
          "the pointer alias publishes its canonical type and inherited linkage");
    if (internal) {
      check(unit.variables.size() == 1 && unit.variables.front().entity == slot.id &&
            unit.variables.front().type == type && unit.variables.front().init == ast::ConstId::none &&
            object->symbols.size() == 1 && object->symbols.front().bind == ycxx::obj::binding::local &&
            object->symbols.front().object_size == 8, "one tentative pointer occupies a local LP64 slot");
    } else {
      check(unit.variables.empty() && object->symbols.empty(), "extern alone drops both definitions");
    }
    return slot.id;
  };
  pl::Session warm;
  setup(warm);
  edit(warm, initial);
  const auto left_id = identity(warm, tu, ast::Builtin::int_, true);
  const auto right_id = identity(warm, right, ast::Builtin::int_, true);
  check(left_id != right_id, "two header-local pointers have distinct identities");
  const auto before = warm.get<pl::Tu>({tu}).object;
  edit(warm, changed);
  pl::Session cold;
  setup(cold);
  edit(cold, changed);
  for (auto id : {tu, right}) {
    const auto expected = id == tu ? left_id : right_id;
    check(identity(warm, id, ast::Builtin::void_, true) == expected &&
          identity(cold, id, ast::Builtin::void_, true) != ast::EntityId::none &&
          warm.get<pl::Tu>({id}).object == cold.get<pl::Tu>({id}).object,
          "changing the pointee retains each identity and matches cold object emission");
  }
  edit(warm, "typedef void *Ptr;\nextern Ptr slot;\n");
  const auto shared = identity(warm, tu, ast::Builtin::void_, false);
  check(shared != left_id && shared != right_id && shared == identity(warm, right, ast::Builtin::void_, false),
        "extern declarations share a single external pointer identity");
  edit(warm, initial + "extern const int *slot;\n");
  for (auto id : {tu, right}) {
    const auto& front = warm.get<pl::TuFront>(id);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with("state.h:4:19") &&
          front.messages.front().text == "incompatible declarations of C object" &&
          !warm.get<pl::Tu>({id}).object, "a changed pointee qualifier conflicts at the later pointer name");
  }
  edit(warm, initial);
  check(identity(warm, tu, ast::Builtin::int_, true) == left_id &&
        identity(warm, right, ast::Builtin::int_, true) == right_id && before && warm.get<pl::Tu>({tu}).object == before,
        "repair restores the local pointer identities and original storage");

  // N3096 §§6.2.2p4, 6.2.7 (#4278). A block declaration using the
  // expanded pointer type must designate the same file object as the alias.
  const auto read = [&](std::string_view declaration) {
    edit(warm, initial + std::format("Ptr read_slot(void) {{ {} return slot; }}\n", declaration));
    return warm.get<pl::Tu>({tu}).object;
  };
  const auto direct = read("");
  check(direct && read("extern int *slot;") == direct,
        "redeclaring a pointer through its underlying type preserves the direct load and storage");
  check(!read("extern const int *slot;") && warm.get<pl::TuFront>(tu).has_errors(),
        "changing the pointee qualifier is incompatible with the visible file pointer");
  check(direct && read("extern Ptr slot;") == direct, "repair through the alias restores the same pointer load");
}

// N3096 §§6.2.2, 6.2.4 and 6.9.2. Both C inputs get the same
// declaration tokens. A later extern still refers to the local storage.
void internal_header_objects() {
  namespace ir = ycxx::ir;
  namespace obj = ycxx::obj;
  constexpr pl::TuId right{1}, peer{2};
  constexpr auto header = "/c23-static/state.h";
  const std::string initial = "static int counter;\nextern int counter = 7;\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    for (const auto& [id, name] : std::array{std::pair{tu, "left"}, std::pair{right, "right"}}) {
      // N3096 §6.2.2p4 (#4278). Only the left unit repeats the declaration
      // in block scope. Both must follow the linkage determined in state.h.
      const auto redeclare = id == tu ? "extern int counter; extern int counter; " : "";
      const auto text = std::format("#include \"state.h\"\n"
                                    "int touch(int *); int {0}(void) {{ {1}return touch(&counter); }}\n"
                                    "extern int counter; int read_{0}(void) {{ {{ {1}(void)counter; }} return counter; }}\n",
                                    name, redeclare);
      session.set_source(id, std::format("/c23-static/{}.c", name), text, std::format("{}.o", name), {}, config);
    }
    config.standard = ycxx::lex::SourceStandard::cxx26;
    session.set_source(peer, "/c23-static/peer.cpp",
        "static int counter = 19;\n"
        "extern \"C\" { int left(); int right(); int read_left(); int read_right(); "
        "int touch(int *p) { return ++*p; } }\n"
        "int main() { return left() != 8 || read_right() != 7 || right() != 8 || "
        "read_left() != 8 || counter != 19; }\n", "peer.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto identity = [&](pl::Session& session, pl::TuId id, bool local) {
    const auto& unit = session.get<pl::TuUnit>(id);
    const auto object = std::ranges::find_if(unit.entities, [](const auto& e) { return e.name == "counter"; });
    if (unit.front_failed || object == unit.entities.end() || unit.functions.size() != 2) {
      check(false, "both functions resolve the header object");
      return ast::EntityId::none;
    }
    check(object->linkage == (local ? ast::Linkage::internal : ast::Linkage::external) &&
          (local ? unit.variables.size() == 1 && unit.variables.front().entity == object->id : unit.variables.empty()),
          "only the internal header supplies storage");
    for (const auto& fn : unit.functions) {
      const auto& lowered = session.get<pl::FunctionIr>({id, fn.entity});
      check(lowered.body && ir::verify(*lowered.body), "verify the address use and the later read");
      if (!lowered.body) continue;
      const auto& graph = *lowered.body;
      check(std::ranges::none_of(graph.nodes, [](const auto& node) { return node.op == ir::Op::alloc; }),
            "the block declarations allocate no automatic storage");
      const auto global = std::ranges::find(graph.nodes, ir::Op::global, &ir::Node::op);
      check(global != graph.nodes.end(), "the reference names a file-scope object");
      if (global == graph.nodes.end()) continue;
      const auto words = graph.imms_of(ir::NodeId(global - graph.nodes.begin()));
      check(words.size() == 1 && words.front() == std::to_underlying(object->id),
            "the address passed for mutation and the later load name the same object");
    }
    return object->id;
  };
  pl::Session warm;
  setup(warm);
  edit(warm, initial);
  const auto a = identity(warm, tu, true);
  const auto b = identity(warm, right, true);
  check(a != b, "including a static definition in two C translation units yields distinct entities");
  const auto left_object = warm.get<pl::Tu>({tu}).object;
  const auto right_object = warm.get<pl::Tu>({right}).object;
  const auto cpp = warm.get<pl::Tu>({peer}).object;
  if (!left_object || !right_object || !cpp) {
    check(false, "compile both C units and their C++ consumer");
    return;
  }
  for (const auto* native : {&*left_object, &*right_object}) {
    const auto symbol = std::ranges::find_if(native->symbols, [](const auto& s) { return s.name_view() == "counter"; });
    check(symbol != native->symbols.end() && symbol->bind == obj::binding::local && symbol->section &&
          native->sections[*symbol->section].bytes == std::vector<std::uint8_t>{7, 0, 0, 0},
          "the inherited extern initializer defines local data in each object");
  }
  // [basic.link] gives the C++ namespace-scope static its own internal linkage.
  const auto& peer_unit = warm.get<pl::TuUnit>(peer);
  check(std::ranges::any_of(peer_unit.entities, [&](const auto& e) {
    return e.name == "counter" && e.linkage == ast::Linkage::internal && e.id != a && e.id != b;
  }), "the C++ consumer keeps a third object");
  const std::array objects{*left_object, *right_object, *cpp};
  check(pl::link_executable(objects, "internal-objects").has_value(),
        "both C definitions coexist with the same-named C++ static");
  edit(warm, "extern int counter;\n");
  const auto external = identity(warm, tu, false);
  check(external != a && external != b && external == identity(warm, right, false),
        "changing only the header to extern joins the bindings across translation units");
  for (auto id : {tu, right}) {
    const auto& native = warm.get<pl::Tu>({id}).object;
    check(native && std::ranges::any_of(native->symbols, [](const auto& s) {
      return s.name_view() == "counter" && !s.defined() && s.bind == obj::binding::global;
    }), "removing static storage leaves an external reference");
  }
  edit(warm, initial + "int counter;\n");
  for (auto id : {tu, right}) {
    const auto& front = warm.get<pl::TuFront>(id);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "mixed internal and external linkage for a C object is unsupported" &&
          front.messages.front().where.ends_with("state.h:3:5") &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->first.line == 1 &&
          front.messages.front().notes.front().source->first.column == 12 && !warm.get<pl::Tu>({id}).object,
          "a plain declaration after inherited internal linkage points back to the first static");
  }
  edit(warm, initial);
  pl::Session cold;
  setup(cold);
  edit(cold, initial);
  check(identity(warm, tu, true) == a && identity(warm, right, true) == b &&
        warm.get<pl::Tu>({tu}).object == left_object && warm.get<pl::Tu>({right}).object == right_object &&
        cold.get<pl::Tu>({tu}).object == left_object && cold.get<pl::Tu>({right}).object == right_object,
        "repair restores each original binding and reproduces cold output");
}

// N3096 §§6.2.7, 6.3.2.1 and 6.5.3.4. Retain the same external
// name and function bodies across edits that change only the header.
void resident_object_types() {
  namespace ir = ycxx::ir;
  using B = ast::Builtin;
  constexpr auto path = "/c23-object/width.h";
  constexpr auto body = "#include \"width.h\"\n"
                        "Count meter; unsigned long extent(void) { return sizeof meter; }\n"
                        "unsigned long long read_meter(void) { return meter; }\n";
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(path), std::move(text));
  };
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    session.set_source(tu, "/c23-object/source.c", body, "width.o", {}, config);
  };
  pl::Session warm;
  setup(warm);
  struct Case { std::string_view spelling; B kind; unsigned width; };
  for (const auto& [spelling, kind, bytes] : std::array{
           Case{"unsigned char", B::unsigned_char, 1}, Case{"long long", B::long_long, 8},
           Case{"unsigned short", B::unsigned_short, 2}, Case{"short", B::short_, 2},
           Case{"bool", B::bool_, 1}, Case{"unsigned char", B::unsigned_char, 1}}) {
    const auto header = std::format("typedef {} Count;\nextern Count meter;\n", spelling);
    edit(warm, header);
    auto& in = warm.interners();
    const auto type = ast::builtin(in, kind);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    check(!unit.front_failed && unit.variables.size() == 1 && unit.entities.size() == 3 &&
          unit.entities.front().type == type && unit.variables.front().type == type &&
          unit.variables.front().init == ast::ConstId::none && unit.functions.size() == 2, header);
    if (unit.functions.size() != 2) continue;
    const auto tree = unit.functions.front().body.tree;
    const auto statements = in.ast.children(in.ast.get<ast::Compound>(tree).stmts);
    const auto size = in.ast.get<ast::Return>(statements.front().id).value.id;
    const auto size_type = ast::builtin(in, ast::x86_64_linux.size_type);
    check(in.ast.is<ast::Literal>(size) &&
          in.ast.get<ast::Literal>(size).value == ast::int_value(in, ast::x86_64_linux, size_type, bytes), header);
    const auto& read = warm.get<pl::FunctionIr>({tu, unit.functions.back().entity});
    check(read.body && ir::verify(*read.body), header);
    if (read.body) {
      const auto& graph = *read.body;
      const auto load = std::ranges::find(graph.nodes, ir::Op::load, &ir::Node::op);
      check(load != graph.nodes.end() &&
            graph.value(graph.results_of(ir::NodeId(load - graph.nodes.begin())).back()).type == ir::Ty::of(type),
            header);
    }
    pl::Session cold;
    setup(cold);
    edit(cold, header);
    const auto native = warm.get<pl::Tu>({tu}).object;
    check(native && native == cold.get<pl::Tu>({tu}).object &&
          std::ranges::any_of(native->sections, [&](const auto& sec) {
            return sec.is_zerofill() && sec.size() == bytes;
          }), header);
    edit(warm, header + "extern int meter;\n");
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().text == "incompatible declarations of C object" &&
          front.messages.front().where.ends_with("width.h:3:12") &&
          front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
          front.messages.front().notes.front().source->first.line == 2 &&
          front.messages.front().notes.front().source->first.column == 14 &&
          !warm.get<pl::Tu>({tu}).object, header);
    edit(warm, header);
    check(native && warm.get<pl::Tu>({tu}).object == native, "repair restores the typed native object");
  }
}

// N3096 §§6.2.2, 6.2.4 and 6.7.10. Each declaration needs
// distinct storage, without a guard or a store on entry to its block.
void static_local_storage() {
  namespace obj = ycxx::obj;
  namespace ir = ycxx::ir;
  using S = obj::standard_section;
  const std::string text =
      "int bump(void) { static int count=3; { static int count; ++count; } return ++count; }\n"
      "const unsigned char *byte(void) { static const unsigned char count=258; return &count; }\n";
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    pl::Session session;
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = target;
    session.set_source(tu, "blocks.c", text, "blocks.o", {}, config);
    const auto& unit = session.get<pl::TuUnit>(tu);
    check(!unit.front_failed && unit.functions.size() == 2 && unit.variables.size() == 3, target->triple);
    if (unit.functions.size() != 2 || unit.variables.size() != 3) continue;
    std::set<ast::EntityId> ids;
    for (const auto& variable : unit.variables) {
      const auto e = std::ranges::find(unit.entities, variable.entity, &pl::Entity::id);
      check(ids.insert(variable.entity).second && !variable.dynamic && !variable.guarded && !variable.coalesced &&
            e != unit.entities.end() && e->linkage == ast::Linkage::none && e->lang == ast::LangLinkage::c &&
            e->local_function != ast::EntityId::none && !e->guard, "one unguarded variable per C static local");
    }
    for (const auto& fn : unit.functions) {
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      check(fn.guards.empty() && fn.guard_acquire == ast::EntityId::none && fn.guard_release == ast::EntityId::none &&
            lowered.body && ir::verify(*lowered.body), text);
      if (!lowered.body) continue;
      const auto& nodes = lowered.body->nodes;
      const auto count = [&](ir::Op op) { return std::ranges::count(nodes, op, &ir::Node::op); };
      const bool bump = fn.entity == unit.functions.front().entity;
      check(count(ir::Op::alloc) == 0 && count(ir::Op::call) == 0 &&
            count(ir::Op::load) == (bump ? 2 : 0) && count(ir::Op::store) == (bump ? 2 : 0),
            "only the two written increments read and store the C statics");
    }
    const auto& native = session.get<pl::Tu>({tu}).object;
    check(native && std::ranges::none_of(native->symbols, [](const auto& symbol) {
      return symbol.name_view().contains("cxa_guard") || symbol.name_view().contains("_ZGV");
    }), text);
    if (!native) continue;
    const auto storage = [&](std::string name, S kind, std::vector<std::uint8_t> bytes) {
      if (target == &ast::aarch64_darwin) name.insert(0, "_");
      const auto symbol = std::ranges::find_if(native->symbols, [&](const auto& s) { return s.name_view() == name; });
      check(symbol != native->symbols.end() && symbol->bind == obj::binding::local && symbol->section &&
            !symbol->weak && symbol->offset == 0, name);
      if (symbol == native->symbols.end() || !symbol->section) return;
      const auto& section = native->sections[*symbol->section];
      const auto expected = obj::section::standard(kind);
      check(section.segment == expected.segment && section.name == expected.name && section.size() == bytes.size() &&
            section.align_log2 == std::countr_zero(bytes.size()) &&
            (kind == S::bss ? section.is_zerofill() : section.bytes == bytes), name);
    };
    storage("bump.count", S::data, {3, 0, 0, 0});
    storage("bump.count.1", S::bss, {0, 0, 0, 0});
    storage("byte.count", S::rodata, {2});
  }
}

// #4954, #4956, #4960. N3096 §§6.2.2, 6.7.2.3, 6.7.10 and 6.9.2.
// The tag and object share a spelling but have separate source anchors.
void inline_record_object_edits(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  constexpr auto file = "/inline-record/use.c";
  constexpr auto header = "/inline-record/cell.h";
  const std::string include = "#include \"cell.h\"\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  const auto install = [&](pl::Session& s, const std::string& declaration, const std::string& root) {
    s.db().set<pp::FileContent>(pp::path_id(header), declaration);
    s.set_source(tu, file, root, "use.o", {}, config);
  };
  const auto verify = [&](const std::string& declaration, bool pointer, unsigned size, unsigned position) {
    const auto root = include + (pointer ? "extern struct Cell *Cell;\n" : "extern struct Cell Cell;\n");
    pl::Session cold;
    const auto inspect = [&](pl::Session& s) {
      install(s, declaration, root);
      const auto& unit = s.get<pl::TuUnit>(tu);
      const auto& object = s.get<pl::Tu>({tu}).object;
      if (unit.front_failed || unit.variables.size() != 1 || !object || object->symbols.size() != 1) return false;
      const auto& symbol = object->symbols.front();
      if (!symbol.defined() || !symbol.section || *symbol.section >= object->sections.size() ||
          symbol.name_view() != (target.object_format == ast::ObjectFormat::elf ? "Cell" : "_Cell") ||
          symbol.bind != (pointer ? obj::binding::global : obj::binding::local)) return false;
      const auto& section = object->sections[*symbol.section];
      if (section.size() != size || !section.relocs.empty() || symbol.offset != 0) return false;
      const auto tag = s.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find("Cell"))});
      if (!tag || tag->path != header || tag->offset != declaration.find("Cell")) return false;
      if (pointer) return section.is_zerofill();
      std::vector<std::uint8_t> bytes(size);
      bytes[position] = 7;
      return section.bytes == bytes;
    };
    check(inspect(warm) && inspect(cold) && warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          declaration);
  };
  const std::string original = "static struct Cell { int x; int y; } Cell = { .x = 7 };\n";
  verify(original, false, 8, 0);
  verify("\nstatic struct Cell { int y; int z; int x; } Cell = { .x = 7 };\n", false, 12, 8);
  const std::string bad = "static struct Cell { int y; } Cell = { .x = 7 };\n";
  install(warm, bad, include + "extern struct Cell Cell;\n");
  const auto& failed = warm.get<pl::TuFront>(tu);
  check(failed.has_errors() && !failed.messages.empty() && failed.messages.front().source &&
        failed.messages.front().source->file == header &&
        failed.messages.front().source->first.column == bad.find("x") + 1 &&
        !warm.get<pl::Tu>({tu}).object, "removing the designated member invalidates the header initializer");
  verify(original, false, 8, 0);
  verify("struct Cell { int x; } *Cell;\n", true, 8, 0);
  verify("\nstruct Cell { int x; int y; int z; } *Cell;\n", true, 8, 0);

  // #4958, #4960. N3096 §§6.2.1, 6.7.2.3 and 6.7.8. Keep the
  // use sites fixed while the first declaration moves in the header.
  const auto references = [&](const std::string& declaration, const std::string& body, std::string_view name) {
    const auto root = include + body;
    for (const auto& layout : {declaration, "\n  " + declaration, declaration}) {
      pl::Session cold;
      for (auto* s : {&warm, &cold}) {
        install(*s, layout, root);
        check(!s->get<pl::TuFront>(tu).has_errors(), root);
        for (const auto use : {root.find(name), root.rfind(name)}) {
          const auto site = s->get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(use + 1)});
          check(site && site->path == header && site->offset == layout.find(name),
                std::format("resolve {} at byte {} to its original declaration in {}", name, use, layout));
        }
      }
    }
  };
  references("typedef struct Cell { int n; } Handle;\n", "Handle *p;\nextern Handle *p;\n", "Handle");
  references("extern struct First first;\n", "struct First { int n; };\nstruct First { int n; };\n", "First");
}

// #4516. N3096 §§6.2.2, 6.2.7, 6.7.2.3 and 6.9.2.
void extern_record_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/extern/entry.h";
  const std::string prefix = "#include \"entry.h\"\n";
  const std::string first = "struct Entry;\nextern struct Entry active;\n";
  const auto complete = first + "struct Entry { int key; };\n";
  const auto wrong = "struct Other;\nextern struct Other active;\nstruct Entry { int key; };\n";
  const auto defined = prefix + "struct Entry active = { 7 };\nextern struct Entry active;\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& session, const std::string& contents, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), contents);
    session.set_source(tu, "/extern/entry.c", text, "entry.o", {}, config);
  };
  pl::Session warm;
  install(warm, first, prefix);
  const auto& opaque = warm.get<pl::TuSema>(tu);
  const auto entity = std::ranges::find(opaque.unit.entities, std::string_view("active"), &pl::Entity::name);
  if (opaque.has_errors() || entity == opaque.unit.entities.end()) {
    check(false, "an incomplete tag suffices for an external declaration");
    return;
  }
  const auto id = entity->id;
  const auto type = entity->type;
  const auto fingerprint = warm.interners().types.fp(type);
  const auto empty = warm.get<pl::Tu>({tu}).object;
  check(entity->lang == ast::LangLinkage::c && entity->linkage == ast::Linkage::external &&
        warm.interners().types.is<ast::TClass>(type) && opaque.unit.variables.empty() && empty &&
        empty->symbols.empty() &&
        std::ranges::all_of(empty->sections, [](const auto& section) { return section.relocs.empty(); }),
        "an extern structure declaration needs neither storage nor a reference");
  const auto inspect = [&](pl::Session& session) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& obj = session.get<pl::Tu>({tu}).object;
    return !unit.front_failed && unit.variables.size() == 1 && unit.variables.front().entity == id &&
           session.interners().types.fp(unit.variables.front().type) == fingerprint &&
           unit.variables.front().init != ast::ConstId::none &&
           obj && obj->symbols.size() == 1 && obj->symbols.front().defined() &&
           obj->symbols.front().name_view() == (target.object_format == ast::ObjectFormat::elf ? "active" : "_active");
  };
  install(warm, complete, defined);
  pl::Session cold;
  install(cold, complete, defined);
  check(inspect(warm) && inspect(cold) && warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
        "completion supplies exactly one definition of the original entity");
  install(warm, wrong, defined);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().offset == defined.find("active") &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->file == header &&
        bad.messages.front().notes.front().source->first.line == 2 &&
        bad.messages.front().notes.front().source->first.column == 21 && !warm.get<pl::Tu>({tu}).object,
        "a nominal mismatch cites the earlier header object and withdraws storage");
  install(warm, complete, defined);
  check(inspect(warm) && warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
        "repair restores the same native object");
  install(warm, first, prefix);
  check(warm.get<pl::TuUnit>(tu).variables.empty() && warm.get<pl::Tu>({tu}).object == empty,
        "removing completion and definition restores the declaration-only image");
}

// #4976–#4978. N3096 §§6.4.4.2, 6.5.2.1, 6.5.9, 6.5.16.1 and 6.7.2.1/20.
void double_member_elements(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  const std::string fixed = "struct Sample { int n; double d[2]; };\n";
  const std::string flexible = "struct Sample { int n; double d[]; };\n";
  const std::string body =
      "int put(struct Sample *p, int i) { p->d[i++] = 4.2; return i; }\n"
      "int convert(struct Sample *p, int i) { p->d[i] = 42; return i; }\n"
      "int differs(const struct Sample *p, int i) { return p->d[i] != 8.; }\n"
      "int address(const struct Sample *p, int i) { const double *view = &(p->d[i++]); return i; }\n"
      "int indirect(struct Sample *p, int i) { double *dp = &p->d[i++]; *dp = 42; return i; }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& s, bool tail) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 5 ||
        s.get<Probe>(tu) != Probe::Value{{tail ? 8u : 24u, 8, 0, 8}}) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto real = ast::builtin(in, ast::Builtin::double_);
    const auto literal = [&](ast::NodeId id, std::uint64_t bits) {
      if (!tree.is<ast::Literal>(id)) return false;
      const auto value = tree.get<ast::Literal>(id);
      return value.info.type == real && value.value == ast::float_value(in, target, real, ast::Bits128{bits, 0});
    };
    for (unsigned i = 0; i < unit.functions.size(); ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.empty()) return false;
      const bool takes_address = i >= 3, indirect = i == 4;
      if (takes_address) {
        const auto slots = in.seqs.elements(fn.body.locals);
        const auto element = indirect ? real : ast::with_cv(real, ast::Cv::const_);
        if (slots.size() != 3 || slots.back().type != ast::pointer_to(in, element) ||
            !tree.is<ast::LocalVar>(slots.back().decl) ||
            tree.get<ast::LocalVar>(slots.back().decl).init.id == ast::NodeId::none) return false;
      }
      if (i == 2) {
        if (!tree.is<ast::Return>(stmts.front().id)) return false;
        const auto result = tree.get<ast::Return>(stmts.front().id).value.id;
        if (!tree.is<ast::ImplicitConversion>(result)) return false;
        const auto truth = tree.get<ast::ImplicitConversion>(result);
        if (truth.conversion != ast::ConversionKind::integral || !tree.is<ast::Binary>(truth.operand.id)) return false;
        const auto cmp = tree.get<ast::Binary>(truth.operand.id);
        if (cmp.op != ast::BinaryOp::ne || !literal(cmp.rhs.id, 0x4020000000000000ULL) ||
            !tree.is<ast::ImplicitConversion>(cmp.lhs.id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(cmp.lhs.id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != real) return false;
      } else if (!takes_address || indirect) {
        const unsigned index = indirect ? 1 : 0;
        if (stmts.size() <= index || !tree.is<ast::ExprStmt>(stmts[index].id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts[index].id).expr.id;
        if (!tree.is<ast::ImplicitConversion>(expr)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr);
        if (!tree.is<ast::ScalarAssign>(discard.operand.id)) return false;
        const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (store.op != ast::AssignOp::assign || store.info.type != real) return false;
        if (i == 0) {
          if (!literal(store.rhs.id, 0x4010cccccccccccdULL)) return false;
        } else {
          if (!tree.is<ast::ImplicitConversion>(store.rhs.id)) return false;
          const auto cast = tree.get<ast::ImplicitConversion>(store.rhs.id);
          if (cast.conversion != ast::ConversionKind::floating_integral || cast.info.type != real ||
              !tree.is<ast::Literal>(cast.operand.id) || tree.get<ast::Literal>(cast.operand.id).value !=
                  ast::int_value(in, target, ast::Builtin::int_, 42)) return false;
        }
      }
      const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& g = *lowered.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(g.nodes, op, &ir::Node::op); };
      const bool increments = i == 0 || takes_address;
      if (count(ir::Op::add) != increments || count(ir::Op::ptr_add) != 1 || count(ir::Op::fcmp) != (i == 2))
        return false;
      unsigned accesses = 0, updates = 0, indirect_stores = 0;
      std::optional<ir::ValueId> saved, reloaded;
      for (auto node : g.nodes_of(ir::BlockId{0})) {
        const auto op = g.node(node).op;
        if (op != ir::Op::store && op != ir::Op::load) continue;
        const auto args = g.operands_of(node);
        if (op == ir::Op::store) {
          const auto value = g.value(args.back());
          if (!value.param && g.node(ir::NodeId(value.def)).op == ir::Op::add) ++updates;
          if (!value.param && g.node(ir::NodeId(value.def)).op == ir::Op::ptr_add) saved = args[1];
          if (takes_address && value.type == ir::Ty::of(real)) {
            if (args[1] != reloaded) return false;
            ++indirect_stores;
          }
        } else if (takes_address) {
          const auto result = g.results_of(node).back();
          if (g.value(result).type == ir::Ty::of(real)) return false;
          if (args[1] == saved) reloaded = result;
        }
        const auto address = g.value(args[1]);
        if (address.param || g.node(ir::NodeId(address.def)).op != ir::Op::ptr_add) continue;
        if (op != (i == 2 ? ir::Op::load : ir::Op::store) ||
            g.imms_of(ir::NodeId(address.def)).front() != std::to_underlying(real) ||
            g.value(i == 2 ? g.results_of(node).back() : args.back()).type != ir::Ty::of(real)) return false;
        ++accesses;
      }
      if (accesses != !takes_address || saved.has_value() != takes_address ||
          updates != increments || indirect_stores != indirect) return false;
    }
    return true;
  };
  pl::Session warm;
  for (const auto* declaration : {&fixed, &flexible, &fixed}) {
    pl::Session cold;
    for (auto* s : {&warm, &cold}) {
      s->set_source(tu, "sample.c", *declaration + body, "sample.o", {}, config);
      check(s->get<pl::Tu>({tu}).object && inspect(*s, declaration == &flexible), *declaration);
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "changing the array bound preserves double element operations across sessions");
  }
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "sample.cpp", fixed + body, "sample.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts fixed-array addresses, stores and comparison");
}

// #4972–#4975. N3096 §§6.2.1, 6.5.3.4, 6.5.16.1 and 6.7.2.1/23.
void record_pointer_allocation(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string declarations =
      "extern int *p; void *reserve(unsigned long); void release(void *);\n";
  const std::string record = "struct Packet { long key; int count; };\n";
  const std::string local =
      "int measure(void) { struct Packet *p = reserve(sizeof(*p) + sizeof(double)); return 0; }\n";
  const std::string globals =
      "struct Packet *active; extern struct Packet *other;\n"
      "void acquire(void) { active = reserve(sizeof(struct Packet) + 64); }\n"
      "void transfer(void) { *active = *other; }\n"
      "void drop(void) { release(active); }\n";
  const auto text = declarations + record + local + globals;
  pl::Session s;
  const auto install = [&](const std::string& code) {
    s.set_source(tu, "allocate.c", code, "allocate.o", {}, config);
  };
  install(text);
  const auto inspect = [&] {
    const auto& unit = s.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 4 || unit.variables.size() != 1) return false;
    const auto active = std::ranges::find(unit.entities, std::string_view("active"), &pl::Entity::name);
    const auto other = std::ranges::find(unit.entities, std::string_view("other"), &pl::Entity::name);
    if (active == unit.entities.end() || other == unit.entities.end() || active->id != unit.variables.front().entity ||
        active->id == other->id || active->type != other->type) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 1 || slots.front().type != active->type || !tree.is<ast::LocalVar>(slots.front().decl))
      return false;
    auto init = tree.get<ast::LocalVar>(slots.front().decl).init.id;
    if (tree.is<ast::ImplicitConversion>(init)) init = tree.get<ast::ImplicitConversion>(init).operand.id;
    if (!tree.is<ast::Call>(init)) return false;
    const auto args = tree.children(tree.get<ast::Call>(init).args);
    if (args.size() != 1 || !tree.is<ast::Binary>(args.front().id)) return false;
    const auto sum = tree.get<ast::Binary>(args.front().id);
    const auto size = ast::builtin(in, target.size_type);
    const auto literal = [&](ast::NodeId id, unsigned bytes) {
      return tree.is<ast::Literal>(id) && tree.get<ast::Literal>(id).info.type == size &&
             tree.get<ast::Literal>(id).value == ast::int_value(in, target, size, bytes);
    };
    if (sum.op != ast::BinaryOp::add || sum.info.type != size || !literal(sum.lhs.id, 16) ||
        !literal(sum.rhs.id, 8)) return false;
    for (unsigned i = 0; i < unit.functions.size(); ++i) {
      const auto& lowered = s.get<pl::FunctionIr>({tu, unit.functions[i].entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& g = *lowered.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(g.nodes, op, &ir::Node::op); };
      const auto node = [&](ir::Op op) {
        return ir::NodeId(std::ranges::find(g.nodes, op, &ir::Node::op) - g.nodes.begin());
      };
      if (count(ir::Op::call) != (i != 2) || count(ir::Op::load) != (i == 2 ? 2 : i == 3 ? 1 : 0)) return false;
      const auto global = [&](ir::ValueId address, ast::EntityId expected) {
        if (g.value(address).param) return false;
        const auto base = ir::NodeId(g.value(address).def);
        return g.node(base).op == ir::Op::global && g.imms_of(base).front() == std::to_underlying(expected);
      };
      if (i == 0 && count(ir::Op::global)) return false;
      if (i == 1 && (count(ir::Op::store) != 1 || !global(g.operands_of(node(ir::Op::store))[1], active->id)))
        return false;
      if (i == 3 && !global(g.operands_of(node(ir::Op::load))[1], active->id)) return false;
      if (i == 2) {
        if (count(ir::Op::copy) != 1) return false;
        const auto inputs = g.operands_of(node(ir::Op::copy));
        for (unsigned j : {1u, 2u}) {
          if (g.value(inputs[j]).param) return false;
          const auto load = ir::NodeId(g.value(inputs[j]).def);
          if (g.node(load).op != ir::Op::load ||
              !global(g.operands_of(load)[1], j == 1 ? active->id : other->id)) return false;
        }
      }
    }
    return true;
  };
  const auto object = s.get<pl::Tu>({tu}).object;
  check(object && inspect(), "measure the new pointee without a load and copy from other into active");
  install(declarations + "struct Packet;\n" + local);
  check(s.get<pl::TuFront>(tu).has_errors() && !s.get<pl::Tu>({tu}).object,
        "the shadowed int pointer cannot supply a size for an incomplete Packet");
  install(text);
  check(object && s.get<pl::Tu>({tu}).object == object, "restoring the record restores the allocation and copy");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "allocate.cpp", record + "extern int *p; Packet *reserve(unsigned long); void release(void *);\n" +
                 local + globals, "allocate.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "a typed C++ allocator supports the same sizeof, copy and release");
}

// #4690. N3096 §§6.2.1, 6.3.2.1, 6.5.2.3 and 6.5.9.
// A file-scope dot receiver supplies the address of the selected field.
void published_record_reads(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/published/read.c";
  constexpr auto header = "/published/table.h";
  const std::string initial = "struct Table { int marker; unsigned count; int *fallback; struct Table *next; };\n";
  const std::string moved = "struct Table { struct Table *next; int *fallback; unsigned count; int marker; };\n";
  const auto missing = std::string(moved).replace(moved.find("count"), 5, "size");
  const std::string include = "#include \"table.h\"\n";
  const auto prefix = include + "static struct Table published = {};\n";
  const auto root = prefix +
      "int read_marker(void) { return published.marker; }\n"
      "int any(void) { return published.count != 0U; }\n"
      "int absent(void) { return published.fallback == 0; }\n"
      "int linked(void) { return published.next != 0; }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto install = [&](pl::Session& s, const std::string& text, const std::string& layout) {
    s.set_source(tu, file, text, "read.o", {}, config);
    s.db().set<pp::FileContent>(pp::path_id(header), layout);
  };
  const auto inspect = [&](pl::Session& s, const std::string& layout) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto global = std::ranges::find(unit.entities, std::string_view("published"), &pl::Entity::name);
    if (unit.front_failed || global == unit.entities.end() || unit.functions.size() != 4) return false;
    auto& in = s.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const std::array types{integer, ast::builtin(in, ast::Builtin::unsigned_int), ast::pointer_to(in, integer),
                           ast::pointer_to(in, in.canonical(global->type))};
    constexpr std::array names{"marker", "count", "fallback", "next"};
    for (unsigned i = 0; i < names.size(); ++i) {
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
      const auto result = tree.get<ast::Return>(stmts.front().id).value;
      if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
      auto read = tree.get<ast::ImplicitConversion>(result.id);
      if (i) {
        if (read.conversion != ast::ConversionKind::integral || read.info.type != integer ||
            !tree.is<ast::Binary>(read.operand.id)) return false;
        const auto cmp = tree.get<ast::Binary>(read.operand.id);
        if (cmp.op != (i == 2 ? ast::BinaryOp::eq : ast::BinaryOp::ne) ||
            !tree.is<ast::ImplicitConversion>(cmp.lhs.id)) return false;
        if (i >= 2) {
          if (!tree.is<ast::ImplicitConversion>(cmp.rhs.id)) return false;
          const auto null = tree.get<ast::ImplicitConversion>(cmp.rhs.id);
          if (null.conversion != ast::ConversionKind::null_pointer || null.info.type != types[i]) return false;
        }
        read = tree.get<ast::ImplicitConversion>(cmp.lhs.id);
      }
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != types[i] ||
          !tree.is<ast::Member>(read.operand.id)) return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      const auto ordinal = layout == moved ? 3u - i : i;
      if (member.arrow || member.field != ordinal || member.member == ast::EntityId::none ||
          member.info.category != ast::ValueCategory::lvalue || !tree.is<ast::DeclRef>(member.object.id) ||
          tree.get<ast::DeclRef>(member.object.id).entity != global->id) return false;
      const auto at = fn.body_offset + stmts.front().at + result.at;
      const auto use = root.find(std::format("published.{}", names[i]));
      const auto field = static_cast<ast::u32>(use + std::string_view("published.").size());
      const auto site = s.get<pl::DefinitionAt>({tu, pp::path_id(file), field});
      if (s.byte_offset(tu, {fn.item, at}) != use || s.byte_offset(tu, {fn.item, at + 2}) != field ||
          !site || site->path != header || site->offset != layout.find(names[i])) return false;

      const auto& lowered = s.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& body = *lowered.body;
      const auto count = [&](ir::Op op) { return std::ranges::count(body.nodes, op, &ir::Node::op); };
      if (count(ir::Op::global) != 1 || count(ir::Op::ptr_member) != 1 || count(ir::Op::load) != 1 ||
          count(ir::Op::copy) || count(ir::Op::store) || count(ir::Op::ptr_cmp) != (i >= 2)) return false;
      const auto node = [&](ir::Op op) {
        return ir::NodeId(std::ranges::find(body.nodes, op, &ir::Node::op) - body.nodes.begin());
      };
      const auto base = node(ir::Op::global);
      const auto address = node(ir::Op::ptr_member);
      const auto load = node(ir::Op::load);
      const auto path = body.imms_of(address);
      if (body.imms_of(base).size() != 1 || body.imms_of(base).front() != std::to_underlying(global->id) ||
          path.size() != 3 || path[2] != ir::encode({ir::Step::field, ordinal}) ||
          body.operands_of(address).front() != body.results_of(base).front() ||
          body.operands_of(load).back() != body.results_of(address).front() ||
          body.value(body.results_of(load).back()).type != ir::Ty::of(types[i])) return false;
    }
    return true;
  };
  pl::Session warm;
  for (const auto* layout : {&initial, &moved, &missing, &moved, &initial}) {
    pl::Session cold;
    for (auto* s : {&warm, &cold}) {
      install(*s, root, *layout);
      const auto& front = s->get<pl::TuFront>(tu);
      const auto& native = s->get<pl::Tu>({tu});
      if (layout == &missing)
        check(front.has_errors() && !native.object && !front.messages.empty() &&
              front.messages.front().offset == root.find("count"), "locate the removed field at its use");
      else
        check(!front.has_errors() && native.object && inspect(*s, *layout),
              "direct reads and comparisons load one field from the visible global at its current ordinal");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "field movement, removal and repair agree cold and resident");
  }
  const auto reject = [&](const std::string& text, std::string_view site) {
    install(warm, text, initial);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !warm.get<pl::Tu>({tu}).object && !front.messages.empty() &&
          front.messages.front().offset == text.rfind(site), text);
  };
  reject(prefix + "int f(int published) { return published.marker; }", "published.");
  reject(include + "int f(void) { return published.marker; } struct Table published = {};", "published.");
  // #4970. N3096 §§6.5.2.3 and 6.5.16.1. The store must follow
  // marker when a header edit moves it away from the start of Table.
  const auto write = "int f(void) { published.marker = 3; return 0; }";
  const auto stores_marker = [&](const std::string& layout, unsigned ordinal) {
    install(warm, prefix + write, layout);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    const auto global = std::ranges::find(unit.entities, std::string_view("published"), &pl::Entity::name);
    if (unit.front_failed || unit.functions.size() != 1 || global == unit.entities.end() ||
        !warm.get<pl::Tu>({tu}).object) return false;
    const auto& lowered = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& g = *lowered.body;
    for (auto op : {ir::Op::global, ir::Op::ptr_member, ir::Op::store})
      if (std::ranges::count(g.nodes, op, &ir::Node::op) != 1) return false;
    const auto node = [&](ir::Op op) {
      return ir::NodeId(std::ranges::find(g.nodes, op, &ir::Node::op) - g.nodes.begin());
    };
    const auto base = node(ir::Op::global);
    const auto address = node(ir::Op::ptr_member);
    const auto store = g.operands_of(node(ir::Op::store));
    const auto value = g.value(store.back());
    const auto three = ast::int_value(warm.interners(), target, ast::Builtin::int_, 3);
    return g.imms_of(base).front() == std::to_underlying(global->id) &&
           g.operands_of(address).front() == g.results_of(base).front() &&
           g.imms_of(address).back() == ir::encode({ir::Step::field, ordinal}) &&
           store[1] == g.results_of(address).front() && !value.param &&
           g.node(ir::NodeId(value.def)).op == ir::Op::const_ &&
           g.imms_of(ir::NodeId(value.def)).front() == std::to_underlying(three);
  };
  check(stores_marker(initial, 0) && stores_marker(moved, 3), "store 3 through the current published.marker address");
  reject(include + "static const struct Table published = {}; " + write, "marker");
  const auto unstable = std::string(initial).insert(initial.find("fallback"), "volatile ");
  const auto pointer_read = include + "extern struct Table published; int f(void) { return published.fallback == 0; }";
  install(warm, pointer_read, unstable);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == pointer_read.find("fallback") &&
        !warm.get<pl::Tu>({tu}).object, "an ordinary comparison cannot silently load a volatile pointer field");
  install(warm, pointer_read, initial);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "removing volatile restores a read from the earlier extern");
  const auto frozen = include + "static const struct Table published = {}; int f(void) { return published.marker; }";
  install(warm, frozen, initial);
  const auto qualified = [&] {
    const auto& unit = warm.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = warm.interners();
    const auto& tree = in.ast;
    const auto body = unit.functions.front().body.tree;
    if (!tree.is<ast::Compound>(body)) return false;
    const auto stmts = tree.children(tree.get<ast::Compound>(body).stmts);
    if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
    const auto result = tree.get<ast::Return>(stmts.front().id).value;
    if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
    const auto read = tree.get<ast::ImplicitConversion>(result.id);
    return read.conversion == ast::ConversionKind::lvalue_to_rvalue &&
           read.info.type == ast::builtin(in, ast::Builtin::int_) && tree.is<ast::Member>(read.operand.id) &&
           ast::cv_of(tree.get<ast::Member>(read.operand.id).info.type) == ast::Cv::const_;
  };
  check(warm.get<pl::Tu>({tu}).object && qualified(), "lvalue conversion removes the inherited const from the value");
  install(warm, prefix + "int f(void) { struct Table published = {}; return published.marker; }", initial);
  const auto& shadow = warm.get<pl::TuUnit>(tu);
  if (shadow.functions.size() == 1) {
    const auto& lowered = warm.get<pl::FunctionIr>({tu, shadow.functions.front().entity});
    check(lowered.body && ir::verify(*lowered.body) &&
          !std::ranges::contains(lowered.body->nodes, ir::Op::global, &ir::Node::op),
          "the initialized local hides the file-scope record");
  } else check(false, "the local record may shadow a file-scope record");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "/published/read.cpp", root, "read.o", {}, config);
  cpp.db().set<pp::FileContent>(pp::path_id(header), moved);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts the same integer and pointer field reads");
}

// #4824. N3096 §§6.3.1.3, 6.7.10. The semantic value and the
// physical image must both reflect the final field width.
void static_bit_field_edits(const ast::Target& target, ast::Compatibility mode) {
  pl::Session warm;
  const auto root = "#include \"bits.h\"\nstruct Bits global = { .hi = 1, .lo = 13, .hi = 29 };\n";
  const auto path = pp::path_id("/c23-named-int-bit-fields/bits.h");
  const auto inspect = [&](pl::Session& session, bool moved) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.variables.size() != 1 || !object || object->symbols.size() != 1) return false;
    auto& in = session.interners();
    const auto init = unit.variables.front().init;
    if (init == ast::ConstId::none || !in.values.is<ast::VAggregate>(init)) return false;
    const auto elems = in.values.get<ast::VAggregate>(init).elems;
    if (in.seqs.size(elems) != 2 ||
        in.seqs.at(elems, 0) != ast::int_value(in, target, ast::Builtin::unsigned_int, moved ? 13 : 5) ||
        in.seqs.at(elems, 1) != ast::int_value(in, target, ast::Builtin::int_, -3)) return false;
    const auto& symbol = object->symbols.front();
    if (!symbol.section || *symbol.section >= object->sections.size()) return false;
    const auto& bytes = object->sections[*symbol.section].bytes;
    // Only the low byte is occupied by named fields in both layouts.
    return symbol.offset < bytes.size() && bytes[symbol.offset] == (moved ? 0xdd : 0xed);
  };
  bit_field_source(warm, root, target, mode);
  for (bool moved : {false, true, false}) {
    pl::Session cold;
    bit_field_source(cold, root, target, mode);
    const std::string text = moved ? "struct Bits { unsigned lo:4; signed int hi:4; };\n"
                                   : "struct Bits { unsigned lo:3; signed int hi:5; };\n";
    for (auto* s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(path, text);
      check(inspect(*s, moved), "store the converted adjacent fields without clobbering the preceding bits");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object, "cold and resident bit images agree");
  }
}

// #4825. N3096 §6.7.2.1. Unnamed fields occupy layout space only.
void bit_field_list_edits(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::RecordBitFieldProbe;
  pl::Session warm;
  const auto root = "#include \"bits.h\"\n";
  const auto path = pp::path_id("/c23-named-int-bit-fields/bits.h");
  bit_field_source(warm, root, target, mode);
  for (bool moved : {false, true, false}) {
    pl::Session cold;
    bit_field_source(cold, root, target, mode);
    const std::string text = moved ? "struct Bits { unsigned lo:3, :0, hi:5, end; };\n"
                                   : "struct Bits { unsigned lo:3, :2, hi:5, end; };\n";
    const auto expected = moved ? RecordBitFieldProbe::Value{{0, 0, 3}, {4, 0, 5}, {8, 0, 0}}
                                : RecordBitFieldProbe::Value{{0, 0, 3}, {0, 5, 5}, {4, 0, 0}};
    for (auto* s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(path, text);
      check(s->get<RecordBitFieldProbe>(tu) == expected, "a separator moves later fields without consuming a name");
    }
  }
}

void record_value_edits(const ast::Target& target, ast::Compatibility mode, bool nested) {
  pl::Session warm;
  const auto root = nested
      ? "#include \"bits.h\"\nstruct Envelope echo(struct Envelope v) { return v; }\n"
      : "#include \"bits.h\"\nunion Bits echo(union Bits v) { return v; }\n"
        "int read_code(union Bits v) { return v.code; }\n";
  const auto path = pp::path_id("/c23-named-int-bit-fields/bits.h");
  bit_field_source(warm, root, target, mode);
  const auto edit = [&](std::string text, bool valid) {
    pl::Session cold;
    bit_field_source(cold, root, target, mode);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(path, text);
      check(session->get<pl::TuSema>(tu).has_errors() == !valid &&
            session->get<pl::Tu>({tu}).object.has_value() == valid,
            "a by-value record needs a supported layout at the function body");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "cold and resident record transport agree");
    return object;
  };
  if (nested) {
    // N3096 §§6.5.2.2, 6.7.2.1. Changing an arm crosses the ABI's
    // register limit without changing the enclosing nominal types.
    const auto layout = [](int lanes) {
      return std::format("struct Row {{ int lane[{}]; }}; union Data {{ int n; struct Row row; }};"
                         " struct Envelope {{ union Data data; }};\n", lanes);
    };
    const auto before = edit(layout(2), true);
    check(edit(layout(6), true) != before, "a 24-byte nested result needs indirect transport");
    edit(layout(9), false);
    check(edit(layout(2), true) == before, "restoring the small arm restores register transport");
    // #4860. Only the pointer contributes storage. Completing its
    // referent must not be needed to classify this parameter.
    const auto pointer = "struct Context; struct Envelope { struct Context *owner; unsigned int id; };\n";
    const auto small = edit(pointer, true);
    const auto callback = "struct Context; struct Envelope { struct Context *owner; unsigned int id;"
                          " int (*apply)(int); };\n";
    check(edit(callback, true) != small, "adding a callback moves the return into memory");
    edit("struct Envelope { int *slot; volatile unsigned int id; };\n", false);
    check(edit(pointer, true) == small, "repair restores pointer transport");
    // #4861. The embedded array retains its bound across a call.
    const auto table = [](int count) {
      return std::format("struct Item {{ int x; int y; }}; struct Envelope {{ struct Item data[{}]; }};\n", count);
    };
    const auto pair = edit(table(2), true);
    check(edit(table(3), true) != pair, "a third element moves the return into memory");
    edit(table(5), false);
    check(edit(table(2), true) == pair, "repair restores the two-element array layout");
    return;
  }
  // N3096 §§6.5.2.2–3, 6.7.2.1, 6.9.1. The union tag survives a
  // width edit. Its member extraction changes even at unchanged size.
  const auto first = "union Bits { int x; unsigned int code:5; };\n";
  const auto before = edit(first, true);
  check(edit("union Bits { int x; unsigned int code:13; };\n", true) != before,
        "changed width invalidates the by-value member read");
  edit("union Bits;\n", false);
  check(edit(first, true) == before, "restoring the union definition restores the original code");
}

// #4826. N3096 §§6.3.1.2, 6.7.2.1. A nonzero even initializer
// converts to true before the one-bit store.
void bool_bit_field_edits(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::RecordBitFieldProbe;
  pl::Session warm;
  const auto root = "#include \"bits.h\"\nstruct Flags flags = { .a = 0, .b = 2 };\n";
  const auto path = pp::path_id("/c23-named-int-bit-fields/bits.h");
  bit_field_source(warm, root, target, mode);
  for (bool moved : {false, true, false}) {
    pl::Session cold;
    bit_field_source(cold, root, target, mode);
    const std::string text = moved ? "struct Flags { bool a:1, :0; _Bool b:1; };\n"
                                   : "struct Flags { bool a:1; _Bool b:1; };\n";
    const auto expected = moved ? RecordBitFieldProbe::Value{{0, 0, 1}, {1, 0, 1}}
                                : RecordBitFieldProbe::Value{{0, 0, 1}, {0, 1, 1}};
    for (auto* s : {&warm, &cold}) {
      s->db().set<pp::FileContent>(path, text);
      check(s->get<RecordBitFieldProbe>(tu) == expected, "bool separator starts the next byte");
      const auto& object = s->get<pl::Tu>({tu}).object;
      const auto converted = [&] {
        if (!object || object->symbols.size() != 1) return false;
        const auto& symbol = object->symbols.front();
        if (!symbol.section || *symbol.section >= object->sections.size()) return false;
        const auto& bytes = object->sections[*symbol.section].bytes;
        const auto offset = symbol.offset + moved;
        return offset < bytes.size() && !(bytes[symbol.offset] & 1) && (bytes[offset] & (moved ? 1 : 2));
      };
      check(converted(), "normalize a nonzero initializer before packing the bool field");
    }
  }
}


// #4500. N3096 §§6.6, 6.7.10 and 6.9.2. A designator resets the
// cursor. An override changes just that field, not the preceding clauses.
void static_record_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string prefix = "#include \"row.h\"\nstruct Row row = { ";
  const auto root = prefix + ".serial = 0x100000002UL, .key = 5, 9, .key = 7, };\n";
  const auto install = [&](pl::Session& s, const std::string& source, bool moved) {
    s.set_source(tu, "/init/row.c", source, "row.o", {}, config);
    const std::string header = moved
        ? "struct Row { int *link; int key; unsigned flags; unsigned long serial; int spare; };\n"
        : "struct Row { int key; unsigned flags; unsigned long serial; int *link; int spare; };\n";
    s.db().set<pp::FileContent>(pp::path_id("/init/row.h"), header);
  };
  const auto inspect = [&](pl::Session& s, bool moved) {
    const auto& unit = s.get<pl::TuUnit>(tu);
    const auto& object = s.get<pl::Tu>({tu}).object;
    const Probe::Value layout = moved ? Probe::Value{32, 8, 0, 8, 12, 16, 24} : Probe::Value{32, 8, 0, 4, 8, 16, 24};
    if (unit.front_failed || unit.variables.size() != 1 || !object || object->symbols.size() != 1 ||
        s.get<Probe>(tu) != layout) return false;
    auto& in = s.interners();
    const auto& var = unit.variables.front();
    if (var.init == ast::ConstId::none || !in.values.is<ast::VAggregate>(var.init)) return false;
    const auto value = in.values.get<ast::VAggregate>(var.init);
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto flags = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto serial = ast::builtin(in, ast::Builtin::unsigned_long);
    const auto index = moved ? 1u : 0u;
    const auto null = moved ? 0u : 3u;
    if (value.type != var.type || in.seqs.size(value.elems) != 5 ||
        s.get<pl::UnitShapes>(tu).classes.back().fields[null] != ast::pointer_to(in, integer) ||
        in.seqs.at(value.elems, null) != in.intern_value(ast::VNullptr{}) ||
        in.seqs.at(value.elems, index) != ast::int_value(in, target, integer, 7) ||
        in.seqs.at(value.elems, index + 1) != ast::int_value(in, target, flags, 9) ||
        in.seqs.at(value.elems, index + 2) != ast::int_value(in, target, serial, 0x100000002ULL) ||
        in.seqs.at(value.elems, 4) != ast::int_value(in, target, integer, 0)) return false;
    const auto& symbol = object->symbols.front();
    if (!symbol.section || *symbol.section >= object->sections.size() || symbol.offset != 0) return false;
    const auto& data = object->sections[*symbol.section];
    std::vector<std::uint8_t> bytes(32);
    const auto base = moved ? 8u : 0u;
    bytes[base] = 7;
    bytes[base + 4] = 9;
    bytes[base + 8] = 2;
    bytes[base + 12] = 1;
    return data.bytes == bytes && data.relocs.empty();
  };
  pl::Session warm;
  for (bool moved : {false, true, false}) {
    pl::Session cold;
    for (auto* s : {&warm, &cold}) {
      install(*s, root, moved);
      check(inspect(*s, moved), "declaration-order constants and bytes follow the current member layout");
    }
    check(warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object, "cold and resident row image agree");
    if (!moved) continue;
    for (bool missing : {false, true}) {
      const auto bad = prefix + (missing ? ".absent = 2 };" : ".spare = 3, 42 };");
      install(warm, bad, moved);
      const auto& front = warm.get<pl::TuFront>(tu);
      check(front.has_errors() && !front.messages.empty() &&
            front.messages.front().offset == bad.find(missing ? "absent" : "42") &&
            (!missing || front.messages.front().text == "no such C struct member in initializer") &&
            !warm.get<pl::Tu>({tu}).object, "invalid clause withdraws the object at the offending member or value");
    }
  }
}

// #4510. N3096 §§6.7.2.1, 6.7.6.2 and 6.7.10. The self pointer
// terminates the aggregate walk. Changing the extent moves both later fields.
void static_array_field_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string prefix = "#include \"box.h\"\nstruct Box box = { ";
  const auto root = prefix + ".cells = {}, .marker = 23 };\n";
  const auto install = [&](pl::Session& session, unsigned count, const std::string& text) {
    session.set_source(tu, "/init/box.c", text, "box.o", {}, config);
    const auto header = std::format(
        "struct Cell {{ int key; struct Cell *next; }};\n"
        "struct Box {{ unsigned slots[2]; struct Cell cells[{}]; int *refs[2]; int marker; }};\n", count);
    session.db().set<pp::FileContent>(pp::path_id("/init/box.h"), header);
  };
  const auto inspect = [&](pl::Session& session, unsigned count) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    const auto marker = 24 + 16 * count;
    const Probe::Value layout{{16, 8, 0, 8}, {marker + 8, 8, 0, 8, marker - 16, marker}};
    if (unit.front_failed || unit.variables.size() != 1 || !object || object->symbols.size() != 1 ||
        session.get<Probe>(tu) != layout) return false;
    auto& in = session.interners();
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    const auto cell = in.intern_type(ast::TClass{shapes.front().entity});
    const auto box = in.intern_type(ast::TClass{shapes.back().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto positive = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto null = in.intern_value(ast::VNullptr{});
    const auto aggregate = [&](ast::QualType type, const std::vector<ast::ConstId>& elements) {
      return in.intern_value(ast::VAggregate{type, in.intern_seq(std::span<const ast::ConstId>(elements))});
    };
    const auto repeat = [&](ast::QualType type, ast::ConstId zero, unsigned n) {
      const auto array = ast::array_of(in, target, type, ast::int_value(in, target, target.size_type, n));
      return aggregate(array, std::vector<ast::ConstId>(n, zero));
    };
    const auto zero_cell = aggregate(cell, {ast::int_value(in, target, integer, 0), null});
    const auto expected = aggregate(box, {repeat(positive, ast::int_value(in, target, positive, 0), 2),
                                          repeat(cell, zero_cell, count), repeat(ast::pointer_to(in, integer), null, 2),
                                          ast::int_value(in, target, integer, 23)});
    const auto& symbol = object->symbols.front();
    if (unit.variables.front().init != expected || !symbol.section || *symbol.section >= object->sections.size() ||
        symbol.offset != 0) return false;
    const auto& data = object->sections[*symbol.section];
    std::vector<std::uint8_t> bytes(marker + 8);
    bytes[marker] = 23;
    return data.bytes == bytes && data.relocs.empty();
  };
  pl::Session warm;
  for (unsigned count : {2u, 3u, 2u}) {
    pl::Session cold;
    install(warm, count, root);
    install(cold, count, root);
    check(inspect(warm, count) && inspect(cold, count) &&
          warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "the current element stride, trailing fields and bytes match cold after edits and recovery");
    install(cold, count, prefix + ".marker = 23 };\n");
    check(inspect(warm, count) && inspect(cold, count) &&
          warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object,
          "empty and omitted fields yield the same nested typed zeros and current object layout");
    if (count != 3) continue;
    // At 2^23 cells the image and one slot per element fit within
    // 256 MiB. Counting the two fields per element exceeds the budget.
    const auto filled = prefix + ".slots = { 1 }, .marker = 23 };\n";
    install(warm, count, filled);
    pl::Session fresh;
    install(fresh, count, filled);
    const auto& result = warm.get<pl::Tu>({tu}).object;
    check(result && result == fresh.get<pl::Tu>({tu}).object && result != cold.get<pl::Tu>({tu}).object,
          "a nonempty scalar array member changes the image and matches a fresh build");
    for (const unsigned extent : {1u << 23, (1u << 24) + 1}) {
      install(warm, extent, root);
      const auto& front = warm.get<pl::TuFront>(tu);
      check(front.has_errors() && !front.messages.empty() &&
            front.messages.front().offset == root.find('{') &&
            front.messages.front().text == "C struct initializer exceeds the remaining translation-unit storage budget" &&
            !warm.get<pl::Tu>({tu}).object, "refuse an excessive image at its brace");
    }
  }
}

// N3096 §§6.2.4, 6.7.6.1 and 6.7.10p11 (#4264). An empty
// initializer and an omitted block-static initializer both produce null.
void static_pointer_initializers(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  namespace ir = ycxx::ir;
  const std::string file = "typedef void *Handle;\nconst Handle root = {};\n";
  const auto original = file + "int *peek(void) { static int *slot; return slot; }\n";
  const auto edited = file + "int *peek(void) { static int *slot = {}; return slot; }\n";
  const auto install = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "pointers.c", text, "pointers.o", {}, config);
  };
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    install(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != 2 || !object) {
      check(false, text);
      return object;
    }
    auto& in = session.interners();
    const auto& fn = unit.functions.front();
    const auto& lower = session.get<pl::FunctionIr>({tu, fn.entity});
    check(fn.guards.empty() && lower.body && ir::verify(*lower.body) &&
          std::ranges::count(lower.body->nodes, ir::Op::load, &ir::Node::op) == 1 &&
          std::ranges::count(lower.body->nodes, ir::Op::store, &ir::Node::op) == 0,
          "reading the block static pointer needs no entry-time initialization");
    const bool elf = target.object_format == ast::ObjectFormat::elf;
    for (const bool local : {false, true}) {
      const auto pointer = ast::pointer_to(in, ast::builtin(in, local ? ast::Builtin::int_ : ast::Builtin::void_));
      const auto expected = local ? pointer : ast::with_cv(pointer, ast::Cv::const_);
      const auto variable = std::ranges::find_if(unit.variables, [&](const auto& v) {
        return in.canonical(v.type) == expected;
      });
      check(variable != unit.variables.end() && variable->init != ast::ConstId::none &&
            in.values.is<ast::VNullptr>(variable->init) && !variable->dynamic && !variable->guarded,
            "each pointer has its declared type and a null constant");
      const auto name = std::string(elf ? "" : "_") + (local ? "peek.slot" : "root");
      const auto symbol = std::ranges::find_if(object->symbols, [&](const auto& s) { return s.name_view() == name; });
      if (symbol == object->symbols.end() || !symbol->section || *symbol->section >= object->sections.size()) {
        check(false, name);
        continue;
      }
      const auto& section = object->sections[*symbol->section];
      check(symbol->bind == (local ? obj::binding::local : obj::binding::global) && symbol->offset == 0 &&
            (!elf || symbol->object_size == 8) && section.size() == 8 && section.align_log2 == 3 &&
            section.relocs.empty() && (local ? section.is_zerofill() :
                section.name == "__const" && section.bytes == std::vector<std::uint8_t>(8)), name);
    }
    return object;
  };
  pl::Session warm, cold;
  const auto first = inspect(warm, original);
  const auto empty = inspect(warm, edited);
  check(first && first == empty && empty == inspect(cold, edited),
        "adding empty braces preserves native storage and matches a cold build");
  // N3096 §§6.3.2.3, 6.6 and 6.7.10 (#4266). All of these conversions
  // end in a null pointer, including the cast through the void pointer alias.
  const auto initialized = [](std::string_view root, std::string_view slot) {
    return std::format("typedef void *Handle;\nconst Handle root = {};\n"
                       "int *peek(void) {{ static int *slot = {}; return slot; }}\n", root, slot);
  };
  for (const auto& [root, slot] : std::array{
           std::pair{"0", "nullptr"}, std::pair{"nullptr", "0"},
           std::pair{"7 - 7", "sizeof(int) - sizeof(int)"},
           std::pair{"{(Handle)0,}", "{(int *)(Handle)0,}"}}) {
    const auto text = initialized(root, slot);
    check(inspect(warm, text) == first && first, text);
  }
  const auto reject = [&](const std::string& text, std::string_view token) {
    install(warm, text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().offset == text.rfind(token) && !warm.get<pl::Tu>({tu}).object, text);
  };
  reject(initialized("1", "nullptr"), "1");
  const auto restored = initialized("nullptr", "(int *)0");
  pl::Session fresh;
  check(inspect(warm, restored) == first && first && inspect(fresh, restored) == first,
        "repairing a nonzero file initializer restores the same cold and resident null storage");
  // Reading a const pointer is not a null constant even when its value is known.
  reject(initialized("nullptr", "root"), "root");
  check(inspect(warm, restored) == first && first, "removing the block initializer read restores both objects");

  const auto duplicate = edited + "const Handle root = {};\n";
  install(warm, duplicate);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.messages.size() == 1 &&
        bad.messages.front().text == "redefinition of initialized C object" &&
        bad.messages.front().offset == duplicate.rfind("root") && !warm.get<pl::Tu>({tu}).object,
        "empty braces at file scope introduce a definition, not a tentative declaration");
  check(inspect(warm, original) == first && first, "repair restores both pointer objects");
}

// All supported native targets use an eight-byte absolute data relocation here.
std::optional<std::size_t> data_referent(const ycxx::obj::object& object, const ycxx::obj::section& data,
                                         std::uint64_t offset, std::int64_t addend) {
  const auto reloc = std::ranges::find_if(data.relocs, [&](const auto& r) { return r.offset == offset; });
  if (reloc == data.relocs.end() || reloc->kind != ycxx::obj::reloc_kind::abs64 || reloc->addend != addend ||
      reloc->symbol >= object.symbols.size()) return std::nullopt;
  return reloc->symbol;
}

// #4686. N3096 §§6.6 and 6.7.10, N3220 §§6.6 and 6.7.11.
// The next clause can advance within a row, across rows, or out of the array.
void static_row_member_edits(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const std::string prefix = "#include \"table.h\"\nextern int gate;\nstruct Table table = { 5, ";
  const auto install = [&](pl::Session& session, unsigned count, const std::string& text) {
    const auto file = config.standard == ycxx::lex::SourceStandard::c23 ? "/rows/table.c" : "/rows/table.cpp";
    session.set_source(tu, file, text, "table.o", {}, config);
    const auto header = std::format(
        "struct Row {{ int *link; unsigned key; unsigned flags; }};\n"
        "struct Table {{ unsigned first; struct Row rows[{}]; unsigned last; }};\n", count);
    session.db().set<pp::FileContent>(pp::path_id("/rows/table.h"), header);
  };
  struct Row {
    bool linked;
    std::uint8_t key;
    std::uint8_t flags;
  };
  const auto inspect = [&](pl::Session& session, unsigned count, Row first, Row second) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    const auto tail = 8 + 16 * count;
    const Probe::Value layout{{16, 8, 0, 8, 12}, {tail + 8, 8, 0, 8, tail}};
    if (unit.front_failed || !object || session.get<Probe>(tu) != layout) return false;
    const auto gate = std::ranges::find(unit.entities, std::string_view("gate"), &pl::Entity::name);
    const auto table = std::ranges::find(unit.entities, std::string_view("table"), &pl::Entity::name);
    if (gate == unit.entities.end() || table == unit.entities.end()) return false;
    const auto var = std::ranges::find(unit.variables, table->id, &pl::Variable::entity);
    if (var == unit.variables.end() || var->dynamic || var->guarded) return false;
    auto& in = session.interners();
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    const auto row = in.intern_type(ast::TClass{shapes.front().entity});
    const auto owner = in.intern_type(ast::TClass{shapes.back().entity});
    const auto type = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, count));
    const auto word = [&](unsigned value) {
      return ast::int_value(in, target, ast::builtin(in, ast::Builtin::unsigned_int), value);
    };
    const auto aggregate = [&](ast::QualType q, const std::vector<ast::ConstId>& elems) {
      return in.intern_value(ast::VAggregate{q, in.intern_seq(std::span<const ast::ConstId>(elems))});
    };
    const auto address = in.intern_value(ast::VLvalue{in.intern_value(ast::VEntity{gate->id}),
                                                      in.intern_seq(std::span<const ast::u32>{}), 0});
    const auto null = in.intern_value(ast::VNullptr{});
    std::vector<ast::ConstId> rows;
    std::vector<std::uint8_t> bytes(tail + 8);
    bytes[0] = 5;
    bytes[tail] = 19;
    for (unsigned i = 0; i < count; ++i) {
      const auto item = i == 0 ? first : i == 1 ? second : Row{};
      rows.push_back(aggregate(row, {item.linked ? address : null, word(item.key), word(item.flags)}));
      bytes[8 + 16 * i + 8] = item.key;
      bytes[8 + 16 * i + 12] = item.flags;
    }
    if (var->type != owner || var->init != aggregate(owner, {word(5), aggregate(type, rows), word(19)}))
      return false;
    const bool elf = target.object_format == ast::ObjectFormat::elf;
    const auto symbol = std::ranges::find_if(object->symbols, [&](const auto& sym) {
      return sym.name_view() == (elf ? "table" : "_table");
    });
    if (symbol == object->symbols.end() || !symbol->section || *symbol->section >= object->sections.size() ||
        symbol->offset != 0 || (elf && symbol->object_size != bytes.size())) return false;
    const auto& data = object->sections[*symbol->section];
    if (data.bytes != bytes || data.relocs.size() != unsigned(first.linked) + unsigned(second.linked)) return false;
    for (unsigned i = 0; i < 2; ++i) {
      if (!(i == 0 ? first : second).linked) continue;
      const auto ref = data_referent(*object, data, 8 + 16 * i, 0);
      if (!ref || object->symbols[*ref].defined() || object->symbols[*ref].name_view() != (elf ? "gate" : "_gate"))
        return false;
    }
    return true;
  };
  pl::Session warm;
  const auto valid = [&](unsigned count, const std::string& text, Row first, Row second) {
    pl::Session cold;
    install(warm, count, text);
    install(cold, count, text);
    check(inspect(warm, count, first, second) && inspect(cold, count, first, second) &&
          warm.get<pl::Tu>({tu}).object == cold.get<pl::Tu>({tu}).object, text);
  };
  const auto original = prefix + ".rows[0 + 1].key = 7U, 11U, .rows[0] = { .key = 3, .link = &gate }, .last = 19 };";
  constexpr Row linked{true, 3, 0};
  constexpr Row pair{false, 7, 11};
  valid(2, original, linked, pair);
  const auto before = warm.get<pl::Tu>({tu}).object;
  valid(3, original, linked, pair);
  check(before && warm.get<pl::Tu>({tu}).object != before, "a longer array moves the trailing word");
  valid(2, prefix + ".rows[0].key = 3, 4, &gate, 7, 11, 19 };", {false, 3, 4}, {true, 7, 11});
  valid(2, prefix + "{ [1] = { .flags = 11 }, [0] = { &gate, 3 } }, 19 };", linked, {false, 0, 11});
  const auto seeded = prefix + ".rows = { { &gate, 1, 4 }, { &gate, 7, 11 } }, ";
  valid(2, seeded + ".rows[0].key = 3, .last = 19 };", {true, 3, 4}, {true, 7, 11});
  valid(2, seeded + ".rows[0] = { .key = 3 }, .last = 19 };", {false, 3, 0}, {true, 7, 11});
  valid(2, seeded + ".rows = { [1].key = 7, 11 }, 19 };", {}, pair);
  valid(2, seeded + ".rows = {}, 19 };", {}, {});
  valid(2, seeded + ".rows[1] = {}, 19 };", {true, 1, 4}, {});
  const auto reject = [&](unsigned count, const std::string& text, std::string_view marker) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      install(*session, count, text);
      const auto& front = session->get<pl::TuFront>(tu);
      check(front.has_errors() && !front.messages.empty() &&
            front.messages.front().offset == text.find(marker) && !session->get<pl::Tu>({tu}).object, text);
    }
  };
  reject(2, prefix + ".rows[2].key = 3, .rows = {} };", "2]");
  reject(2, prefix + ".rows[0].missing = 3, .rows = {} };", "missing");
  reject(2, prefix + ".rows[0].link = 42, .rows[0] = {} };", "42");
  reject(2, prefix + ".rows = { [1].flags = 3, 77 }, 19 };", "77");
  valid(3, original, linked, pair);
  reject(1, original, "0 + 1");
  valid(2, original, linked, pair);
  check(before && warm.get<pl::Tu>({tu}).object == before, "repair restores the original relocation and layout");

  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  install(cpp, 2, prefix + "{ { &gate, 3, 0 }, { nullptr, 7, 11 } }, 19 };");
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts the equivalent positional initializer");
  install(cpp, 2, original);
  check(cpp.get<pl::TuFront>(tu).has_errors() && !cpp.get<pl::Tu>({tu}).object,
        "C++ rejects nested C array designators");
}

std::optional<std::size_t> pointer_referent(const ycxx::obj::object& object, bool elf, std::string_view name,
                                            ycxx::obj::binding binding, std::int64_t addend = 0) {
  namespace obj = ycxx::obj;
  const auto pointer = std::ranges::find_if(object.symbols, [&](const auto& symbol) {
    return symbol.name_view() == name;
  });
  if (pointer == object.symbols.end() || !pointer->section || *pointer->section >= object.sections.size() ||
      pointer->bind != binding || pointer->offset != 0 || (elf && pointer->object_size != 8))
    return std::nullopt;
  const auto& data = object.sections[*pointer->section];
  if (data.segment != "__DATA" || data.name != "__data" || data.align_log2 != 3 ||
      data.bytes != std::vector<std::uint8_t>(8) || data.relocs.size() != 1) return std::nullopt;
  return data_referent(object, data, pointer->offset, addend);
}

// N3096 §§6.3.2.1, 6.3.2.3, 6.5.3.2, 6.6 and 6.7.10 (#4269, #4271, #4273).
// Change only the address operand. The stored bytes alone cannot distinguish these edits.
void file_address_initializers(const ast::Target& target, ast::Compatibility mode, bool decay, bool block) {
  namespace obj = ycxx::obj;
  constexpr auto header = "/c23-address/select.h";
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-address/pointer.c",
                       decay ? "static int local[3];\nint outside[2];\nextern int remote[];\n#include \"select.h\"\n"
                             : "static int local;\nint outside;\nextern int remote;\n#include \"select.h\"\n",
                       "pointer.o", {}, config);
  };
  const std::string local = decay ? "int local[3];\n" : "int local;\n";
  const auto edit = [&](pl::Session& session, std::string_view name, std::string prefix = {}) {
    const auto decl = std::format("const int *chosen = {}{};\n", decay ? "" : "&", name);
    session.db().set<pp::FileContent>(pp::path_id(header), block ?
        "const int *peek(void) {\n" + prefix + "static " + decl + "return chosen;\n}\n" : decl);
  };
  const auto inspect = [&](pl::Session& session, std::string_view name, std::string_view expression = {},
                           ast::u32 position = 0, bool shadow = false) -> std::optional<obj::object> {
    edit(session, expression.empty() ? name : expression, shadow ? "static " + local : "");
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.variables.size() != (shadow ? 4u : 3u) || !object) return std::nullopt;
    const auto base = std::ranges::find_if(unit.entities, [&](const auto& entity) {
      return entity.name == name && (entity.local_function != ast::EntityId::none) == shadow;
    });
    const auto chosen = std::ranges::find(unit.entities, std::string_view("chosen"), &pl::Entity::name);
    if (base == unit.entities.end() || chosen == unit.entities.end()) return std::nullopt;
    if (block && (unit.functions.size() != 1 || chosen->local_function != unit.functions.front().entity ||
                  chosen->linkage != ast::Linkage::none || !unit.functions.front().guards.empty())) return std::nullopt;
    if (shadow && (base->local_function != chosen->local_function || base->linkage != ast::Linkage::none))
      return std::nullopt;
    const auto variable = std::ranges::find_if(unit.variables, [&](const auto& v) { return v.entity == chosen->id; });
    auto& in = session.interners();
    const auto type = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_, ast::Cv::const_));
    // A plain decay retains the empty path. Movement records an element
    // index in the semantic value and a byte displacement in the relocation.
    const auto path = position ? std::span<const ast::u32>(&position, 1) : std::span<const ast::u32>{};
    const std::int64_t addend = 4 * position;
    const auto address = in.intern_value(ast::VLvalue{in.intern_value(ast::VEntity{base->id}),
                                                      in.intern_seq(path), addend});
    if (variable == unit.variables.end() || variable->type != type || variable->init != address ||
        variable->dynamic || variable->guarded) return std::nullopt;

    const auto symbol = std::string(elf ? "" : "_") + (block ? "peek.chosen" : "chosen");
    const auto binding = block ? obj::binding::local : obj::binding::global;
    const auto index = pointer_referent(*object, elf, symbol, binding, addend);
    if (!index) return std::nullopt;
    const auto& referent = object->symbols[*index];
    if (referent.name_view() != std::format("{}{}{}", elf ? "" : "_", shadow ? "peek." : "", name) ||
        referent.bind != (name == "local" ? obj::binding::local : obj::binding::global) ||
        referent.defined() != (name != "remote")) return std::nullopt;
    return object;
  };
  pl::Session warm;
  setup(warm);
  const auto initial = inspect(warm, "local");
  check(initial.has_value(), "a qualified pointer refers to the internal tentative definition");
  for (const auto name : {"outside", "remote"}) {
    pl::Session cold;
    setup(cold);
    const auto current = inspect(warm, name);
    check(current && current != initial && current == inspect(cold, name),
          std::format("retargeting the relocation to {} matches a cold build", name));
  }
  // N3096 §§6.2.2p4, 6.2.7, 6.7.1 (#4278). Each declarator
  // inherits its own linkage. Only chosen introduces storage in the body.
  if (block && !decay) {
    const auto redeclare = [&](std::string_view name, std::string_view type) {
      warm.db().set<pp::FileContent>(pp::path_id(header),
          std::format("typedef int Number;\nconst int *peek(void) {{\n"
                      "extern {} local, outside, remote;\nstatic const int *chosen = &{};\n"
                      "return chosen;\n}}\n", type, name));
    };
    const auto external = warm.get<pl::Tu>({tu}).object;
    redeclare("local", "Number");
    check(initial && warm.get<pl::Tu>({tu}).object == initial,
          "a static address through a block extern retains the original internal relocation");
    redeclare("remote", "long");
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.ends_with("select.h:3:13") &&
          !warm.get<pl::Tu>({tu}).object, "a conflicting block type invalidates the previous relocation");
    redeclare("remote", "Number");
    check(external && warm.get<pl::Tu>({tu}).object == external,
          "repair restores the same unresolved external reference as the direct file declaration");
  }
  if (block && &target == &ast::x86_64_linux) {
    constexpr pl::TuId peer{1};
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::cxx26;
    config.target = &target;
    config.compatibility = mode;
    const std::string definition = decay ? "int remote[2] = {41, 42};" : "int remote = 41;";
    warm.set_source(peer, "/c23-address/peer.cpp",
                    "extern \"C\" { const int *peek(); " + definition + " }\n"
                    "int main() { return *peek() != 41; }\n", "peer.o", {}, config);
    const auto object = warm.get<pl::Tu>({tu}).object;
    const auto& cpp = warm.get<pl::Tu>({peer}).object;
    check(object && cpp && pl::link_executable(std::array{*object, *cpp}, "block-address").has_value(),
          "the C block-static relocation resolves to a C++ definition with C linkage");
  }
  // N3096 §§6.5.3.2p3, 6.5.6p8 and 6.6 (#4306). The out-of-range
  // edit exercises a YCXX guard, not a required diagnostic for undefined behavior.
  if (decay) {
    const auto inside = inspect(warm, "local", "local + 1", 1);
    const auto end = inspect(warm, "local", "local + 3", 3);
    pl::Session cold;
    setup(cold);
    check(inside && end && inside != end && end == inspect(cold, "local", "local + 3", 3),
          "an offset-only edit changes the addend to one past the array and matches cold emission");
    check(inside && inspect(warm, "local", "&local[1]", 1) == inside &&
          inspect(warm, "local", "local + 3 - 2", 1) == inside,
          "subscript address and reversal from one past reproduce the same element relocation");
    edit(warm, "local + 4 - 3");
    const auto& outside = warm.get<pl::TuFront>(tu);
    check(outside.has_errors() && !outside.messages.empty() &&
          outside.messages.front().where.ends_with(block ? "select.h:2:36" : "select.h:1:29") &&
          !warm.get<pl::Tu>({tu}).object, "reject the first invalid movement before a compensating subtraction");
    check(inside && inspect(warm, "local", "local + 1", 1) == inside,
          "repair restores the checked path and the original four-byte addend");
  }
  // N3096 §§6.2.1–4, 6.6 and 6.7.10 (#4326). The same initializer
  // must switch storage when a completed local hides the file declaration.
  if (block) {
    const auto expression = decay ? "local + 1" : "local";
    const auto position = decay ? 1u : 0u;
    const auto outer = inspect(warm, "local", expression, position);
    const auto inner = inspect(warm, "local", expression, position, true);
    pl::Session fresh;
    setup(fresh);
    check(outer && inner && outer != inner && inner == inspect(fresh, "local", expression, position, true),
          "a static local redirects the constant and its relocation from local to peek.local in warm and cold builds");
    if (decay)
      check(inner && inspect(warm, "local", "&local[1]", 1, true) == inner,
            "subscript address and array decay select the same local storage and byte addend");
    edit(warm, expression, local);
    const auto& automatic = warm.get<pl::TuFront>(tu);
    check(automatic.has_errors() && !automatic.messages.empty() &&
          automatic.messages.front().where.contains("select.h:3:") && !warm.get<pl::Tu>({tu}).object,
          "an automatic shadow cannot fall back to either static address");
    check(inner && inspect(warm, "local", expression, position, true) == inner &&
          outer && inspect(warm, "local", expression, position) == outer,
          "restoring static duration then removing the shadow restores both original objects");

    if (&target == &ast::x86_64_linux) {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::cxx26;
      config.target = &target;
      config.compatibility = mode;
      const auto program = "extern \"C\" const int *peek() { static " + local +
          "static const int *chosen = " + (decay ? "local + 1" : "&local") + "; return chosen; }\n";
      pl::Session cpp;
      cpp.set_source(tu, "slots.cpp", program, "slots.o", {}, config);
      const auto& object = cpp.get<pl::Tu>({tu}).object;
      const auto index = object ? pointer_referent(*object, true, "_ZZ4peekE6chosen", obj::binding::local, 4 * position)
                                : std::nullopt;
      check(index && object->symbols[*index].name_view() == "_ZZ4peekE5local" &&
            object->symbols[*index].defined() && object->symbols[*index].bind == obj::binding::local,
            "C++ keeps its local symbol names and the same constant relocation addend");
    }
  }
  edit(warm, "missing");
  const auto& invalid = warm.get<pl::TuFront>(tu);
  const auto location = block ? (decay ? "select.h:2:28" : "select.h:2:29")
                              : (decay ? "select.h:1:21" : "select.h:1:22");
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().where.ends_with(location) && !warm.get<pl::Tu>({tu}).object,
        "an undeclared address operand in the header invalidates the previous relocation");
  if (block) {
    const auto hidden = std::format("const int *peek(int local) {{\nstatic const int *chosen = {}local;\n"
                                    "return chosen;\n}}\n", decay ? "" : "&");
    warm.db().set<pp::FileContent>(pp::path_id(header), hidden);
    check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
          "a parameter hides the file object and cannot supply its static address");
  }
  check(initial && inspect(warm, "local") == initial, "repair restores the original local relocation");
}

// N3096 §§6.3.2.1, 6.4.5, 6.6 and 6.7.10 (#4271). A header edit
// after an embedded zero must reach both the constant and its backing bytes.
void string_address_initializers(const ast::Target& target, ast::Compatibility mode, bool block) {
  namespace obj = ycxx::obj;
  constexpr auto header = "/c23-address/literal.h";
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-address/text.c", "#include \"literal.h\"\n", "text.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string_view initializer) {
    const auto decl = std::format("const char *text = {};", initializer);
    session.db().set<pp::FileContent>(pp::path_id(header), block ?
        "const char *peek(void) { static " + decl + " return text; }\n" : decl + "\n");
  };
  const auto inspect = [&](pl::Session& session, char tail) -> std::optional<obj::object> {
    edit(session, std::format("\"a\\0\" \"{}\"", tail));
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.variables.size() != 1 || !object) return std::nullopt;
    const auto& variable = unit.variables.front();
    auto& in = session.interners();
    const auto element = ast::builtin(in, ast::Builtin::char_);
    const auto array = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, 4));
    const std::array<ast::u32, 4> units{'a', 0, static_cast<ast::u32>(tail), 0};
    const auto base = in.intern_value(ast::VString{array, in.intern_seq(std::span<const ast::u32>(units))});
    const auto address = in.intern_value(ast::VLvalue{base, in.intern_seq(std::span<const ast::u32>{}), 0});
    if (variable.type != ast::pointer_to(in, ast::with_cv(element, ast::Cv::const_)) ||
        variable.init != address || variable.dynamic || variable.guarded) return std::nullopt;
    const auto name = std::string(elf ? "" : "_") + (block ? "peek.text" : "text");
    const auto index = pointer_referent(*object, elf, name, block ? obj::binding::local : obj::binding::global);
    if (!index) return std::nullopt;
    const auto& symbol = object->symbols[*index];
    if (!symbol.section || *symbol.section >= object->sections.size()) return std::nullopt;
    const auto& bytes = object->sections[*symbol.section].bytes;
    if (symbol.offset > bytes.size() || bytes.size() - symbol.offset < units.size() ||
        !std::equal(units.begin(), units.end(), bytes.begin() + static_cast<std::ptrdiff_t>(symbol.offset)))
      return std::nullopt;
    return object;
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = inspect(warm, 'b');
  const auto changed = inspect(warm, 'c');
  check(first && changed && first != changed && changed == inspect(cold, 'c'),
        "editing the literal after its embedded zero reproduces cold storage and relocation");
  edit(warm, "1");
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "a nonzero integer in place of a string drops the old relocation");
  check(first && inspect(warm, 'b') == first, "repair restores the literal storage and pointer");
}

// N3096 §§6.3.2.1, 6.6, 6.7.10 and 6.9.2 (#4312). Only the
// cross-unit address changes when editing the included initializer.
void static_pointer_tables(const ast::Target& target, ast::Compatibility mode, bool block) {
  namespace obj = ycxx::obj;
  constexpr auto header = "/c23-tables/entries.h";
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const std::string prefix = elf ? "" : "_";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    const std::string roots = "static char local;\nextern char remote[4];\n";
    const std::string lookup = "const char *peek(unsigned int i) {\n";
    const std::string list = " = {\n#include \"entries.h\"\n};\n";
    const auto table = block ? lookup + "static const char *names[5]" + list
                             : "const char *const names[]" + list + "extern const char *const names[5];\n" + lookup;
    session.set_source(tu, "/c23-tables/table.c", roots + table + "return names[i];\n}\n", "table.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, unsigned index) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::format("[4] = &local, [0] = \"abc\" + 1, nullptr, remote + {},\n", index));
  };
  const auto inspect = [&](pl::Session& session, unsigned index) -> std::optional<obj::object> {
    edit(session, index);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || !object || unit.functions.size() != 1 || !unit.functions.front().guards.empty())
      return std::nullopt;
    const auto table = std::ranges::find(unit.entities, std::string_view("names"), &pl::Entity::name);
    if (table == unit.entities.end()) return std::nullopt;
    const auto variable = std::ranges::find(unit.variables, table->id, &pl::Variable::entity);
    auto& in = session.interners();
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_, ast::Cv::const_),
                                         block ? ast::Cv::none : ast::Cv::const_);
    const auto type = ast::array_of(in, target, pointer, ast::int_value(in, target, target.size_type, 5));
    if (variable == unit.variables.end() || variable->guarded || variable->dynamic || variable->type != type ||
        variable->init == ast::ConstId::none || !in.values.is<ast::VAggregate>(variable->init)) return std::nullopt;
    const auto elems = in.values.get<ast::VAggregate>(variable->init).elems;
    if (in.seqs.size(elems) != 5) return std::nullopt;
    const auto null = in.seqs.at(elems, 1);
    if (null == ast::ConstId::none || !in.values.is<ast::VNullptr>(null) || null != in.seqs.at(elems, 3))
      return std::nullopt;

    const auto name = prefix + (block ? "peek.names" : "names");
    const auto symbol = std::ranges::find_if(object->symbols, [&](const auto& s) { return s.name_view() == name; });
    if (symbol == object->symbols.end() || !symbol->section || *symbol->section >= object->sections.size() ||
        symbol->bind != (block ? obj::binding::local : obj::binding::global) || (elf && symbol->object_size != 40))
      return std::nullopt;
    const auto& data = object->sections[*symbol->section];
    if (data.name != (block ? "__data" : "__const") || symbol->offset > data.bytes.size() ||
        data.bytes.size() - symbol->offset < 40 || data.relocs.size() != 3) return std::nullopt;
    const auto bytes = std::span(data.bytes).subspan(symbol->offset, 40);
    if (!std::ranges::all_of(bytes, [](auto byte) { return byte == 0; })) return std::nullopt;
    const auto literal = data_referent(*object, data, symbol->offset, 1);
    const auto remote = data_referent(*object, data, symbol->offset + 16, index);
    const auto local = data_referent(*object, data, symbol->offset + 32, 0);
    if (!literal || !remote || !local || object->symbols[*remote].name_view() != prefix + "remote" ||
        object->symbols[*remote].defined() || object->symbols[*local].name_view() != prefix + "local" ||
        !object->symbols[*local].defined() || object->symbols[*local].bind != obj::binding::local) return std::nullopt;
    const auto& text = object->symbols[*literal];
    if (!text.section || *text.section >= object->sections.size()) return std::nullopt;
    const auto& storage = object->sections[*text.section].bytes;
    constexpr std::array<std::uint8_t, 4> expected{'a', 'b', 'c', 0};
    if (text.offset > storage.size() || storage.size() - text.offset < expected.size() ||
        !std::ranges::equal(std::span(storage).subspan(text.offset, expected.size()), expected)) return std::nullopt;
    return object;
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = inspect(warm, 1);
  const auto moved = inspect(warm, 2);
  check(first && moved && first != moved && moved == inspect(cold, 2),
        "editing one pointer slot changes its relocation and preserves the literal, local and two nulls");
  // N3096 §6.7.10 (#4333). Empty pointer initialization must not
  // consume the following address or leave the overridden relocation.
  warm.db().set<pp::FileContent>(pp::path_id(header), std::string{
      "[4] = {&local,}, [1] = {&local}, [0] = {\"abc\" + 1}, {}, {remote + 2,},\n"});
  check(moved && warm.get<pl::Tu>({tu}).object == moved,
        "braced addresses and an empty override preserve only the three surviving relocations");
  edit(warm, 5);
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "an invalid static address in the header drops the whole pointer table");
  check(first && inspect(warm, 1) == first, "repair restores all three relocations and the table layout");
  if (&target == &ast::x86_64_linux) {
    constexpr pl::TuId peer{1};
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::cxx26;
    config.target = &target;
    config.compatibility = mode;
    warm.set_source(peer, "/c23-tables/main.cpp",
                    "extern \"C\" { char remote[4] = \"xyz\"; const char *peek(unsigned int); }\n"
                    "int main() { return *peek(2) != 'y'; }\n", "main.o", {}, config);
    const auto& cpp = warm.get<pl::Tu>({peer}).object;
    check(first && cpp && pl::link_executable(std::array{*first, *cpp}, "pointer-table").has_value(),
          "the table's external slot resolves against a C++ array with C linkage");
  }
}

// N3096 §§6.2.7, 6.3.2.3, 6.6, 6.7.6.1, 6.7.6.3, 6.7.8 and
// 6.7.10 (#4283). The inner pointer is const through View, not its int.
void nested_file_addresses(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  constexpr pl::TuId peer{1};
  constexpr auto header = "/c23-nested/select.h";
  constexpr auto body =
      "typedef int *Ptr;\ntypedef const Ptr *View;\n"
      "static int *local;\nextern Ptr local, remote;\n"
      "extern int *const *selected;\n#include \"select.h\"\n"
      "View lookup(void);\nint *const *lookup(void) { return selected; }\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-nested/select.c", body, "select.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto inspect = [&](pl::Session& session, std::string_view name) -> std::optional<obj::object> {
    edit(session, std::format("View selected = &{};\n", name));
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.variables.size() != 2 || unit.functions.size() != 1 || !object) return std::nullopt;
    const auto base = std::ranges::find(unit.entities, name, &pl::Entity::name);
    const auto fn = std::ranges::find(unit.entities, unit.functions.front().entity, &pl::Entity::id);
    if (base == unit.entities.end() || fn == unit.entities.end()) return std::nullopt;
    auto& in = session.interners();
    const auto ptr = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
    const auto view = ast::pointer_to(in, ast::with_cv(ptr, ast::Cv::const_));
    const auto address = in.intern_value(ast::VLvalue{in.intern_value(ast::VEntity{base->id}),
                                                      in.intern_seq(std::span<const ast::u32>{}), 0});
    const auto signature = in.canonical(fn->type);
    if (!in.types.is<ast::TFunction>(signature)) return std::nullopt;
    const auto result = in.types.get<ast::TFunction>(signature).ret;
    if (in.canonical(result) != view || !std::ranges::any_of(unit.variables, [&](const auto& v) {
      return in.canonical(v.type) == view && v.init == address && !v.dynamic && !v.guarded;
    })) return std::nullopt;
    const bool elf = target.object_format == ast::ObjectFormat::elf;
    const auto index = pointer_referent(*object, elf, elf ? "selected" : "_selected", obj::binding::global);
    if (!index) return std::nullopt;
    const auto& symbol = object->symbols[*index];
    const bool local = name == "local";
    if (symbol.name_view() != std::format("{}{}", elf ? "" : "_", name) || symbol.defined() != local ||
        symbol.bind != (local ? obj::binding::local : obj::binding::global)) return std::nullopt;
    return object;
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = inspect(warm, "local");
  const auto changed = inspect(warm, "remote");
  check(first && changed && first != changed && changed == inspect(cold, "remote"),
        "retargeting the address from a local pointer to an external one reproduces the cold relocation");
  if (changed && &target == &ast::x86_64_linux) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::cxx26;
    config.target = &target;
    config.compatibility = mode;
    warm.set_source(peer, "/c23-nested/provider.cpp",
                    "extern \"C\" { int *remote; int *const *lookup(); }\n"
                    "int main() { return lookup() != &remote; }\n", "provider.o", {}, config);
    const auto& cpp = warm.get<pl::Tu>({peer}).object;
    check(cpp && pl::link_executable(std::array{*changed, *cpp}, "nested-result").has_value(),
          "the C++ provider also consumes the C function returning the qualified nested pointer");
  }
  edit(warm, "int **selected;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.ends_with("select.h:1:7") &&
        bad.messages.front().text == "incompatible declarations of C object" && !warm.get<pl::Tu>({tu}).object,
        "dropping the intermediate qualifier conflicts with the visible declaration");
  check(first && inspect(warm, "local") == first, "repair restores the original nested pointer relocation");
}

// N3096 §§6.6, 6.7.6.2 and 6.7.6.3p6,14 (#4296). Check the bound
// before adjustment, even when the previous declaration already uses a pointer.
void parameter_bound_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/c23-param/third.h";
  const auto setup = [&](pl::Session& session, bool matrix = false) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-param/use.c",
                       matrix ? "#include \"third.h\"\n" : "int third(const int *);\n#include \"third.h\"\n",
                       "use.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string_view param) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::format("int third(const int {}) {{ return a[2]; }}\n", param));
  };
  struct Snapshot {
    ast::Fp128 entity, signature;
    ycxx::obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto snapshot = [&](pl::Session& session, unsigned width, ast::Cv pointer_cv = ast::Cv::const_)
      -> std::optional<Snapshot> {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.functions.size() != 1 || unit.entities.size() != 1 || !object) return std::nullopt;
    auto& in = session.interners();
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto element = ast::builtin(in, ast::Builtin::int_, ast::Cv::const_);
    const auto pointee = width ? ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, width))
                               : element;
    const auto pointer = ast::pointer_to(in, pointee, pointer_cv);
    if (slots.size() != 1 || slots.front().type != pointer) return std::nullopt;
    return Snapshot{in.entities.fp(fn.entity), in.types.fp(in.canonical(unit.entities.front().type)), *object};
  };
  const auto inspect = [&](pl::Session& session, std::string_view param) {
    edit(session, param);
    return snapshot(session, 0);
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto direct = inspect(warm, "*const a");
  const auto three = inspect(warm, "a[const 1 + 2]");
  const auto five = inspect(warm, "a[const 2 * 3 - 1]");
  check(direct && three == direct && five == direct && five == inspect(cold, "a[const 2 * 3 - 1]"),
        "positive bound edits preserve the qualified parameter, adjusted signature and native pointer access");

  const auto reject = [&](std::string_view param) {
    edit(warm, param);
    const auto& front = warm.get<pl::TuFront>(tu);
    const auto column = std::string_view("int third(const int ").size() + param.find_first_of("0123456789") + 1;
    if (!front.has_errors() || front.messages.size() != 1 ||
        !front.messages.front().where.ends_with(std::format("third.h:1:{}", column)) ||
        warm.get<pl::Tu>({tu}).object) return std::string{};
    return std::string(front.messages.front().text);
  };
  const auto zero = reject("a[const 0]");
  const auto folded = reject("a[const 3 - 3]");
  check(!zero.empty() && zero == folded,
        "a folded zero receives the literal-zero diagnostic at the first bound token and removes stale output");
  pl::Session fresh;
  setup(fresh);
  check(direct && inspect(warm, "a[const 1 + 2]") == direct && inspect(fresh, "a[const 1 + 2]") == direct,
        "repair restores the pointer-equivalent definition");

  // N3096 §§6.7.6.2, 6.7.6.3p6,14 and 6.9.1 (#4331). The
  // minimum belongs to the declaration. Only the pointer crosses the ABI.
  const auto access = [](pl::Session& session, pl::TuId id) {
    namespace ir = ycxx::ir;
    const auto& unit = session.get<pl::TuUnit>(id);
    if (unit.front_failed || unit.functions.size() != 1) return std::string{};
    const auto& result = session.get<pl::FunctionIr>({id, unit.functions.front().entity});
    if (!result.body || !ir::verify(*result.body)) return std::string{};
    const auto& graph = *result.body;
    const auto entry = ir::BlockId{0};
    if (graph.blocks.size() != 1 || graph.params_of(entry).size() != 2 ||
        graph.node(graph.terminator(entry)).op != ir::Op::ret ||
        std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 0) return std::string{};
    return pl::FunctionIr::show(result);
  };
  const auto plain = access(warm, tu);
  const auto minimum = inspect(warm, "a[static const 2]");
  check(direct && minimum == direct && !plain.empty() && access(warm, tu) == plain,
        "a static minimum keeps the ordinary pointer signature, unguarded L1 and object");
  const auto raised = inspect(warm, "a[static const 3]");
  pl::Session minimum_cold;
  setup(minimum_cold);
  check(raised && raised == minimum && access(warm, tu) == plain &&
        inspect(minimum_cold, "a[static const 3]") == raised && inspect(warm, "a[const static 3]") == raised,
        "a minimum-only edit preserves the cold pointer ABI in both bracket qualifier orders");
  check(!zero.empty() && reject("a[const static 0]") == zero && reject("a[static const 2 - 2]") == zero,
        "a zero minimum diagnoses the first bound token and invalidates the prior object");
  check(raised && inspect(warm, "a[static const 3]") == raised && access(warm, tu) == plain,
        "repair restores the unguarded access");

  constexpr pl::TuId peer{1};
  pp::Config cpp_config;
  cpp_config.standard = ycxx::lex::SourceStandard::cxx26;
  cpp_config.target = &target;
  cpp_config.compatibility = mode;
  warm.set_source(peer, "/c23-param/control.cpp", "extern \"C\" int third(const int *const a) { return a[2]; }\n",
                  "control.o", {}, cpp_config);
  check(!plain.empty() && access(warm, peer) == plain, "C and C++ lower the same single-pointer access");
  if (raised && &target == &ast::x86_64_linux) {
    warm.set_source(peer, "/c23-param/control.cpp",
                    "extern \"C\" int third(const int *);\n"
                    "int main() { const int a[3] = {11, 22, 42}; return third(a) != 42; }\n",
                    "control.o", {}, cpp_config);
    const auto& caller = warm.get<pl::Tu>({peer}).object;
    check(caller && pl::link_executable(std::array{raised->object, *caller}, "minimum").has_value(),
          "a C++ pointer caller supplies all three elements required by the C definition");
  }

  // N3096 §§6.3.2.1, 6.5.2.1, 6.7.3 and 6.7.6.2–3 (#4315).
  // The parameter slot retains bracket const. The row retains element const.
  const auto matrix_header = [&](pl::Session& session, std::string_view prototype, std::string_view definition) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::format("int third(const int {});\n"
                    "int third(const int {}) {{ return a[1][1] + sizeof a[0]; }}\n", prototype, definition));
  };
  setup(warm, true);
  matrix_header(warm, "a[][3]", "a[const 2][1 + 2]");
  const auto rows = snapshot(warm, 3);
  matrix_header(warm, "a[][3]", "a[const 9][1 + 2]");
  check(rows && rows == snapshot(warm, 3),
        "changing only the adjusted outer bound preserves the row pointer, signature and native code");
  matrix_header(warm, "a[][4]", "a[const 9][4]");
  const auto wider = snapshot(warm, 4);
  pl::Session baseline;
  setup(baseline, true);
  matrix_header(baseline, "a[][4]", "a[const 9][4]");
  check(rows && wider && wider->signature != rows->signature && wider->object != rows->object &&
        wider == snapshot(baseline, 4),
        "editing the inner bound changes the signature, stride and row size as in a cold build");
  matrix_header(warm, "a[][4]", "a[const 9][3]");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.contains("third.h:2:") &&
        !warm.get<pl::Tu>({tu}).object, "a mismatched row bound invalidates the definition in the header");
  matrix_header(warm, "a[][3]", "a[const 2][1 + 2]");
  const auto repaired = snapshot(warm, 3);
  check(rows && repaired == rows, "restoring both row bounds repairs the original signature and object");

  // N3096 §§6.7.6.1–3 and 6.7.7 (#4363). Parentheses bind the
  // star to the parameter. Its top-level const affects only the local slot.
  const auto qualified_access = access(warm, tu);
  matrix_header(warm, "(*)[3]", "a[][3]");
  const auto adjusted = access(warm, tu);
  check(rows && snapshot(warm, 3, ast::Cv::none) == rows,
        "an abstract pointer prototype agrees with a definition using array adjustment");
  matrix_header(warm, "a[][3]", "(*a)[3]");
  check(rows && snapshot(warm, 3, ast::Cv::none) == rows && !adjusted.empty() && access(warm, tu) == adjusted,
        "an explicit row pointer preserves the adjusted signature, L1 and machine code");
  matrix_header(warm, "(*)[4]", "(*const a)[4]");
  pl::Session grouped;
  setup(grouped, true);
  matrix_header(grouped, "(*)[4]", "(*const a)[4]");
  check(wider && snapshot(warm, 4) == wider && snapshot(grouped, 4) == wider,
        "a wider grouped pointer has the same stride and slot qualification as a cold bracket declaration");
  matrix_header(warm, "(*)[4]", "(*const a)[3]");
  const auto& mismatch = warm.get<pl::TuFront>(tu);
  check(mismatch.has_errors() && mismatch.messages.size() == 1 &&
        mismatch.messages.front().where.ends_with("third.h:2:5") &&
        mismatch.messages.front().text == "incompatible declarations of C function" &&
        !warm.get<pl::Tu>({tu}).object, "a grouped pointer width mismatch invalidates the previous definition");
  matrix_header(warm, "(*)[3]", "(*const a)[3]");
  const auto restored = snapshot(warm, 3);
  check(rows && restored == rows && !qualified_access.empty() && access(warm, tu) == qualified_access,
        "repair restores the original qualified row access and ABI");
  if (repaired && &target == &ast::x86_64_linux) {
    warm.set_source(peer, "/c23-param/main.cpp",
                    "extern \"C\" int third(const int (*a)[3]);\n"
                    "int main() { const int m[2][3] = {{1, 2, 3}, {4, 30, 6}}; return third(m) != 42; }\n",
                    "main.o", {}, cpp_config);
    const auto& cpp = warm.get<pl::Tu>({peer}).object;
    check(cpp && pl::link_executable(std::array{repaired->object, *cpp}, "row-pointer").has_value(),
          "a C++ caller declaring a pointer to a complete row links to the adjusted C definition");
    check(cpp && restored && pl::link_executable(std::array{restored->object, *cpp}, "row-pointer").has_value(),
          "the same C++ caller links to the explicit grouped pointer definition");
  }
}

// N3096 §§6.3.2.1, 6.5.3.2, 6.5.3.4, 6.5.16.1 and 6.7.6.1–3
// (#4281). Only the parameter adjusts from array of pointers to int **.
void nested_pointer_edits(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr pl::TuId peer{1};
  constexpr auto header = "/c23-nested/alias.h";
  constexpr auto body =
      "int observe(int **p);\nint relay(int **slot);\n"
      "int relay(int *slot[]) {\n"
      "#include \"alias.h\"\n"
      "  Link *cursor = slot;\n"
      "  static int **saved;\n"
      "  saved = (int **)cursor;\n"
      "  **saved = PAYLOAD;\n"
      "  return observe(saved) + sizeof(int **);\n"
      "}\n";
  // N3096 §§6.3.2.1, 6.5.2.1, 6.7.6.2 and 6.7.10 (#4285).
  // The parameter adjusts to int **, but the automatic array retains its bound.
  constexpr auto array_body =
      "int observe(int **p);\nint relay(int *slot[]) {\n"
      "#include \"alias.h\"\n"
      "  if (entries[1]) return 0;\n"
      "  *entries[0] = sizeof entries;\n"
      "  return observe(entries) + sizeof entries[0];\n"
      "}\n";
  const auto setup = [&](pl::Session& session, std::string program) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-nested/relay.c", std::move(program), "relay.o", {}, config);
    if (&target != &ast::x86_64_linux) return;
    config.standard = ycxx::lex::SourceStandard::cxx26;
    session.set_source(peer, "/c23-nested/peer.cpp",
        "extern \"C\" { int relay(int **); int observe(int **p) { return **p; } }\n"
        "int main() { int n = 0; int *p = &n; int result = relay(&p); "
        "return result != n + 8 || n == 0; }\n", "peer.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, unsigned extent = 0) {
    edit(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != (extent ? 0u : 1u) || !object) {
      check(false, text);
      return object;
    }
    auto& in = session.interners();
    const auto element = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
    const auto pointer = ast::pointer_to(in, element);
    if (extent) {
      const auto slots = in.seqs.elements(unit.functions.front().body.locals);
      const auto array = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, extent));
      check(slots.size() == 2 && slots[0].type == pointer && slots[1].type == array,
            "the inferred array retains storage while the parameter has the adjusted ABI type");
    } else {
      const auto& saved = unit.variables.front();
      check(in.canonical(saved.type) == pointer && !saved.dynamic && !saved.guarded &&
            saved.init != ast::ConstId::none && in.values.is<ast::VNullptr>(saved.init),
            "one null-initialized block static holds the adjusted pointer type");
    }
    const auto& lowered = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    check(lowered.body && ir::verify(*lowered.body) &&
          std::ranges::count(lowered.body->nodes, ir::Op::call, &ir::Node::op) == 1 &&
          std::ranges::count(lowered.body->nodes, ir::Op::store, &ir::Node::op) >= 2 &&
          std::ranges::count(lowered.body->nodes, ir::Op::load, &ir::Node::op) >= 2,
          "ordinary loads and stores suffice for nested indirection and one outbound call");
    if (&target == &ast::x86_64_linux) {
      const auto& cpp = session.get<pl::Tu>({peer}).object;
      check(cpp && pl::link_executable(std::array{*object, *cpp}, "nested-pointer").has_value(),
            "C++ calls the adjusted C definition and C calls the C++ observer through C linkage");
    }
    return object;
  };
  const std::string initial = "typedef int *Link;\n#define PAYLOAD 41\n";
  const std::string changed = "typedef int *Link;\n#define PAYLOAD 73\n";
  pl::Session warm, cold;
  setup(warm, body);
  setup(cold, body);
  const auto first = inspect(warm, initial);
  const auto updated = inspect(warm, changed);
  check(first && updated && first != updated && updated == inspect(cold, changed),
        "a header edit changes the indirect store and agrees with a cold build");
  edit(warm, "typedef const int *Link;\n#define PAYLOAD 73\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.ends_with("relay.c:5:18") &&
        !warm.get<pl::Tu>({tu}).object, "int ** cannot initialize const int ** through the edited alias");
  check(first && inspect(warm, initial) == first, "repair restores the original nested pointer object");

  setup(warm, array_body);
  const std::string positional = "int *entries[] = {*slot, nullptr, *slot};\n";
  const std::string designated = "int *entries[] = {[3] = *slot, [0] = *slot};\n";
  const auto three = inspect(warm, positional, 3);
  const auto four = inspect(warm, designated, 4);
  pl::Session fresh;
  setup(fresh, array_body);
  check(three && four && three != four && inspect(fresh, designated, 4) == four,
        "a header designator grows the array and updates sizeof and native storage as in a cold build");
  const std::string braced = "int *entries[] = {{*slot,}, {}, {*slot}};\n";
  pl::Session braced_cold;
  setup(braced_cold, array_body);
  const auto empty_middle = inspect(warm, braced, 3);
  check(empty_middle && inspect(braced_cold, braced, 3) == empty_middle,
        "braced automatic pointer values and an empty leaf retain the inferred bound and null middle slot");
  edit(warm, "int *entries[] = {*slot, 7};\n");
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && !invalid.messages.empty() &&
        invalid.messages.front().where.ends_with("alias.h:1:26") && !warm.get<pl::Tu>({tu}).object,
        "a nonzero integer in a pointer slot diagnoses the header element and drops stale output");
  check(three && inspect(warm, positional, 3) == three, "repair restores the automatic pointer array and call");

  // N3096 §§6.7.6.2–3, 6.7.8 and 6.7.10 (#4339). The same alias
  // adjusts in the parameter but retains its full extent in both objects.
  constexpr auto tables =
      "#include \"alias.h\"\n"
      "static Slots saved = {nullptr};\n"
      "int observe(int **p);\nint relay(int **slot);\n"
      "int relay(Slots slot) {\n"
      "  Slots entries = {*slot};\n";
  constexpr auto direct =
      "static int *saved[2] = {nullptr};\n"
      "int observe(int **p);\nint relay(int **slot);\n"
      "int relay(int *slot[2]) {\n"
      "  int *entries[2] = {*slot};\n";
  constexpr auto use =
      "  saved[0] = entries[0];\n"
      "  *saved[0] = sizeof entries + sizeof saved;\n"
      "  return observe(saved) + sizeof saved[0];\n}\n";
  const auto table = [&](pl::Session& session, unsigned count) -> std::optional<ycxx::obj::object> {
    edit(session, std::format("typedef int *Slots[{}];\n", count));
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != 1) return std::nullopt;
    auto& in = session.interners();
    const auto element = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
    const auto array = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, count));
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    const auto& saved = unit.variables.front();
    if (slots.size() != 2 || in.canonical(slots[0].type) != ast::pointer_to(in, element) ||
        in.canonical(slots[1].type) != array || in.canonical(saved.type) != array || saved.dynamic ||
        saved.guarded || saved.init == ast::ConstId::none || !in.values.is<ast::VAggregate>(saved.init) ||
        in.seqs.size(in.values.get<ast::VAggregate>(saved.init).elems) != count) return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session spelled, baseline;
  setup(spelled, std::string(direct) + use);
  const auto program = std::string(tables) + use;
  setup(warm, program);
  setup(baseline, program);
  const auto pair = table(warm, 2);
  check(pair && pair == spelled.get<pl::Tu>({tu}).object,
        "direct and aliased pointer tables produce identical objects with an int ** parameter");
  const auto larger = table(warm, 4);
  check(pair && larger && pair != larger && larger == table(baseline, 4),
        "editing only Slots grows both objects without changing the adjusted ABI");
  if (larger && &target == &ast::x86_64_linux) {
    const auto& cpp = warm.get<pl::Tu>({peer}).object;
    check(cpp && pl::link_executable(std::array{*larger, *cpp}, "aliased-table").has_value(),
          "C++ supplies int ** and observes the resized C table through the same ABI");
  }
  edit(warm, "typedef int *Slots[0];\n");
  const auto& zero = warm.get<pl::TuFront>(tu);
  check(zero.has_errors() && !zero.messages.empty() && zero.messages.front().where.ends_with("alias.h:1:20") &&
        !warm.get<pl::Tu>({tu}).object, "a zero bound invalidates the alias before parameter adjustment");
  check(pair && table(warm, 2) == pair, "restoring Slots recovers the original storage and function");
}

// N3096 §§6.3.2.3p7, 6.5p6–7, 6.5.4 and [expr.reinterpret.cast]
// (#4317). Change a byte, then read the original object through its int lvalue.
void character_cast_edits(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr pl::TuId cpp{1}, caller{2};
  constexpr auto header = "/c23-bytes/store.h";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.target = &target;
    config.compatibility = mode;
    config.standard = ycxx::lex::SourceStandard::c23;
    session.set_source(tu, "/c23-bytes/patch.c",
        "int patch(int *p) { *p = 0;\n#include \"store.h\"\nreturn *p; }\n", "patch.o", {}, config);
    if (&target == &ast::x86_64_linux) {
      // Check the byte by its address. Either byte order gives a nonzero int.
      session.set_source(caller, "/c23-bytes/main.c",
          "int patch(int *p);\nint main(void) { int x = 7; int result = patch(&x);\n"
          "return !x || result != x || ((const unsigned char *)&x)[1] != 1; }\n", "main.o", {}, config);
    }
    config.standard = ycxx::lex::SourceStandard::cxx26;
    session.set_source(cpp, "/c23-bytes/patch.cpp",
        "extern \"C\" int patch(int *p) { *p = 0; *reinterpret_cast<unsigned char *>(p) = 1; return *p; }\n",
        "peer.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto lowered = [](pl::Session& session, pl::TuId id) {
    const auto& unit = session.get<pl::TuUnit>(id);
    if (unit.front_failed || unit.functions.size() != 1) return std::string{};
    const auto& value = session.get<pl::FunctionIr>({id, unit.functions.front().entity});
    if (!value.body || !ir::verify(*value.body) ||
        std::ranges::count(value.body->nodes, ir::Op::store, &ir::Node::op) < 2 ||
        std::ranges::count(value.body->nodes, ir::Op::load, &ir::Node::op) < 1) return std::string{};
    return pl::FunctionIr::show(value);
  };
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  constexpr auto first_byte = "*(unsigned char *)p = 1;\n";
  constexpr auto next_byte = "((unsigned char *)p)[1] = 1;\n";
  edit(warm, first_byte);
  const auto first = warm.get<pl::Tu>({tu}).object;
  const auto c = lowered(warm, tu);
  check(first && !c.empty() && c == lowered(warm, cpp),
        "explicit C and C++ character pointer casts share the byte store and typed reload");
  edit(warm, next_byte);
  edit(cold, next_byte);
  const auto second = warm.get<pl::Tu>({tu}).object;
  const auto moved = lowered(warm, tu);
  check(first && second && first != second && second == cold.get<pl::Tu>({tu}).object &&
        !moved.empty() && moved != c && moved == lowered(cold, tu),
        "moving the byte store in a header updates the resident IR and object like a cold build");
  if (second && &target == &ast::x86_64_linux) {
    const auto& main = warm.get<pl::Tu>({caller}).object;
    check(main && pl::link_executable(std::array{*second, *main}, "byte-alias").has_value(),
          "link a caller checking the modified byte, the typed reload and the caller's int");
  }
  for (const auto spelling : {"char", "signed char"}) {
    edit(warm, std::format("typedef {} Byte; ((Byte *)p)[1] = 1;\n", spelling));
    check(!lowered(warm, tu).empty() && warm.get<pl::Tu>({tu}).object.has_value(),
          "a typedef of either remaining C character type also admits representation access");
  }
  edit(warm, "unsigned char *bytes = p;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().where.contains("store.h:1:") &&
        !warm.get<pl::Tu>({tu}).object, "an implicit conversion in the header invalidates the byte store");
  edit(warm, first_byte);
  check(first && warm.get<pl::Tu>({tu}).object == first && lowered(warm, tu) == c,
        "restoring the explicit cast recovers the original IR and native object");
}

// N3096 §§6.3.2.1p3, 6.4.5, 6.5.2.1 and 6.7.10 (#4304).
// The tokens after the adjacent strings determine whether the initializer
// supplies the whole array or just one element.
void string_element_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/c23-string-element/bytes.h";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-string-element/read.c",
        "int read_byte(unsigned i) {\n#include \"bytes.h\"\nreturn bytes[0] + sizeof bytes;\n}\n",
        "read.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  const auto inspect = [&](pl::Session& session, const std::string& text, unsigned extent, bool whole)
      -> std::optional<ycxx::obj::object> {
    edit(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || !unit.variables.empty()) return std::nullopt;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto array = ast::array_of(in, target, ast::builtin(in, ast::Builtin::char_),
                                     ast::int_value(in, target, target.size_type, extent));
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 2 || slots[1].type != array || !in.ast.is<ast::LocalVar>(slots[1].decl))
      return std::nullopt;
    const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    if (!in.ast.is<ast::InitList>(init.id)) return std::nullopt;
    const auto list = in.ast.get<ast::InitList>(init.id);
    const auto elems = in.ast.children(list.elems);
    if (list.info.type != array || elems.size() != extent || in.ast.is<ast::Literal>(elems.front().id) != whole)
      return std::nullopt;
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!ir.body || !ycxx::ir::verify(*ir.body)) return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  const std::string whole = "char bytes[] = {\"a\" \"b\",};\n";
  const std::string indexed = "char bytes[] = {\"a\" \"b\"[i],};\n";
  const std::string mixed = "char bytes[] = {\"a\" \"b\"[i], 'b', 0};\n";
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = inspect(warm, whole, 3, true);
  const auto same_size = inspect(warm, mixed, 3, false);
  check(first && same_size && first != same_size,
        "an unchanged bound cannot hide the new runtime subscript in the first element");
  const auto one = inspect(warm, indexed, 1, false);
  check(one && one != same_size && one == inspect(cold, indexed, 1, false),
        "a single subscript supplies one byte without a terminator in both cold and resident output");
  const std::string broken = "char bytes[] = {\"a\" \"b\"[missing],};\n";
  edit(warm, broken);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() &&
        bad.messages.front().where.ends_with(std::format("bytes.h:1:{}", broken.find("missing") + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "an undeclared index diagnoses the header token and drops old output");
  check(first && inspect(warm, whole, 3, true) == first, "repair restores whole-string initialization");
}

// N3096 §§6.3.2.1, 6.5.2.1, 6.5.3.4, 6.7.6.2 and 6.7.10
// (#4287). Both the row stride and sizeof depend on the included declaration.
void matrix_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/c23-matrix/rows.h";
  constexpr auto mutable_rows =
      "unsigned long score(unsigned row) {\n#include \"rows.h\"\n"
      "  return matrix[row][1] + matrix[0][1] + sizeof matrix + sizeof matrix[0];\n}\n";
  const auto setup = [&](pl::Session& session, const char* body, bool cpp = false) {
    pp::Config config;
    config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, cpp ? "/c23-matrix/read.cpp" : "/c23-matrix/read.c",
                       cpp ? std::string("extern \"C\" ") + body : body, "read.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto inspect = [&](pl::Session& session, unsigned width, int last, bool inferred = false)
      -> std::optional<ycxx::obj::object> {
    const auto declaration = inferred ? std::format("typedef int Row[{}];\nRow matrix[]", width)
                                      : std::format("int matrix[2][{}]", width);
    edit(session, declaration + std::format(" = {{{{11}}, {{22, {}}}}};\n", last));
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || !unit.variables.empty() || unit.functions.size() != 1) return std::nullopt;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto row = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, width));
    const auto matrix = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, 2));
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 2 || slots[1].type != matrix || !in.ast.is<ast::LocalVar>(slots[1].decl))
      return std::nullopt;
    const auto init = in.ast.get<ast::LocalVar>(slots[1].decl).init;
    if (!in.ast.is<ast::InitList>(init.id)) return std::nullopt;
    const auto rows = in.ast.children(in.ast.get<ast::InitList>(init.id).elems);
    if (rows.size() != 2) return std::nullopt;
    for (unsigned i = 0; i < 2; ++i) {
      if (!in.ast.is<ast::InitList>(rows[i].id)) return std::nullopt;
      const auto list = in.ast.get<ast::InitList>(rows[i].id);
      const auto cells = in.ast.children(list.elems);
      if (list.info.type != row || cells.size() != width) return std::nullopt;
      for (unsigned j = 0; j < width; ++j) {
        const auto node = cells[j].id;
        if (j > i) {
          if (!in.ast.is<ast::ValueInit>(node) || in.ast.get<ast::ValueInit>(node).info.type != integer)
            return std::nullopt;
        } else {
          const int value = i == 0 ? 11 : j == 0 ? 22 : last;
          if (!in.ast.is<ast::Literal>(node) ||
              in.ast.get<ast::Literal>(node).value != ast::int_value(in, target, integer, value))
            return std::nullopt;
        }
      }
    }
    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ycxx::ir::verify(*lowered.body)) return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session warm, cold;
  setup(warm, mutable_rows);
  setup(cold, mutable_rows);
  const auto initial = inspect(warm, 3, 33);
  const auto changed = inspect(warm, 3, 47);
  check(initial && changed && initial != changed, "a second-row edit changes only the written cell in the nested lists");
  const auto wider = inspect(warm, 4, 47);
  check(wider && wider != changed && wider == inspect(cold, 4, 47),
        "growing the row adds a zero to each tail and matches cold indexed reads and sizes");
  const std::string excess = "int matrix[2][2] = {{11}, {22, 23, 47}};\n";
  edit(warm, excess);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() &&
        bad.messages.front().where.ends_with(std::format("rows.h:1:{}", excess.find("47") + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "the second row overflows despite space in the first row");
  check(initial && inspect(warm, 3, 33) == initial, "repair restores the original nested lists and object");
  // N3096 §§6.7.6.2, 6.7.8 and 6.7.10 (#4393). Only the added outer
  // dimension is inferred. The typedef fixes the stride of each row.
  check(changed && inspect(warm, 3, 47, true) == changed,
        "an inferred array of Row has the direct matrix type, cell lists and native accesses");
  pl::Session inferred_cold;
  setup(inferred_cold, mutable_rows);
  check(wider && inspect(warm, 4, 47, true) == wider && inspect(inferred_cold, 4, 47, true) == wider,
        "changing the typedef width updates both row tails and sizeof as in a cold build");
  const std::string composed = "Row matrix[] = {{11}, {22, 47}};\n";
  edit(warm, "typedef int Row[1];\n" + composed);
  const auto& short_row = warm.get<pl::TuFront>(tu);
  check(short_row.has_errors() && !short_row.messages.empty() &&
        short_row.messages.front().where.ends_with(std::format("rows.h:2:{}", composed.find("47") + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "a short typedef row diagnoses the excess cell despite the unknown outer bound");
  check(changed && inspect(warm, 3, 47, true) == changed, "restoring Row repairs the inferred matrix");
  // N3096 §6.7.10 (#4333). Keep both row boundaries explicit.
  const std::string leaves = " = {{{11,}, {}}, {{22}, {33}}};\n";
  edit(warm, "int matrix[2][3]" + leaves);
  check(initial && warm.get<pl::Tu>({tu}).object == initial,
        "bracing individual automatic cells preserves the nested array and row tails");

  // N3096 §§6.3.2.1, 6.5.2.1, 6.7.3, 6.7.6.2 and 6.7.10 (#4320).
  // Decay of the matrix and decay of a subscripted row both retain const.
  constexpr auto fixed =
      "#include \"rows.h\"\n"
      "int score(unsigned row) {\n"
      "  const int matrix[2][3] = {{11}, {22, 33}};\n"
      "  return sample(matrix) + first(matrix[row]);\n"
      "}\n";
  const auto qualified = [&](pl::Session& session) -> std::optional<ycxx::obj::object> {
    edit(session, "int sample(const int a[][3]);\nint first(const int a[3]);\n");
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || !unit.variables.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto element = ast::builtin(in, ast::Builtin::int_, ast::Cv::const_);
    const auto row = ast::array_of(in, target, element, ast::int_value(in, target, target.size_type, 3));
    const auto matrix = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, 2));
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 2 || slots[1].type != matrix) return std::nullopt;
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!ir.body || !ycxx::ir::verify(*ir.body) ||
        std::ranges::count(ir.body->nodes, ycxx::ir::Op::call, &ycxx::ir::Node::op) != 2) return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session fresh;
  setup(warm, fixed);
  setup(fresh, fixed);
  const auto original = qualified(warm);
  check(original && original == qualified(fresh),
        "the automatic const matrix supplies both qualified parameters in cold and resident objects");
  edit(warm, "int sample(int a[][3]);\nint first(const int a[3]);\n");
  const auto& loss = warm.get<pl::TuFront>(tu);
  check(loss.has_errors() && !loss.messages.empty() && loss.messages.front().where.ends_with("read.c:4:17") &&
        !warm.get<pl::Tu>({tu}).object, "dropping const in the header invalidates the matrix argument at the call");
  check(original && qualified(warm) == original, "restoring the qualified row parameter recovers native output");

  // N3096 §§6.3.2.1, 6.5.2.1, 6.5.6 and 6.7.6.1–2 (#4327).
  // Compare L1 element types, since local initialization policy differs by language.
  constexpr auto indirect =
      "int score(unsigned r, unsigned c) {\n#include \"rows.h\"\n"
      "  return q[r][c] + sizeof *q;\n}\n";
  const auto declarations = [](unsigned width, unsigned stride) {
    return std::format("int m[2][{}] = {{{{11}}, {{22, 33}}}}, (*q)[{}] = m;\n", width, stride);
  };
  const auto through_pointer = [&](pl::Session& session, unsigned width) -> std::optional<ycxx::obj::object> {
    edit(session, declarations(width, width));
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return std::nullopt;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto row = ast::array_of(in, target, integer, ast::int_value(in, target, target.size_type, width));
    const auto matrix = ast::array_of(in, target, row, ast::int_value(in, target, target.size_type, 2));
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 4 || slots[2].type != matrix || slots[3].type != ast::pointer_to(in, row))
      return std::nullopt;
    const auto& result = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!result.body || !ycxx::ir::verify(*result.body)) return std::nullopt;
    const auto& graph = *result.body;
    std::vector<ast::QualType> strides;
    for (const auto node : graph.nodes_of(ycxx::ir::BlockId{0}))
      if (graph.node(node).op == ycxx::ir::Op::ptr_add)
        strides.push_back(static_cast<ast::QualType>(graph.imms_of(node).front()));
    if (strides.size() < 2 || strides[strides.size() - 2] != row || strides.back() != integer) return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session cpp, baseline;
  setup(warm, indirect);
  setup(cpp, indirect, true);
  setup(baseline, indirect);
  const auto narrow = through_pointer(warm, 3);
  check(narrow && through_pointer(cpp, 3), "C and C++ index a complete row before stepping by a single int");
  const auto wide = through_pointer(warm, 4);
  check(narrow && wide && narrow != wide && wide == through_pointer(baseline, 4),
        "a header-only width edit updates the row pointer, stride and native object as in a cold build");
  const auto mismatch = declarations(4, 3);
  edit(warm, mismatch);
  const auto& wrong = warm.get<pl::TuFront>(tu);
  check(wrong.has_errors() && !wrong.messages.empty() &&
        wrong.messages.front().where.ends_with(std::format("rows.h:1:{}", mismatch.rfind('m') + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "a pointer to a shorter row rejects the matrix at its initializer");
  check(narrow && through_pointer(warm, 3) == narrow, "restoring both bounds recovers the original pointer access");

  // N3096 §§6.2.4, 6.7.3 and 6.7.10 (#4328). Byte elements make
  // each zero-filled row tail observable independently of endianness.
  namespace obj = ycxx::obj;
  using S = obj::standard_section;
  struct Storage {
    ast::Fp128 entity;
    obj::object object;
    bool operator==(const Storage&) const = default;
  };
  enum class Scope { block, internal, external };
  const auto stored = [&](pl::Session& session, const std::string& text, S kind, std::vector<std::uint8_t> bytes,
                          Scope scope = Scope::block)
      -> std::optional<Storage> {
    edit(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& native = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || !native || unit.functions.size() != 1 || unit.variables.size() != 1 ||
        !unit.functions.front().guards.empty()) return std::nullopt;
    const auto& variable = unit.variables.front();
    const auto entity = std::ranges::find(unit.entities, variable.entity, &pl::Entity::id);
    const bool file_scope = scope != Scope::block;
    const bool external = scope == Scope::external;
    // C++ static locals carry the guarded flag even when constant initialization needs no runtime guard.
    if (variable.dynamic || variable.guarded != (&session == &cpp && !file_scope) ||
        entity == unit.entities.end() || entity->name != "matrix" ||
        entity->local_function != (file_scope ? ast::EntityId::none : unit.functions.front().entity) ||
        (file_scope && entity->linkage != (external ? ast::Linkage::external : ast::Linkage::internal))) return std::nullopt;
    const auto expected = obj::section::standard(kind);
    const auto matches = std::ranges::count_if(native->symbols, [&](const auto& symbol) {
      if (!symbol.section || *symbol.section >= native->sections.size() || symbol.offset != 0 ||
          symbol.bind != (external ? obj::binding::global : obj::binding::local) || symbol.weak ||
          (external && symbol.name_view() != (target.object_format == ast::ObjectFormat::elf ? "matrix" : "_matrix")) ||
          (target.object_format == ast::ObjectFormat::elf && symbol.object_size != bytes.size())) return false;
      const auto& section = native->sections[*symbol.section];
      return section.segment == expected.segment && section.name == expected.name && section.relocs.empty() &&
          section.size() == bytes.size() && (kind == S::bss ? section.is_zerofill() : section.bytes == bytes);
    });
    if (matches != 1) return std::nullopt;
    return Storage{session.interners().entities.fp(variable.entity), *native};
  };
  setup(warm, mutable_rows);
  setup(cpp, mutable_rows, true);
  const std::string table = "static unsigned char matrix[2][3]";
  const auto partial = table + " = {{11}, {22, 30 + 3}};\n";
  const auto shorter = table + " = {{11, 12}};\n";
  const auto before = stored(warm, partial, S::data, {11, 0, 0, 22, 33, 0});
  check(before && stored(cpp, partial, S::data, {11, 0, 0, 22, 33, 0}),
        "C and C++ store the same two partially initialized rows without a dynamic guard");
  // N3096 §§6.7.3 and 6.7.8 (#4388). A block synonym preserves both
  // dimensions and the element qualification of the complete matrix.
  const std::string synonym =
      "typedef unsigned char Grid[2][3]; typedef const Grid View; typedef View Panel;\n"
      "static Panel matrix = {{11}, {22, 33}};\n";
  check(stored(warm, synonym, S::rodata, {11, 0, 0, 22, 33, 0}) &&
        stored(cpp, synonym, S::rodata, {11, 0, 0, 22, 33, 0}),
        "C and C++ preserve the read-only shape through successive block typedefs");
  const std::string panel =
      "typedef unsigned char Row[3]; typedef const Row Panel[2];\n"
      "static Panel matrix = {{11}, {22, 33}};\n";
  check(stored(warm, panel, S::rodata, {11, 0, 0, 22, 33, 0}) &&
        stored(cpp, panel, S::rodata, {11, 0, 0, 22, 33, 0}),
        "adding a dimension to a qualified row produces the same read-only block storage in C and C++");
  check(before && stored(warm, table + leaves, S::data, {11, 0, 0, 22, 33, 0}) == before &&
        stored(cpp, table + leaves, S::data, {11, 0, 0, 22, 33, 0}),
        "C and C++ scalar braces inside static rows produce the same bytes, including explicit empty cells");
  const auto after = stored(warm, shorter, S::data, {11, 12, 0, 0, 0, 0});
  pl::Session clean;
  setup(clean, mutable_rows);
  check(before && after && before->entity == after->entity && before->object != after->object &&
        after == stored(clean, shorter, S::data, {11, 12, 0, 0, 0, 0}),
        "omitting a row clears its old bytes while preserving local identity and matching cold storage");
  const auto zero = stored(warm, table + ";\n", S::bss, std::vector<std::uint8_t>(6));
  check(zero && zero == stored(warm, table + " = {};\n", S::bss, std::vector<std::uint8_t>(6)),
        "both default and empty initialization reserve six bytes of local zero storage");
  check(stored(warm, "static const unsigned char matrix[2][3] = {{11}, {22, 33}};\n",
               S::rodata, {11, 0, 0, 22, 33, 0}).has_value(), "const leaves select read-only matrix storage");
  const auto overflow = table + " = {{11}, {22, 33, 44, 55}};\n";
  edit(warm, overflow);
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && !invalid.messages.empty() &&
        invalid.messages.front().where.ends_with(std::format("rows.h:1:{}", overflow.find("55") + 1)) &&
        !warm.get<pl::Tu>({tu}).object, "the first excess element in the second static row invalidates the object");
  check(before && stored(warm, partial, S::data, {11, 0, 0, 22, 33, 0}) == before,
        "repair restores the original local matrix and its native bytes");

  // N3096 §§6.2.2, 6.2.7, 6.7.6.2, 6.7.10 and 6.9.2 (#4329).
  // The same bytes now belong to an internal file object. A width edit
  // moves row two even though neither initializer changes.
  constexpr auto reader = "#include \"rows.h\"\nint score(unsigned r) { return matrix[r][1]; }\n";
  setup(warm, reader);
  setup(cpp, "{\n#include \"rows.h\"\nint score(unsigned r) { return matrix[r][1]; }\n}\n", true);
  const auto writable = stored(warm, partial, S::data, {11, 0, 0, 22, 33, 0}, Scope::internal);
  check(writable && before && writable->entity != before->entity &&
        stored(cpp, partial, S::data, {11, 0, 0, 22, 33, 0}, Scope::internal),
        "file and block matrices have distinct identities and C and C++ agree on writable row layout");
  const auto tentative = stored(warm, table + ";\nextern unsigned char matrix[2][3];\n", S::bss,
                                std::vector<std::uint8_t>(6), Scope::internal);
  check(tentative && writable && tentative->entity == writable->entity,
        "a following extern inherits internal linkage and leaves one zero-filled tentative matrix");
  const auto named = [](unsigned width) {
    return std::format("typedef unsigned char Width[{}];\n"
                       "static const unsigned char matrix[2][sizeof(Width)] = {{{{11}}, {{22, 33}}}};\n", width);
  };
  const auto three = stored(warm, named(3), S::rodata, {11, 0, 0, 22, 33, 0}, Scope::internal);
  const auto four = stored(warm, named(4), S::rodata, {11, 0, 0, 0, 22, 33, 0, 0}, Scope::internal);
  pl::Session file_cold;
  setup(file_cold, reader);
  check(three && four && three->entity == four->entity && three->object != four->object &&
        four == stored(file_cold, named(4), S::rodata, {11, 0, 0, 0, 22, 33, 0, 0}, Scope::internal),
        "a typedef-only edit resizes the read-only rows and matches a cold object");
  const std::string conflict = "extern const unsigned char matrix[2][3];\n";
  edit(warm, named(4) + conflict);
  const auto& incompatible = warm.get<pl::TuFront>(tu);
  check(incompatible.has_errors() && incompatible.messages.size() == 1 &&
        incompatible.messages.front().where.ends_with(std::format("rows.h:3:{}", conflict.find("matrix") + 1)) &&
        incompatible.messages.front().notes.size() == 1 && incompatible.messages.front().notes.front().source &&
        incompatible.messages.front().notes.front().source->first.line == 2 && !warm.get<pl::Tu>({tu}).object,
        "incompatible row bounds diagnose the later extern and identify the earlier definition");
  check(three && stored(warm, named(3), S::rodata, {11, 0, 0, 22, 33, 0}, Scope::internal) == three,
        "repair restores the original read-only matrix identity and layout");

  // N3096 §§6.2.2, 6.2.7, 6.7.6.2 and 6.9.2 (#4359). Removing
  // static exports the same row layout, including for a const definition.
  for (const bool frozen : {false, true}) {
    const std::string element = frozen ? "const unsigned char" : "unsigned char";
    const auto declaration = element + " matrix[2][3]";
    const auto definition = declaration + " = {{11}, {22, 33}};\n";
    const auto kind = frozen ? S::rodata : S::data;
    const auto exported = stored(warm, definition, kind, {11, 0, 0, 22, 33, 0}, Scope::external);
    const auto expanded = element + " matrix[2][4] = {{11}, {22, 33}};\n";
    const auto resized = stored(warm, expanded, kind, {11, 0, 0, 0, 22, 33, 0, 0}, Scope::external);
    pl::Session external_cold;
    setup(external_cold, reader);
    check(exported && resized && exported->entity == resized->entity && exported->object != resized->object &&
          resized == stored(external_cold, expanded, kind, {11, 0, 0, 0, 22, 33, 0, 0}, Scope::external),
          "an external matrix width edit changes row stride and preserves identity as in a cold build");
    const auto redeclaration = "extern " + declaration + ";\n";
    edit(warm, expanded + redeclaration);
    const auto& wrong_width = warm.get<pl::TuFront>(tu);
    check(wrong_width.has_errors() && wrong_width.messages.size() == 1 &&
          wrong_width.messages.front().where.ends_with(std::format("rows.h:2:{}", redeclaration.find("matrix") + 1)) &&
          !warm.get<pl::Tu>({tu}).object, "a conflicting external row width invalidates the provider");
    check(exported && stored(warm, definition, kind, {11, 0, 0, 22, 33, 0}, Scope::external) == exported,
          "repair restores the external symbol, exact row bytes and reader");
    const auto rows = "typedef " + element + " Row[3];\nRow matrix[2] = {{11}, {22, 33}};\n" + redeclaration;
    const auto provider = stored(warm, rows, kind, {11, 0, 0, 22, 33, 0}, Scope::external);
    check(provider && provider == exported,
          "an added file dimension and a direct extern retain the original matrix identity and object");
    if (!provider || &target != &ast::x86_64_linux) continue;
    for (const bool cxx : {false, true}) {
      pl::Session consumer;
      pp::Config config;
      config.standard = cxx ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
      config.compatibility = mode;
      config.target = &target;
      const auto prototypes = redeclaration + "int score(unsigned);\n";
      const auto imports = cxx ? "extern \"C\" {\n" + prototypes + "}\n" : prototypes;
      consumer.set_source(tu, cxx ? "observe.cpp" : "observe.c",
          imports + "int main(void) { return matrix[0][0] != 11 || matrix[1][2] || score(1) != matrix[1][1]; }\n",
          "observe.o", {}, config);
      const auto& observer = consumer.get<pl::Tu>({tu}).object;
      check(observer && pl::link_executable(std::array{provider->object, *observer}, "rows").has_value(),
            "a separately compiled C or C++ observer links the matrix and its C reader");
    }
  }
}

// N3096 §§6.8.4.1, 6.8.6.4 and 6.9.1p12 (#4295, #4332, #4351). A live
// closing brace permits a discarded result. A written bare return is a constraint violation.
void if_completion_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto header = "/c23-completion/arms.h";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-completion/sign.c", "int sign(int x) {\n#include \"arms.h\"\n}\n",
                       "sign.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto image = [&](pl::Session& session, const std::string& text)
      -> std::optional<std::vector<std::uint8_t>> {
    edit(session, text);
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return std::nullopt;
    const auto& fn = unit.functions.front();
    auto& tree = session.interners().ast;
    const auto statements = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (statements.size() != 1 || !tree.is<ast::If>(statements.front().id)) return std::nullopt;
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!ir.body || !ycxx::ir::verify(*ir.body)) return std::nullopt;
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (!object) return std::nullopt;
    if (target.object_format != ast::ObjectFormat::elf) return ycxx::obj::macho::write_object(*object);
    auto bytes = ycxx::obj::elf::write_object(*object);
    if (!bytes) return std::nullopt;
    return std::move(*bytes);
  };
  const std::string initial = "if (x < 0) return -1; else return 1;\n";
  const std::string nested = "if (x < 0) { return -1; } else if (x == 0) return 0;";
  const auto repaired = nested + " else { return 1; }\n";
  pl::Session warm, cold;
  setup(warm);
  setup(cold);
  const auto first = image(warm, initial);
  check(first.has_value(), "two returning arms emit the written if without a trailing return");
  const auto live = image(warm, nested + "\n");
  check(live && live == image(cold, nested + "\n"),
        "a path past the final if compiles identically cold and resident without a synthetic AST return");
  const auto missing_value = [&](std::string_view where) {
    const auto& bad = warm.get<pl::TuFront>(tu);
    return bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with(where) &&
           bad.messages.front().text.contains("non-void C function") && !warm.get<pl::Tu>({tu}).object;
  };
  edit(warm, nested + "\nelse return;\n");
  check(missing_value("arms.h:2:12"), "a bare integer return diagnoses its semicolon and drops stale output");
  check(live && image(warm, nested + "\n") == live, "removing the invalid return restores the live end");
  const auto fixed = image(warm, repaired);
  pl::Session fresh;
  setup(fresh);
  check(fixed && first && fixed != first && fixed == image(fresh, repaired),
        "adding the final else changes the zero case and matches a cold object byte for byte");
  check(first && image(warm, initial) == first, "restoring the simple if restores the original object bytes");

  // [stmt.return] still applies to a C++ definition with C language linkage.
  // Inspect only the ABI type of the C return operand. No caller reads its value.
  namespace ir = ycxx::ir;
  pp::Config config;
  config.target = &target;
  config.compatibility = mode;
  const std::string body = "int *touch(int *p) { *p = 42; }\n";
  const auto inspect = [&](bool cpp) {
    config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    warm.set_source(tu, "/c23-completion/touch.c", cpp ? "extern \"C\" " + body : body, "touch.o", {}, config);
    const auto& unit = warm.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    const auto& lowered = warm.get<pl::FunctionIr>({tu, unit.functions.front().entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& graph = *lowered.body;
    const auto end = graph.terminator(ir::BlockId{0});
    if (cpp) return graph.node(end).op == ir::Op::unreachable;
    const auto args = graph.operands_of(end);
    auto& in = warm.interners();
    const auto pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::int_));
    return graph.node(end).op == ir::Op::ret && args.size() == 2 &&
           graph.value(args.front()).type == ir::Ty::state() && graph.value(args.back()).type == ir::Ty::of(pointer) &&
           std::ranges::any_of(graph.nodes_of(ir::BlockId{0}), [&](auto id) {
             return graph.node(id).op == ir::Op::store &&
                    graph.value(graph.operands_of(id)[1]).type == ir::Ty::of(pointer);
           });
  };
  check(inspect(true), "C++ fallthrough remains unreachable even with C linkage");
  check(inspect(false), "C retains the store and returns through the declared pointer ABI");
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(object.has_value(), "emit the C pointer-result function with a live end");
  warm.set_source(tu, "/c23-completion/touch.c", "int *touch(int *p) { *p = 42;\nreturn; }\n", "touch.o", {}, config);
  check(missing_value("touch.c:2:7"), "a bare pointer return also requires a value at its semicolon");
  check(inspect(false) && object && warm.get<pl::Tu>({tu}).object == object,
        "removing the bare return restores the pointer ABI and native object");
  if (object && &target == &ast::x86_64_linux) {
    constexpr pl::TuId peer{1};
    config.standard = ycxx::lex::SourceStandard::cxx26;
    warm.set_source(peer, "/c23-completion/use.cpp",
                    "extern \"C\" int *touch(int *);\nint main() { int n = 0; touch(&n); return n != 42; }\n",
                    "use.o", {}, config);
    const auto& caller = warm.get<pl::Tu>({peer}).object;
    check(caller && pl::link_executable(std::array{*object, *caller}, "live-end").has_value(),
          "link a C++ caller that discards the result and observes only the C store");
  }
}

// N3096 §§6.2.4 and 6.8.4.2. Entering the second case directly
// bypasses the declaration, but the static already exists.
void static_case_entry() {
  pl::Session session;
  source(session, "int f(int n) { switch(n) { case 1: static int x=7; x++; break; "
                  "case 2: return x; } return 0; }");
  const auto& unit = session.get<pl::TuUnit>(tu);
  check(!unit.front_failed && unit.variables.size() == 1 && unit.functions.size() == 1 &&
        session.get<pl::Tu>({tu}).object, "a jump across a static declaration still permits access to the object");
  if (unit.functions.size() != 1) return;
  const auto& lowered = session.get<pl::FunctionIr>({tu, unit.functions.front().entity});
  check(lowered.body && ycxx::ir::verify(*lowered.body), "verify both paths through the switch");
  source(session, "int f(int n) { switch(n) { case 1: static int x=7; int y=1; x+=y; break; "
                  "case 2: return x; } return 0; }");
  check(!session.get<pl::TuFront>(tu).has_errors() && session.get<pl::Tu>({tu}).object,
        "a case may skip initialization of an automatic local and still read the earlier static");

  // N3096 §§6.2.4 and 6.8.4.2 (#4099), [stmt.dcl]. Direct dispatch
  // stores 9 before reading x. Only fallthrough carries the result of make.
  namespace ir = ycxx::ir;
  const auto program = [](std::string_view declaration) {
    return std::format("int make(int); int select_value(int n) {{ switch (n) {{ case 1: {} "
                       "default: if (n != 1) x = 9; return x; }} return 0; }}\n", declaration);
  };
  const auto inspect = [](pl::Session& s, ir::Init fill) -> std::optional<ycxx::obj::object> {
    const auto& u = s.get<pl::TuUnit>(tu);
    if (u.front_failed || u.functions.size() != 1) return std::nullopt;
    const auto& result = s.get<pl::FunctionIr>({tu, u.functions.front().entity});
    if (!result.body || !ir::verify(*result.body)) return std::nullopt;
    const auto& graph = *result.body;
    const auto dispatch = graph.terminator(ir::BlockId{0});
    const auto edges = graph.succs_of(dispatch);
    if (graph.node(dispatch).op != ir::Op::cond_br || edges.size() != 2 ||
        std::ranges::count(graph.nodes, ir::Op::call, &ir::Node::op) != 1) return std::nullopt;
    const auto successors = [&](ir::BlockId block) { return graph.succs_of(graph.terminator(block)); };
    const auto initialized = edges[0].target;
    const auto otherwise = successors(edges[1].target);
    if (otherwise.size() != 1 || !std::ranges::any_of(graph.nodes_of(initialized), [&](auto id) {
          return graph.node(id).op == ir::Op::call;
        })) return std::nullopt;
    const auto bypass = otherwise.front().target;
    const auto fallthrough = successors(initialized);
    const auto direct = successors(bypass);
    if (bypass == initialized || fallthrough.size() != 1 || direct.size() != 1 ||
        fallthrough.front().target != direct.front().target) return std::nullopt;
    for (const auto id : graph.nodes_of(bypass)) {
      const auto& node = graph.node(id);
      if (node.op != ir::Op::obj__begin) continue;
      // The bypass marker controls C++ constant evaluation only.
      const bool marked = node.flags & ir::bit(ir::Flag::switch_bypassed_lifetime);
      if (marked != (fill == ir::Init::erroneous)) return std::nullopt;
      const auto& address = graph.value(graph.operands_of(id).back());
      if (address.param) return std::nullopt;
      const auto alloc = ir::NodeId(address.def);
      if (graph.node(alloc).op != ir::Op::alloc || graph.imms_of(alloc)[2] != std::to_underlying(fill))
        return std::nullopt;
      // Both allocations must describe x (slot 1 after parameter n).
      const auto& debug = s.get<pl::FunctionDebug>({tu, u.functions.front().entity});
      const auto x = std::ranges::find(debug.vars, ir::LocalId{1}, &ir::VarDebug::var);
      if (x == debug.vars.end() || x->nodes.size() != 2 || !std::ranges::contains(x->nodes, alloc) ||
          !std::ranges::any_of(graph.nodes_of(initialized), [&](auto n) {
            return graph.node(n).op == ir::Op::alloc && std::ranges::contains(x->nodes, n);
          })) return std::nullopt;
      return s.get<pl::Tu>({tu}).object;
    }
    return std::nullopt;
  };
  const auto initial = program("int x = make(17);");
  const auto changed = program("int x = make(23);");
  source(session, initial);
  const auto first = inspect(session, ir::Init::indeterminate);
  source(session, changed);
  const auto edited = inspect(session, ir::Init::indeterminate);
  pl::Session cold;
  source(cold, changed);
  check(first && edited && first != edited && edited == inspect(cold, ir::Init::indeterminate),
        "only the case path calls make and a C dispatch bypass retains indeterminate storage after an edit");
  const auto broken = program("int x = make(missing);");
  source(session, broken);
  const auto& error = session.get<pl::TuFront>(tu);
  check(error.has_errors() && !error.messages.empty() && error.messages.front().offset == broken.find("missing") &&
        !session.get<pl::Tu>({tu}).object, "a bypassable initializer is still checked at its written operand");
  source(session, initial);
  check(first && inspect(session, ir::Init::indeterminate) == first, "repair restores the fallthrough object");

  pp::Config cpp;
  cpp.target = &ast::x86_64_linux;
  cpp.standard = ycxx::lex::SourceStandard::cxx26;
  const auto control = [&](const std::string& body) {
    session.set_source(tu, "cases.cpp", "extern \"C\" { " + body + " }", "cases.o", {}, cpp);
  };
  control(program("int x; x = make(17);"));
  check(inspect(session, ir::Init::erroneous).has_value(),
        "C++ vacuous initialization uses the same dispatch path with erroneous storage");
  control(initial);
  check(session.get<pl::TuFront>(tu).has_errors() && !session.get<pl::Tu>({tu}).object,
        "C++ still rejects a jump across non-vacuous initialization");
}

// N3096 §§6.8.5p2 and 6.8.5.3 (#4279). The for scope limits the
// name's visibility, while the object retains static storage duration.
void resident_static_locals(bool loop) {
  constexpr pl::TuId right{1};
  constexpr auto header = "/c23-block/state.h";
  const std::string original = loop ?
      "static int *state(void) { int *result = 0; for (static int value=7; value; --value) "
      "{ if (value > 4) continue; result = &value; break; } return result; }\n" :
      "static int *state(void) { static int value=7; return &value; }\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.target = &ast::x86_64_linux;
    config.standard = ycxx::lex::SourceStandard::c23;
    for (const auto& [id, name] : std::array{std::pair{tu, "left"}, std::pair{right, "right"}})
      session.set_source(id, std::format("/c23-block/{}.c", name),
                         std::format("#include \"state.h\"\nint *{}(void) {{ return state(); }}\n", name),
                         std::format("{}.o", name), {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  const auto objects = [&](pl::Session& session) {
    return std::array{session.get<pl::Tu>({tu}).object, session.get<pl::Tu>({right}).object};
  };
  pl::Session warm;
  setup(warm);
  edit(warm, original);
  const auto first = objects(warm);
  const auto& a = warm.get<pl::TuUnit>(tu).variables;
  const auto& b = warm.get<pl::TuUnit>(right).variables;
  check(first[0] && first[1] && a.size() == 1 && b.size() == 1 && a[0].entity != b[0].entity,
        "the same header function owns separate static storage in its two translation units");
  const auto storage = [&](pl::TuId id, int expected) {
    const auto& unit = warm.get<pl::TuUnit>(id);
    if (unit.variables.size() != 1) return false;
    const auto& variable = unit.variables.front();
    const auto e = std::ranges::find(unit.entities, variable.entity, &pl::Entity::id);
    if (e == unit.entities.end() || variable.dynamic || variable.guarded || e->guard ||
        variable.init != ast::int_value(warm.interners(), ast::x86_64_linux, ast::Builtin::int_, expected))
      return false;
    const auto fn = std::ranges::find_if(unit.functions, [&](const auto& f) { return f.entity == e->local_function; });
    if (fn == unit.functions.end() || !fn->guards.empty()) return false;
    const auto& ir = warm.get<pl::FunctionIr>({id, fn->entity});
    return ir.body && ycxx::ir::verify(*ir.body) &&
           std::ranges::none_of(ir.body->nodes, [](const auto& node) { return node.op == ycxx::ir::Op::call; });
  };
  check(storage(tu, 7) && storage(right, 7), "both static definitions use the folded value without a guard call");
  auto changed = original;
  changed.replace(changed.find('7'), 1, "3 + 5");
  edit(warm, changed);
  const auto updated = objects(warm);
  check(storage(tu, 8) && storage(right, 8), "a header edit updates the constant in both static definitions");
  pl::Session cold;
  setup(cold);
  edit(cold, changed);
  check(updated[0] && updated[1] && updated[0] != first[0] && updated[1] != first[1] && updated == objects(cold),
        "a header initializer edit updates both native objects and matches cold compilation");
  auto broken = original;
  broken.replace(broken.find('7'), 1, "1 && (7 / 0)");
  edit(warm, broken);
  for (auto id : {tu, right}) {
    const auto& front = warm.get<pl::TuFront>(id);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("state.h:1:{}", broken.find('7') + 1)) &&
          front.messages.front().text.contains("division by zero") && !warm.get<pl::Tu>({id}).object,
          "the evaluated division in the header suppresses both prior objects");
  }
  edit(warm, original);
  check(objects(warm) == first, "repair restores both original objects");
}

// N3096 §§6.2.1, 6.8.5p2 and 6.8.5.3 (#4279). The typedef in
// clause 1 shadows the file alias in the condition, step and body only.
void for_typedef_scope() {
  pl::Session warm;
  const auto compile = [&](std::string_view start, std::string_view inner) {
    source(warm, std::format("typedef int Width; int measure(unsigned long n) {{ "
                             "for ({0}; n > sizeof({1}); n -= sizeof({1})) {{ "
                             "{1} k = n; if (k == 3) break; }} return sizeof(Width); }}", start, inner));
    const auto& unit = warm.get<pl::TuUnit>(tu);
    check(!unit.front_failed && unit.variables.empty() && unit.functions.size() == 1,
          "a for typedef introduces a type without static storage");
    return warm.get<pl::Tu>({tu}).object;
  };
  const auto direct = compile("", "unsigned char");
  const auto alias = compile("typedef unsigned char Width", "Width");
  check(direct && direct == alias, "the loop uses the byte type and the return uses the outer int type");
}

// N3096 §§6.2.2, 6.7.4 and 6.9 (#3610), adapted from aff0e7a03.
// Each inclusion defines a distinct internal helper, even under identical spelling.
void internal_inline_edits(ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  constexpr pl::TuId north{0}, south{1}, reader{2};
  constexpr auto header = "/c23-inline/local-helper.h";
  const auto install = [&](pl::Session& session, pl::TuId id, std::string path, std::string text) {
    pp::Config config;
    config.standard = id == reader ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    config.compatibility = mode;
    session.set_source(id, path, std::move(text), path + ".o", {}, config);
  };
  const auto edit = [&](pl::Session& session, int value) {
    install(session, north, "/c23-inline/north.c", std::format("#define STEP {}\n#include \"local-helper.h\"\n"
        "int north_step(void) {{ return local_step(); }}\n", value));
  };
  const auto roots = [&](pl::Session& session, int value) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::string("inline static inline int local_step(void) { return STEP; }\n"));
    edit(session, value);
    install(session, south, "/c23-inline/south.c",
        "#define STEP 43\n#include \"local-helper.h\"\nint south_step(void) { return local_step(); }\n");
    install(session, reader, "/c23-inline/reader.cpp",
        "extern \"C\" { int north_step(void); int south_step(void); }\n"
        "int main() { return north_step() + south_step() + 1; }\n");
  };
  const auto identity = [](pl::Session& session, pl::TuId id) {
    const auto& unit = session.get<pl::TuUnit>(id);
    const auto helper = std::ranges::find(unit.entities, std::string_view("local_step"), &pl::Entity::name);
    if (unit.front_failed || helper == unit.entities.end() || helper->linkage != ast::Linkage::internal)
      return ast::EntityId::none;
    return helper->id;
  };
  const auto image = [&](pl::Session& session) -> std::optional<std::vector<std::uint8_t>> {
    std::vector<obj::object> objects;
    for (auto id : {north, south, reader}) {
      const auto& native = session.get<pl::Tu>({id});
      if (!native.object || !native.errors.empty()) return std::nullopt;
      if (id != reader) {
        const auto& symbols = native.object->symbols;
        const auto helper = std::ranges::find(symbols, std::string_view("local_step"), &obj::symbol::name_view);
        if (helper == symbols.end() || helper->bind != obj::binding::local || helper->weak || !helper->defined() ||
            std::ranges::count(symbols, std::string_view("local_step"), &obj::symbol::name_view) != 1)
          return std::nullopt;
      }
      objects.push_back(*native.object);
    }
    auto linked = pl::link_executable(objects, "internal-inline");
    if (!linked) return std::nullopt;
    return std::move(*linked);
  };
  pl::Session warm, cold;
  roots(warm, 17);
  const auto first = image(warm);
  const auto a = identity(warm, north), b = identity(warm, south);
  const auto untouched = warm.get<pl::Tu>({south}).object;
  check(first && a != ast::EntityId::none && b != ast::EntityId::none && a != b,
        "two internal inline definitions link with a C++ consumer as distinct local symbols");
  edit(warm, 19);
  const auto changed = image(warm);
  roots(cold, 19);
  check(first && changed && changed != first && changed == image(cold) &&
        identity(warm, north) == a && identity(warm, south) == b && warm.get<pl::Tu>({south}).object == untouched,
        "the body edit changes the image, preserves both identities and leaves the sibling object untouched");
  edit(warm, 17);
  check(first && image(warm) == first, "restoring the original body restores the linked image");

  // #3645, adapt 722476a11. The attribute remains source metadata.
  // Both C callers retain distinct ordinary local helpers for the C++ consumer.
  const std::string macro =
      "#define FAST __inline__ __attribute__((__always_inline__))\n"
      "static FAST int local_step(void) { return STEP; }\n";
  const std::string spelled = "static inline __attribute__((always_inline())) int local_step(void) { return STEP; }\n";
  const std::string invalid = "static inline __attribute__((always_inline(7))) int local_step(void) { return STEP; }\n";
  for (const auto& text : {macro, spelled, invalid, macro}) {
    pl::Session fresh;
    roots(fresh, 17);
    for (auto* session : {&warm, &fresh}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      if (text == invalid) {
        for (auto id : {north, south}) {
          const auto& front = session->get<pl::TuFront>(id);
          check(front.has_errors() && front.messages.size() == 1 &&
                front.messages.front().where.ends_with(std::format("local-helper.h:1:{}", text.find('7') + 1)) &&
                front.messages.front().text == "the GNU C always_inline attribute takes no arguments" &&
                !session->get<pl::Tu>({id}).object,
                "an argument error identifies the header token and suppresses both stale objects");
        }
      } else {
        check(first && image(*session) == first,
              "the GNU prefix preserves local non-weak symbols and the linked mixed-language image");
      }
    }
    if (text != invalid)
      check(identity(warm, north) == a && identity(warm, south) == b,
            "changing or restoring the prefix preserves both internal function identities");
  }

  constexpr pl::TuId probe{3}, provider{4};
  constexpr auto path = "/c23-inline/missing.c";
  const std::string declaration = "static inline int absent_step(void);\n";
  install(warm, probe, path, declaration);
  const auto& unused = warm.get<pl::Tu>({probe});
  check(unused.object && unused.errors.empty() && unused.object->symbols.empty(),
        "an unused internal inline declaration emits no native symbols");
  install(warm, provider, "/c23-inline/provider.c", "int absent_step(void) { return 17; }\n");
  check(warm.get<pl::Tu>({provider}).object.has_value(), "compile the separate external provider");
  const auto call = declaration + "int route_missing(void) { return absent_step(); }\n";
  install(warm, probe, path, call);
  const auto& bad = warm.get<pl::TuFront>(probe);
  check(bad.has_errors() && bad.messages.size() == 1 && bad.messages.front().where.ends_with("missing.c:2:34") &&
        bad.messages.front().notes.size() == 1 && bad.messages.front().notes.front().source &&
        bad.messages.front().notes.front().source->first.line == 1 &&
        bad.messages.front().notes.front().source->first.column == 19 && !warm.get<pl::Tu>({probe}).object,
        "an external provider cannot satisfy the call to an undefined internal function");
  install(warm, probe, path, call + "extern inline int absent_step(void) { return 25; }\n");
  const auto& repaired = warm.get<pl::Tu>({probe}).object;
  check(repaired && std::ranges::any_of(repaired->symbols, [](const auto& symbol) {
    return symbol.name_view() == "absent_step" && symbol.defined() && symbol.bind == obj::binding::local && !symbol.weak;
  }), "a later extern inline definition inherits internal linkage and repairs the caller");
}

// [stmt.dcl], [dcl.inline] and Itanium C++ ABI §§5.1.6 and 5.2.
// A C++ function with C linkage still has C++ local initialization.
void cpp_static_local_controls() {
  namespace obj = ycxx::obj;
  pl::Session session;
  pp::Config config;
  config.target = &ast::x86_64_linux;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  session.set_source(tu, "blocks.cpp",
      "extern \"C\" int bump(int seed) { static int count=seed; { static int count; ++count; } return ++count; }\n"
      "inline int *state() { static int value=7; return &value; }\n"
      "int *use() { return state(); }\n", "blocks.o", {}, config);
  const auto& native = session.get<pl::Tu>({tu}).object;
  check(native.has_value(), "emit dynamic, shadowed and inline C++ statics");
  if (!native) return;
  const auto symbol = [&](std::string_view name, obj::binding binding, bool weak = false) {
    return std::ranges::any_of(native->symbols, [&](const auto& s) {
      return s.defined() && s.name_view() == name && s.bind == binding && s.weak == weak;
    });
  };
  check(symbol("_ZZ4bumpE5count", obj::binding::local) && symbol("_ZZ4bumpE5count_0", obj::binding::local) &&
        symbol("_ZGVZ4bumpE5count", obj::binding::local), "a C++ dynamic static keeps its guard and local discriminator");
  check(symbol("_ZZ5statevE5value", obj::binding::global, true), "inline C++ statics retain weak linkage");
}

void static_short_array_tentatives(const ast::Target& target, ast::Compatibility mode) {
  namespace obj = ycxx::obj;
  // Internal tentatives need a complete type at the declaration and produce one
  // zero-initialized definition (N3096 §6.9.2p2–3, N3220 §6.9.3p2–3).
  constexpr pl::TuId primary{0}, sibling{1}, entry{2};
  constexpr auto file = "/c23-static-array/first.c";
  constexpr auto peer_file = "/c23-static-array/second.c";
  const std::string aliases = "typedef unsigned short StorageWord;\ntypedef StorageWord Slot;\n";
  const std::string original = aliases + "static const unsigned short held[256];\nstatic const Slot held[0400];\n";
  const std::string edited = aliases + "static const Slot held[7];\nstatic const unsigned short held[07];\n";
  const std::string conflicting = original + "static const Slot held[257];\n";
  constexpr std::string_view incomplete = "static const unsigned short held[];\n";
  constexpr std::string_view zero = "static const unsigned short held[0];\n";
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const bool amd64 = elf && target.architecture == ast::Architecture::x86_64;
  const auto& element_layout = target[ast::Builtin::unsigned_short];
  const auto install = [&](pl::Session& session, pl::TuId unit, std::string_view path, std::string_view text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(unit, std::string(path), std::string(text), std::string(path) + ".o", {}, std::move(config));
  };
  const auto storage_matches = [&](const obj::object& object, std::uint64_t count) {
    if (object.symbols.size() != 1) return false;
    const auto& symbol = object.symbols.front();
    if (!symbol.section || *symbol.section >= object.sections.size()) return false;
    const auto& section = object.sections[*symbol.section];
    const auto size = count * element_layout.size;
    const auto minimum_align = amd64 && size >= 16 ? 16u : element_layout.align;
    return symbol.name_view() == (elf ? "held" : "_held") && symbol.bind == obj::binding::local &&
        !symbol.weak && symbol.offset == 0 &&
        section.segment == "__TEXT" && section.name == "__const" && !section.is_zerofill() &&
        section.bytes.size() == size && section.relocs.empty() &&
        section.align_log2 >= std::countr_zero(std::bit_ceil(minimum_align)) &&
        std::ranges::all_of(section.bytes, [](std::uint8_t byte) { return byte == 0; });
  };
  struct Snapshot {
    ast::Fp128 entity, type;
    std::uint32_t first_site;
    obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, pl::TuId unit, std::string_view text, std::uint64_t count)
      -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(unit);
    const auto& native = session.get<pl::Tu>({unit});
    // Ordinary ELF imports preserve the section extent. The symbol size is a writer input (#422).
    if (sema.has_errors() || sema.unit.variables.size() != 1 || !native.errors.empty() || !native.object ||
        !storage_matches(*native.object, count) ||
        (elf && native.object->symbols.front().object_size != count * element_layout.size)) return std::nullopt;
    const auto& variable = sema.unit.variables.front();
    const auto entity = std::ranges::find(sema.unit.entities, variable.entity, &pl::Entity::id);
    if (entity == sema.unit.entities.end() || entity->name != "held" ||
        entity->lang != ast::LangLinkage::c || entity->linkage != ast::Linkage::internal ||
        variable.init != ast::ConstId::none || variable.dynamic || variable.guarded || !variable.at) return std::nullopt;
    const auto first = session.byte_offset(unit, *variable.at);
    const auto anchor = std::ranges::find_if(sema.declared, [&](const auto& declaration) {
      return declaration.first == variable.entity;
    });
    if (first != text.find("held") || anchor == sema.declared.end() ||
        session.byte_offset(unit, anchor->second) != first) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(entity->type);
    if (!in.types.is<ast::TArray>(type) || !in.same_type(type, variable.type)) return std::nullopt;
    const auto array = in.types.get<ast::TArray>(type);
    if (array.elem != ast::with_cv(ast::builtin(in, ast::Builtin::unsigned_short), ast::Cv::const_) ||
        array.bound == ast::ConstId::none || ast::int_bits(in, array.bound) != ast::Bits128{count, 0}) return std::nullopt;
    return Snapshot{in.entities.fp(entity->id), in.types.fp(type), first, *native.object};
  };

  pl::Session warm;
  install(warm, primary, file, original);
  install(warm, sibling, peer_file, original);
  const auto first = inspect(warm, primary, original, 256);
  const auto other = inspect(warm, sibling, original, 256);
  check(first && other && first->entity != other->entity && first->type == other->type,
        "compatible tentative repeats emit one local const array per translation unit");
  if (first) {
    const auto decode = [&]() -> std::expected<obj::object, std::string> {
      if (!elf) return obj::macho::read_object(obj::macho::write_object(first->object), first->object.name);
      const auto bytes = obj::elf::write_object(first->object);
      if (!bytes) return std::unexpected(bytes.error());
      return obj::elf::read_object(*bytes, first->object.name);
    };
    const auto decoded = decode();
    check(decoded && storage_matches(*decoded, 256),
          "the serialized object retains its local read-only zero bytes and minimum target alignment");
  }
  if (amd64 && first && other) {
    install(warm, entry, "/c23-static-array/main.c", "int main(void) { return 37; }\n");
    const auto& main_object = warm.get<pl::Tu>({entry}).object;
    check(main_object && pl::link_executable(std::array{first->object, other->object, *main_object},
                                             "internal-array-tentatives").has_value(),
          "two same-spelled local tables link together without symbol collision");
  }

  install(warm, primary, file, edited);
  const auto updated = inspect(warm, primary, edited, 7);
  pl::Session cold;
  install(cold, primary, file, edited);
  check(first && other && updated && updated->entity == first->entity && updated->type != first->type &&
        updated->object != first->object && updated == inspect(cold, primary, edited, 7) &&
        inspect(warm, sibling, original, 256) == other,
        "a bound edit preserves local identity, changes extent and leaves the sibling unit untouched");

  const auto rejects = [&](std::string_view input, std::size_t offset, std::string_view reason,
                           std::optional<std::uint32_t> earlier_line = std::nullopt) {
    install(warm, primary, file, input);
    const auto& front = warm.get<pl::TuFront>(primary);
    if (!front.has_errors() || front.messages.size() != 1 || warm.get<pl::Tu>({primary}).object) return false;
    const auto& message = front.messages.front();
    if (message.text != reason || message.offset != offset) return false;
    return !earlier_line || (message.notes.size() == 1 && message.notes.front().source &&
        message.notes.front().source->file == file && message.notes.front().source->first.line == *earlier_line &&
        message.notes.front().source->first.column == std::string_view("static const unsigned short ").size() + 1);
  };
  check(rejects(conflicting, conflicting.rfind("held"), "incompatible declarations of C object", 3),
        "an incompatible fixed bound points to the conflicting and first declarations");
  const auto unqualified = original + "static unsigned short held[256];\n";
  check(rejects(unqualified, unqualified.rfind("held"), "incompatible declarations of C object", 3),
        "losing element qualification cites both declarations");
  check(rejects(zero, zero.find('0'), "a C array bound must be positive"),
        "an explicit zero bound is diagnosed at the written extent");
  constexpr auto needs_complete = "C static array tentative definition requires a complete type";
  constexpr std::string_view incomplete_bool = "static bool held[];\n";
  check(rejects(incomplete_bool, incomplete_bool.find('['), needs_complete),
        "a writable internal tentative array also requires a complete type at its declaration");
  check(rejects(incomplete, incomplete.find('['), needs_complete) &&
        rejects(std::string(incomplete) + "static const unsigned short held[7];\n",
                incomplete.find('['), needs_complete),
        "an incomplete internal tentative array cannot acquire a default or later extent");
  const auto complete_then_omitted = "static const unsigned short held[7];\n" + std::string(incomplete);
  install(warm, primary, file, complete_then_omitted);
  const auto composite = inspect(warm, primary, complete_then_omitted, 7);
  check(composite && updated && composite->entity == updated->entity && composite->type == updated->type &&
        composite->object == updated->object, "an omitted bound retains the prior extent and read-only zero bytes");

  install(warm, primary, file, aliases);
  const auto& removed = warm.get<pl::Tu>({primary});
  check(removed.object && removed.errors.empty() && removed.object->symbols.empty() &&
        other && inspect(warm, sibling, original, 256) == other,
        "removing a tentative array removes only that unit's native symbol");
  install(warm, primary, file, original);
  check(first && inspect(warm, primary, original, 256) == first,
        "repair restores the original local array, first site and zero bytes");
}

void static_table_initializers(const ast::Target& target, ast::Compatibility mode, ast::Builtin kind) {
  namespace obj = ycxx::obj;
  constexpr pl::TuId first{0}, second{1};
  constexpr auto left = "/c23-static-initializer/left.c";
  constexpr auto right = "/c23-static-initializer/right.c";
  constexpr auto header_path = "/c23-static-initializer/payload.h";
  const bool byte = kind == ast::Builtin::unsigned_char;
  const std::string spelling = byte ? "unsigned char" : "unsigned short";
  const std::string aliases = "typedef " + spelling + " Code;\ntypedef Code Slot;\n";
  const auto declarations = [&](unsigned extent, bool definition_first) {
    const auto tentative = std::format("static const Slot table[{}];\n", extent);
    const auto definition = std::format("static const {} table[{}] = {{ PAYLOAD }};\n",
                                        definition_first ? "Slot" : spelling, extent);
    return definition_first ? "\n" + aliases + definition + tentative : aliases + tentative + definition + tentative;
  };
  const auto count = byte ? 19u : 8u;
  const auto original = declarations(count, false);
  const auto reversed = declarations(count, true);
  const auto partial = byte ? "255U, 256, -1, +17L, 0x182U, -18446744073709551615ULL,"
                            : "-1, -1U, +0x10001UL, -18446744073709551615ULL, 0x1234, 65536,";
  const auto precise = byte ? "255, 0, 255, 17, 130, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0"
                            : "65535U, 65535, 1, +1LL, 0x1234, 0, 0, 0";
  const auto changed = byte ? "255U, 256, -1, +17L, 0x183U, -18446744073709551615ULL,"
                            : "-1U, +2UL, -18446744073709551615ULL";
  using Elements = std::vector<std::uint16_t>;
  auto expected = byte ? Elements{255, 0, 255, 17, 130, 1} : Elements{65535, 65535, 1, 1, 0x1234};
  auto changed_values = byte ? Elements{255, 0, 255, 17, 131, 1} : Elements{65535, 2, 1};
  expected.resize(count);
  changed_values.resize(count);
  const Elements zeros(count);
  const bool elf = target.object_format == ast::ObjectFormat::elf;
  const bool amd64 = elf && target.architecture == ast::Architecture::x86_64;
  const auto install = [&](pl::Session& session, pl::TuId unit, std::string_view path, std::string text,
                           ycxx::lex::SourceStandard standard = ycxx::lex::SourceStandard::c23) {
    pp::Config config;
    config.standard = standard;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(unit, std::string(path), std::move(text), std::string(path) + ".o", {}, std::move(config));
  };
  const auto root = [](std::string_view values) {
    return std::format("#define PAYLOAD {}\n#include \"payload.h\"\n", values);
  };
  const auto header = [&](pl::Session& session, const std::string& contents) {
    session.db().set<pp::FileContent>(pp::path_id(header_path), contents);
  };
  const auto bytes_match = [&](const obj::object& object, const Elements& words) {
    if (object.symbols.size() != 1) return false;
    const auto& symbol = object.symbols.front();
    if (!symbol.section || *symbol.section >= object.sections.size()) return false;
    const auto& section = object.sections[*symbol.section];
    // All three selected ABIs are little-endian with two-byte unsigned short.
    std::vector<std::uint8_t> bytes;
    for (const auto word : words) {
      bytes.push_back(static_cast<std::uint8_t>(word));
      if (!byte) bytes.push_back(static_cast<std::uint8_t>(word >> 8));
    }
    return symbol.name_view() == (elf ? "table" : "_table") && symbol.bind == obj::binding::local &&
        !symbol.weak && symbol.offset == 0 &&
        section.segment == "__TEXT" && section.name == "__const" && !section.is_zerofill() &&
        section.bytes == bytes && section.relocs.empty() &&
        section.align_log2 == (amd64 && bytes.size() >= 16 ? 4 : byte ? 0 : 1);
  };
  struct Snapshot {
    ast::Fp128 entity, value;
    std::uint32_t first_site, definition_site;
    obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, pl::TuId unit, std::string_view text, const Elements& words)
      -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(unit);
    const auto& native = session.get<pl::Tu>({unit});
    // Ordinary ELF imports preserve the section extent. The symbol size is a writer input (#422).
    if (sema.has_errors() || sema.unit.variables.size() != 1 || !native.errors.empty() || !native.object ||
        !bytes_match(*native.object, words) ||
        (elf && native.object->symbols.front().object_size != words.size() * target[kind].size))
      return std::nullopt;
    const auto& variable = sema.unit.variables.front();
    const auto entity = std::ranges::find(sema.unit.entities, variable.entity, &pl::Entity::id);
    if (entity == sema.unit.entities.end() || entity->name != "table" || entity->lang != ast::LangLinkage::c ||
        entity->linkage != ast::Linkage::internal || !variable.at || variable.align != 0 || variable.init == ast::ConstId::none)
      return std::nullopt;
    const auto found = std::ranges::find_if(sema.declared, [&](const auto& symbol) {
      return symbol.first == variable.entity;
    });
    if (found == sema.declared.end()) return std::nullopt;
    const auto first_site = session.byte_offset(unit, found->second);
    const auto definition_site = session.byte_offset(unit, *variable.at);
    if (first_site != text.find("table") || definition_site != text.rfind("table", text.find(" = {"))) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(entity->type);
    if (!in.types.is<ast::TArray>(type) || !in.same_type(type, variable.type) ||
        !in.values.is<ast::VAggregate>(variable.init)) return std::nullopt;
    const auto array = in.types.get<ast::TArray>(type);
    const auto value = in.values.get<ast::VAggregate>(variable.init);
    ycxx::sema::Types types(in, target);
    ycxx::sema::Values values(in, types);
    const auto element_type = types.builtin(kind);
    if (value.type != type || array.elem != ast::with_cv(element_type, ast::Cv::const_) ||
        array.bound == ast::ConstId::none || ast::int_bits(in, array.bound) != ast::Bits128{words.size(), 0} ||
        in.seqs.size(value.elems) != words.size()) return std::nullopt;
    for (std::uint32_t i = 0; i != words.size(); ++i) {
      const auto element = in.seqs.at(value.elems, i);
      if (element == ast::ConstId::none || !in.values.is<ast::VInt>(element)) return std::nullopt;
      const auto integer = in.values.get<ast::VInt>(element);
      if (integer.type != element_type || ast::int_bits(in, element) != ast::Bits128{words[i], 0})
        return std::nullopt;
    }
    // #3939. Omitted elements must intern identically to explicit zeroes.
    std::vector<ast::ConstId> elements;
    elements.reserve(words.size());
    for (const auto word : words) elements.push_back(values.integer(element_type, word));
    if (variable.init != values.aggregate(type, elements)) return std::nullopt;
    return Snapshot{in.entities.fp(variable.entity), in.values.fp(variable.init), first_site, definition_site, *native.object};
  };

  pl::Session warm;
  header(warm, original);
  install(warm, first, left, root(partial));
  install(warm, second, right, root(partial));
  const auto initial = inspect(warm, first, original, expected);
  const auto sibling = inspect(warm, second, original, expected);
  check(initial && sibling && initial->entity != sibling->entity && initial->value == sibling->value,
        "two roots retain separate internal objects while sharing the complete typed aggregate");
  if (initial) {
    const auto decode = [&]() -> std::expected<obj::object, std::string> {
      if (!elf) return obj::macho::read_object(obj::macho::write_object(initial->object), initial->object.name);
      const auto bytes = obj::elf::write_object(initial->object);
      if (!bytes) return std::unexpected(bytes.error());
      return obj::elf::read_object(*bytes, initial->object.name);
    };
    const auto decoded = decode();
    check(decoded && bytes_match(*decoded, expected), "the object writer preserves the local read-only aggregate bytes");
  }
  install(warm, first, left, root(precise));
  check(initial && inspect(warm, first, original, expected) == initial,
        "an explicit zero tail and differently typed spellings normalize to the same aggregate");

  install(warm, first, left, root(changed));
  const auto edited = inspect(warm, first, original, changed_values);
  pl::Session cold;
  header(cold, original);
  install(cold, first, left, root(changed));
  check(initial && edited && edited->entity == initial->entity && edited->value != initial->value &&
        edited->object != initial->object && edited == inspect(cold, first, original, changed_values) &&
        sibling && inspect(warm, second, original, expected) == sibling,
        "an edited initializer recomputes the entire zero tail and leaves another root unchanged");

  header(warm, reversed);
  const auto reordered = inspect(warm, first, reversed, changed_values);
  header(cold, reversed);
  check(edited && reordered && reordered->entity == edited->entity && reordered->value == edited->value &&
        reordered->object == edited->object && reordered->definition_site != edited->definition_site &&
        reordered->first_site == reordered->definition_site && reordered == inspect(cold, first, reversed, changed_values),
        "putting the definition before the tentative keeps storage and selects the moved definition site");

  if (byte) {
    // AMD64 psABI §3.1.2 applies at 16 bytes. Both Arm targets retain
    // the natural byte alignment, as does AMD64 below the threshold.
    for (const auto extent : {16u, 15u, 11u}) {
      const auto smaller = declarations(extent, true);
      auto words = changed_values;
      words.resize(extent);
      header(warm, smaller);
      const auto resized = inspect(warm, first, smaller, words);
      pl::Session fresh;
      header(fresh, smaller);
      install(fresh, first, left, root(changed));
      check(reordered && resized && resized->entity == reordered->entity && resized->value != reordered->value &&
            resized == inspect(fresh, first, smaller, words),
            "a bound edit recomputes the full aggregate and target alignment in a resident session");
    }
  }

  header(warm, original);
  install(warm, first, left, root("0"));
  const auto zero_value = inspect(warm, first, original, zeros);
  check(initial && zero_value && zero_value->entity == initial->entity &&
        zero_value->definition_site == initial->definition_site,
        "an explicit all-zero list keeps its distinct definition site and full aggregate");

  const auto only_tentative = aliases + std::format("static const {} table[{}];\nstatic const Slot table[{}];\n",
                                                    spelling, count, count);
  header(warm, only_tentative);
  const auto& tentative = warm.get<pl::TuSema>(first);
  const auto& native = warm.get<pl::Tu>({first});
  check(initial && !tentative.has_errors() && tentative.unit.variables.size() == 1 &&
        warm.interners().entities.fp(tentative.unit.variables.front().entity) == initial->entity &&
        tentative.unit.variables.front().init == ast::ConstId::none && tentative.unit.variables.front().at &&
        warm.byte_offset(first, *tentative.unit.variables.front().at) == only_tentative.find("table") &&
        native.object && native.errors.empty() && bytes_match(*native.object, zeros),
        "removing the initializer leaves one tentative definition at the first name with zero bytes");
  header(warm, original);

  const auto rejects = [&](std::string_view text, std::size_t offset, std::string_view reason,
                           unsigned earlier_line = 0, unsigned earlier_column = 0) {
    install(warm, first, left, std::string(text));
    const auto& front = warm.get<pl::TuFront>(first);
    if (!front.has_errors() || front.messages.size() != 1 || warm.get<pl::Tu>({first}).object) return false;
    const auto& message = front.messages.front();
    return message.text == reason && message.offset == offset &&
        (earlier_line == 0 || (message.notes.size() == 1 && message.notes.front().source &&
            message.notes.front().source->file == left && message.notes.front().source->first.line == earlier_line &&
            message.notes.front().source->first.column == earlier_column));
  };
  const auto declarator = "static const " + spelling + " table";
  const auto array_failure = [&](std::string_view suffix, std::string_view token, std::string_view reason) {
    return rejects(declarator + std::string(suffix), declarator.size() + suffix.find(token), reason);
  };
  check(array_failure("[2] = {1, 2, -3};\n", "-3", "excess elements in C array initializer"),
        "report the sign of the first excess initializer");
  check(array_failure("[2] = {1,,2};\n", ",2", "expected a C array initializer element") &&
        array_failure("[2] = {1 2};\n", "2}", "expected ',' or '}' after C array initializer element"),
        "diagnose malformed separators at the unexpected token");
  const auto inferred = declarator + "[] = {17};\n";
  install(warm, first, left, inferred);
  check(inspect(warm, first, inferred, Elements{17}).has_value(),
        "an initialized internal array infers its one-element bound and read-only storage");
  // N3096 §§6.6 and 6.7.10 (#4310). Rewinding the cursor does not
  // shrink an unknown bound. A designator may also revisit a full array.
  const auto overridden = declarator + "[1] = {1, [0] = 7};\n";
  install(warm, first, left, overridden);
  check(inspect(warm, first, overridden, Elements{7}).has_value(),
        "a later designator replaces the positional value even at the end of the array");
  const auto sparse = declarator + "[] = {[2U + 2] = 9, [1] = 3, 5, [1] = 7};\n";
  install(warm, first, left, sparse);
  const auto designated = inspect(warm, first, sparse, Elements{0, 7, 5, 0, 9});
  const auto dense = declarator + "[] = {0, 7, 5, 0, 9};\n";
  pl::Session positional;
  install(positional, first, left, dense);
  check(designated && designated == inspect(positional, first, dense, Elements{0, 7, 5, 0, 9}),
        "the highest designator sets the extent and the sparse list matches a cold positional aggregate");
  check(array_failure("[1] = {-18446744073709551615};\n", "184467",
                      "unsupported C integer literal in array initializer"),
        "an unsupported signed decimal magnitude cannot gain a candidate type from its minus sign");

  const auto repeated = declarator + "[2];\n" + declarator + "[2] = {1};\n" +
      declarator + "[2];\n" + declarator + "[2] = {2};\n";
  const auto name_column = static_cast<unsigned>(declarator.find("table") + 1);
  check(rejects(repeated, repeated.rfind("table"), "redefinition of initialized C object", 2, name_column),
        "a duplicate definition identifies the prior initializer through an intervening tentative");
  const auto type_conflict = declarator + "[2];\nstatic " + spelling + " table[2] = {1};\n";
  const auto other_type = byte ? "unsigned short" : "unsigned char";
  const auto width_conflict = declarator + "[2];\nstatic const " + other_type + " table[2] = {1};\n";
  const auto bound_conflict = declarator + "[2];\n" + declarator + "[3] = {1};\n";
  constexpr auto incompatible = "incompatible declarations of C object";
  check(rejects(type_conflict, type_conflict.rfind("table"), incompatible, 1, name_column) &&
        rejects(width_conflict, width_conflict.rfind("table"), incompatible, 1, name_column) &&
        rejects(bound_conflict, bound_conflict.rfind("table"), incompatible, 1, name_column),
        "qualification, element type and extent conflicts report the previous written declaration before normalization");

  install(warm, first, left, root(partial));
  check(initial && inspect(warm, first, original, expected) == initial &&
        sibling && inspect(warm, second, original, expected) == sibling,
        "repair restores the previous source sites, aggregate and native data");

  install(warm, first, "/c23-static-initializer/narrowing.cpp", declarator + "[2] = {-1};\n",
          ycxx::lex::SourceStandard::cxx26);
  const auto& narrowed = warm.get<pl::TuFront>(first);
  check(narrowed.has_errors() && std::ranges::any_of(narrowed.messages, [](const auto& message) {
          return message.text.contains("narrowing");
        }) && !warm.get<pl::Tu>({first}).object,
        "C++ list initialization still rejects the narrowing conversion accepted by C");
}

void static_block_uint_arrays(const ast::Target& target, ast::Compatibility mode) {
  // N3096 §§6.2.2p6, 6.2.4p3 and 6.7.10. N3220 §§6.2.2p6, 6.2.4p3 and 6.7.11.
  constexpr pl::TuId left{0}, right{1};
  const std::string first =
      "typedef unsigned int Word;\n"
      "static unsigned long first(unsigned long i) {\n"
      "  static const Word table[5] = {0x89abcdefU, -1, 17U,};\n"
      "  return table[i];\n"
      "}\n"
      "unsigned long left_lookup(unsigned long i) { return first(i); }\n";
  const std::string second =
      "unsigned long second(unsigned long i) {\n"
      "  static const unsigned int table[5] = {0xfedcba98U, 31U,};\n"
      "  return table[i];\n"
      "}\n";
  const std::string third =
      "static unsigned long first(unsigned long i) {\n"
      "  static const unsigned int table[5] = {0x13579bdfU, 29U,};\n"
      "  return table[i];\n"
      "}\n"
      "unsigned long right_lookup(unsigned long i) { return first(i); }\n";
  const auto original = first + second;
  auto edited = "\n" + original;
  edited.replace(edited.find("17U"), 3, "19U");
  auto expanded = edited;
  expanded.replace(expanded.find("table[5]"), 8, "table[6]");
  const auto install = [&](pl::Session& session, pl::TuId unit, std::string_view text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    const auto name = unit == left ? "/c23-block-array/left" : "/c23-block-array/right";
    session.set_source(unit, std::string(name) + ".c", std::string(text), std::string(name) + ".o", {}, config);
  };

  using Words = std::array<std::uint32_t, 5>;
  const auto inspect = [&](pl::Session& session, pl::TuId unit, std::string_view text,
                           std::string_view owner, std::span<const std::uint32_t> words) -> std::optional<ast::Fp128> {
    const auto& sema = session.get<pl::TuSema>(unit);
    const auto& native = session.get<pl::Tu>({unit});
    if (sema.has_errors() || !native.object || !native.errors.empty()) return std::nullopt;
    const auto& entities = sema.unit.entities;
    const auto function = std::ranges::find(entities, owner, &pl::Entity::name);
    if (function == entities.end()) return std::nullopt;
    const auto table = std::ranges::find_if(entities, [&](const auto& entity) {
      return entity.local_function == function->id && entity.name == "table";
    });
    if (table == entities.end() || table->lang != ast::LangLinkage::c || table->linkage != ast::Linkage::none)
      return std::nullopt;
    const auto data = std::ranges::find(sema.unit.variables, table->id, &pl::Variable::entity);
    if (data == sema.unit.variables.end() || !data->at ||
        session.byte_offset(unit, *data->at) != text.find(" table[", text.find(owner)) + 1)
      return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(table->type);
    if (!in.same_type(type, data->type) || !in.types.is<ast::TArray>(type) || data->init == ast::ConstId::none)
      return std::nullopt;
    const auto array = in.types.get<ast::TArray>(type);
    const auto element = ast::builtin(in, ast::Builtin::unsigned_int);
    if (array.elem != ast::with_cv(element, ast::Cv::const_) || array.bound == ast::ConstId::none ||
        ast::int_bits(in, array.bound) != ast::Bits128{words.size(), 0} ||
        !in.values.is<ast::VAggregate>(data->init) || data->dynamic || data->guarded) return std::nullopt;
    const auto value = in.values.get<ast::VAggregate>(data->init);
    if (value.type != ast::without_cv(type) ||
        !std::ranges::equal(in.seqs.elements(value.elems), words, {}, std::identity{},
                            [&](auto word) { return ast::int_value(in, target, element, word); }))
      return std::nullopt;

    std::vector<std::uint8_t> bytes;
    for (auto word : words)
      for (unsigned shift = 0; shift != 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(word >> shift));
    const auto& object = *native.object;
    const auto matches = std::ranges::count_if(object.symbols, [&](const auto& symbol) {
      if (!symbol.section || *symbol.section >= object.sections.size() ||
          symbol.bind != ycxx::obj::binding::local || symbol.weak || symbol.offset % 4 != 0 ||
          (target.object_format == ast::ObjectFormat::elf && symbol.object_size != bytes.size())) return false;
      const auto& section = object.sections[*symbol.section];
      return section.segment == "__TEXT" && section.name == "__const" && !section.is_zerofill() &&
          section.align_log2 >= 2 && symbol.offset <= section.bytes.size() &&
          bytes.size() <= section.bytes.size() - symbol.offset &&
          std::equal(bytes.begin(), bytes.end(), section.bytes.begin() + static_cast<std::ptrdiff_t>(symbol.offset));
    });
    return matches == 1 ? std::optional{in.entities.fp(table->id)} : std::nullopt;
  };

  constexpr Words first_values{0x89abcdefU, 0xffffffffU, 17U};
  constexpr Words edited_values{0x89abcdefU, 0xffffffffU, 19U};
  constexpr std::array<std::uint32_t, 6> expanded_values{0x89abcdefU, 0xffffffffU, 19U};
  constexpr Words second_values{0xfedcba98U, 31U};
  constexpr Words third_values{0x13579bdfU, 29U};
  pl::Session warm;
  install(warm, left, original);
  install(warm, right, third);
  const auto a = inspect(warm, left, original, "first", first_values);
  const auto b = inspect(warm, left, original, "second", second_values);
  const auto c = inspect(warm, right, third, "first", third_values);
  const auto before = warm.get<pl::Tu>({left}).object;
  const auto other = warm.get<pl::Tu>({right}).object;
  check(a && b && c && a != b && b != c && a != c,
        "same-spelled block arrays, including in same-spelled private functions across TUs, own distinct storage");

  install(warm, left, edited);
  pl::Session cold;
  install(cold, left, edited);
  const auto after = warm.get<pl::Tu>({left}).object;
  check(a && b && after && after != before && after == cold.get<pl::Tu>({left}).object &&
        inspect(warm, left, edited, "first", edited_values) == a &&
        inspect(cold, left, edited, "first", edited_values) == a &&
        inspect(warm, left, edited, "second", second_values) == b &&
        other && warm.get<pl::Tu>({right}).object == other,
        "an initializer edit changes the owning object and preserves the other arrays and cold identity");
  install(warm, left, expanded);
  install(cold, left, expanded);
  const auto resized = warm.get<pl::Tu>({left}).object;
  const auto resized_id = inspect(warm, left, expanded, "first", expanded_values);
  check(resized && resized != after && resized == cold.get<pl::Tu>({left}).object && resized_id &&
        resized_id == inspect(cold, left, expanded, "first", expanded_values) &&
        inspect(warm, left, expanded, "second", second_values) == b &&
        inspect(warm, right, third, "first", third_values) == c && warm.get<pl::Tu>({right}).object == other,
        "increasing the bound grows the zero tail and preserves the other objects in cold and resident builds");
  install(warm, left, original);
  check(before && warm.get<pl::Tu>({left}).object == before && inspect(warm, left, original, "first", first_values) == a,
        "repair restores the original static bytes, owner and declaration site");

  // N3096 §§6.2.1p7, 6.5.3.4, 6.6, 6.7.6.2 and 6.7.10 (#4299).
  // The automatic array hides an incomplete file array. No element is read.
  constexpr auto header = "/c23-block-array/rows.h";
  constexpr auto body =
      "extern int rows[];\n"
      "unsigned long measure(unsigned long i) {\n"
      "#include \"rows.h\"\n"
      "  static int count = sizeof rows / sizeof rows[0];\n"
      "  static const unsigned int table[sizeof rows / sizeof rows[0]] = "
      "{sizeof rows, sizeof rows[0], sizeof i, sizeof count};\n"
      "  return table[i] + count;\n"
      "}\n";
  const auto edit = [&](pl::Session& session, std::string contents) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(contents));
  };
  const auto measure = [&](pl::Session& session, unsigned extent) {
    edit(session, std::format("int rows[{}];\n", extent));
    std::vector<std::uint32_t> expected{4 * extent, 4, 8, 4};
    expected.resize(extent);
    const auto table = inspect(session, left, body, "measure", expected);
    const auto& unit = session.get<pl::TuUnit>(left);
    const auto count = std::ranges::find(unit.entities, std::string_view("count"), &pl::Entity::name);
    const auto value = ast::int_value(session.interners(), target, ast::Builtin::int_, extent);
    check(table && unit.variables.size() == 2 && count != unit.entities.end() &&
          std::ranges::any_of(unit.variables, [&](const auto& v) {
            return v.entity == count->id && v.init == value && !v.dynamic && !v.guarded;
          }), "sizeof folds the scalar, table extent and elements from the visible declarations");
    return session.get<pl::Tu>({left}).object;
  };
  install(warm, left, body);
  const auto small = measure(warm, 5);
  const auto large = measure(warm, 7);
  pl::Session fresh;
  install(fresh, left, body);
  check(small && large && small != large && large == measure(fresh, 7),
        "editing only the automatic array bound updates both static constants like a cold build");
  edit(warm, "");
  const auto& failed = warm.get<pl::TuFront>(left);
  check(failed.has_errors() && !failed.messages.empty() && failed.messages.front().where.ends_with("left.c:4:29") &&
        !warm.get<pl::Tu>({left}).object, "removing the local array exposes the incomplete operand at sizeof");
  check(small && measure(warm, 5) == small, "restoring the local array recovers the original static bytes");

  // N3096 §§6.6 and 6.7.10 (#4310). Edit only the included clauses.
  constexpr auto indexed =
      "unsigned int lookup(unsigned int i) {\n"
      "  static const unsigned int table[5] = {\n"
      "#include \"rows.h\"\n"
      "  };\n"
      "  return table[i];\n"
      "}\n";
  const auto clauses = [&](pl::Session& session, unsigned index, Words words) {
    edit(session, std::format("[{}U] = -1, [0] = 8, 13, [0] = 21,\n", index));
    check(inspect(session, left, indexed, "lookup", words).has_value(),
          "block-static designators emit the final typed elements without an entry-time guard");
    return session.get<pl::Tu>({left}).object;
  };
  install(warm, left, indexed);
  pl::Session baseline;
  install(baseline, left, indexed);
  constexpr Words last{21, 13, 0, 0, 0xffffffffU};
  constexpr Words middle{21, 13, 0xffffffffU, 0, 0};
  const auto tail = clauses(warm, 4, last);
  const auto moved = clauses(warm, 2, middle);
  check(tail && moved && tail != moved && moved == clauses(baseline, 2, middle),
        "an index-only header edit clears the previous slot and matches cold block-static data");
  edit(warm, "[5U] = -1, [0] = 8, 13, [0] = 21,\n");
  const auto& outside = warm.get<pl::TuFront>(left);
  check(outside.has_errors() && !outside.messages.empty() && outside.messages.front().where.contains("rows.h:1:") &&
        !warm.get<pl::Tu>({left}).object, "an out-of-range designator in the header invalidates the object");
  check(tail && clauses(warm, 4, last) == tail, "repair restores the block-static aggregate and native bytes");
}

// N3096 §§6.2.2, 6.4.5 and 6.7.10 (#4237, #4301, #4358). The same terminator
// and bound rules apply to read-only and writable character arrays.
enum class StringStorage { writable, external_const, internal_const };
void string_array_edits(const ast::Target& target, ast::Compatibility mode, StringStorage storage) {
  namespace obj = ycxx::obj;
  constexpr auto file = "/c23-fixed-string/arrays.c";
  constexpr auto header = "/c23-fixed-string/payload.h";
  const bool writable = storage == StringStorage::writable;
  const bool internal = storage == StringStorage::internal_const;
  const std::string type = writable ? "char" : internal ? "static const char" : "const char";
  const auto forward = internal ? std::string{} : "extern " + type + " route[];\n";
  const auto declaration = forward + "#include \"payload.h\"\n" + forward;
  const std::string siblings = writable
      ? "static signed char twin[3] = { \"r\" \"ed\", };\nstatic unsigned char escaped[] = \"a\\0\\377\";\n"
      : type + " twin[3] = \"red\";\n" + type + " escaped[] = \"a\\0\\377\";\n";
  const auto initial = type + " route[3] = \"r\" \"ed\";\n" + siblings;
  const auto same_bound = type + " route[3] = \"oak\";\n" + siblings;
  const auto wider = type + " route[5] = \"oak\";\n" + siblings;
  const auto short_bound = type + " route[2] = \"oak\";\n" + siblings;
  const auto payload = [&](pl::Session& session, const std::string& contents) {
    session.db().set<pp::FileContent>(pp::path_id(header), contents);
  };
  const auto setup = [&](pl::Session& session, const std::string& contents) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, file, declaration, "arrays.o", {}, config);
    payload(session, contents);
  };
  struct Snapshot {
    ast::Fp128 identity;
    obj::object object;
    bool operator==(const Snapshot&) const = default;
  };
  const auto inspect = [&](pl::Session& session, std::string_view expected) -> std::optional<Snapshot> {
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& native = session.get<pl::Tu>({tu});
    if (sema.has_errors() || sema.unit.variables.size() != 3 || !native.errors.empty() ||
        !native.object || native.object->symbols.size() != 3) return std::nullopt;
    const auto& object = *native.object;
    const bool elf = target.object_format == ast::ObjectFormat::elf;
    const auto symbol = [&](std::string_view name) {
      return std::ranges::find_if(object.symbols, [&](const auto& entry) {
        const auto written = entry.name_view();
        return elf ? written == name : written.starts_with('_') && written.substr(1) == name;
      });
    };
    const auto route = symbol("route");
    const auto twin = symbol("twin");
    const auto escaped = symbol("escaped");
    const auto matches = [&](auto found, std::string_view bytes, obj::binding binding) {
      if (found == object.symbols.end() || found->bind != binding || found->weak || !found->section ||
          *found->section >= object.sections.size() || (elf && found->object_size != bytes.size())) return false;
      const auto& section = object.sections[*found->section];
      if (writable && (section.segment != "__DATA" || section.name != "__data")) return false;
      if (!writable && (section.segment != "__TEXT" || section.name != "__const")) return false;
      return !section.is_zerofill() && found->offset <= section.bytes.size() &&
          bytes.size() <= section.bytes.size() - found->offset &&
          std::equal(bytes.begin(), bytes.end(), section.bytes.begin() + static_cast<std::ptrdiff_t>(found->offset),
                     [](char unit, std::uint8_t byte) { return static_cast<unsigned char>(unit) == byte; });
    };
    const auto sibling_binding = writable || internal ? obj::binding::local : obj::binding::global;
    if (!matches(route, expected, internal ? obj::binding::local : obj::binding::global) ||
        !matches(twin, "red", sibling_binding) ||
        !matches(escaped, std::string_view("a\0\377\0", 4), sibling_binding) ||
        (route->section == twin->section && route->offset == twin->offset)) return std::nullopt;
    const auto entity = std::ranges::find(sema.unit.entities, std::string_view("route"), &pl::Entity::name);
    if (entity == sema.unit.entities.end() ||
        entity->linkage != (internal ? ast::Linkage::internal : ast::Linkage::external)) return std::nullopt;
    return Snapshot{session.interners().entities.fp(entity->id), object};
  };

  pl::Session warm;
  setup(warm, initial);
  const auto first = inspect(warm, "red");
  check(first.has_value(), "emit exact-fit bytes and keep equal-content C array objects in separate storage");
  if (!first) return;
  payload(warm, type + " route[] = {114, 101, 100};\n" + siblings);
  check(inspect(warm, "red") == first, "a positional list emits the same bytes as the exact-fit string");
  payload(warm, same_bound);
  const auto changed = inspect(warm, "oak");
  check(changed && changed->identity == first->identity && changed->object != first->object,
        "a same-bound header edit changes the bytes and preserves the object identity");
  payload(warm, wider);
  const auto enlarged = inspect(warm, std::string_view("oak\0\0", 5));
  pl::Session cold;
  setup(cold, wider);
  check(enlarged && enlarged->identity == first->identity && enlarged == inspect(cold, std::string_view("oak\0\0", 5)),
        "a widened bound zero-fills the array in resident and cold output with the same object identity");
  // A prior bound changes the size of the same initializer. Removing
  // just that declaration restores the inferred terminator and extent.
  const auto inferred = type + " route[] = \"cedar\";\n" + siblings;
  payload(warm, (internal ? "" : "extern ") + type + " route[5];\n" + inferred);
  const auto prior = inspect(warm, "cedar");
  check(prior && prior->identity == first->identity, "a prior complete bound permits an exact fit");
  payload(warm, inferred);
  const auto completed = inspect(warm, std::string_view("cedar\0", 6));
  pl::Session fresh;
  setup(fresh, inferred);
  check(completed && completed->identity == first->identity && completed == inspect(fresh, std::string_view("cedar\0", 6)),
        "the inferred extent and terminator agree in warm and cold compilation");
  payload(warm, internal ? "extern const char route[];\n" : "");
  const auto& removed = warm.get<pl::TuSema>(tu);
  const auto& no_storage = warm.get<pl::Tu>({tu}).object;
  check(!removed.has_errors() && removed.unit.variables.empty() && no_storage && no_storage->symbols.empty(),
        "removing the definitions leaves no storage");

  payload(warm, short_bound);
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().source && invalid.messages.front().source->file == header &&
        invalid.messages.front().source->first.line == 1 &&
        invalid.messages.front().source->first.column == short_bound.find('"') + 1 && !warm.get<pl::Tu>({tu}).object,
        "a shorter bound diagnoses the string and leaves no native object");
  payload(warm, initial);
  check(inspect(warm, "red") == first, "repair restores the original exact-fit object bytes and identities");

  if (storage != StringStorage::external_const) return;
  const auto cpp_source = [&](pl::Session& session, std::string text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::cxx26;
    config.target = &target;
    session.set_source(tu, "/c23-fixed-string/control.cpp", std::move(text), "control.o", {}, config);
  };
  pl::Session cpp;
  if (&target == &ast::x86_64_linux) {
    cpp_source(cpp, "extern \"C\" { extern const char route[3]; extern const char twin[3]; }\n"
                    "int main() { return &route[0] == &twin[0] || route[1] != 'e' || twin[2] != 'd'; }\n");
    const auto& consumer = cpp.get<pl::Tu>({tu}).object;
    check(consumer && pl::link_executable(std::array{first->object, *consumer}, "const-arrays").has_value(),
          "a C++ consumer links distinct external C const arrays with and without a prior extern");
  }
  cpp_source(cpp, "extern const char route[];\nconst char route[3] = \"red\";\n");
  check(cpp.get<pl::TuFront>(tu).has_errors() && !cpp.get<pl::Tu>({tu}).object,
        "C++ rejects an array with room for only the three written characters");
  cpp_source(cpp, "extern const char route[];\nconst char route[4] = \"red\";\n");
  check(!cpp.get<pl::TuFront>(tu).has_errors() && cpp.get<pl::Tu>({tu}).object,
        "C++ accepts the same initializer with room for its terminator");
}

// N3096 §§6.7.2.1–3 (#3633, #4064). Adapt 65c9a2c5b and 02cf846d6
// to the current source input and anonymous enum declaration subset.
void enum_source(pl::Session& session, pl::TuId id, const std::string& text, const ast::Target& target,
                 ast::Compatibility mode) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  session.set_source(id, id == tu ? "tags.c" : "other.c", text, id == tu ? "tags.o" : "other.o", {}, config);
}

// #3838. N3096 §§6.3.1.3/2, 6.7.2.2/3,11,15 and 6.7.2.3/6.
void fixed_enum_definition_edits(const ast::Target& target, ast::Compatibility mode) {
  using Layout = c23_tentative_object_test::FixedEnumLayoutProbe;
  using Types = c23_tentative_object_test::FixedEnumeratorTypes;
  constexpr pl::TuId sibling{1};
  constexpr auto path = "/c23-fixed/variant.h";
  const std::string prefix = "enum Reading : unsigned char;\nint audit(void);\n";
  const auto definition = [&](std::string_view expression) {
    return prefix + std::format("enum Reading : unsigned char {{ low = {}, high }};\n", expression);
  };
  const auto original = definition("(unsigned char)-2");
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-fixed/use.c", "#include \"variant.h\"\n", "use.o", {}, config);
    session.set_source(sibling, "/c23-fixed/other.c", prefix, "other.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(path), text);
  };
  using Ids = std::array<ast::Fp128, 4>;
  const auto inspect = [&](pl::Session& session, const std::string& text, int low,
                           ast::Builtin initializer) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(tu);
    const auto& facts = session.get<pl::TuSema>(tu).fixed_enumerators;
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (!session.get<Types>(tu) || session.get<Layout>(tu) != Layout::Value{1, 1} ||
        facts.size() != 2 || !object || !object->symbols.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto id = front.shapes.enums.front().entity;
    const auto nominal = in.intern_type(ast::TEnum{id});
    const auto byte = ast::builtin(in, ast::Builtin::unsigned_char);
    if (front.declared.front().first != id || front.shapes.enums.front().underlying != byte ||
        !(facts[0].tag < facts[0].definition && facts[0].definition < facts[0].token &&
          facts[0].token < facts[1].token) || facts[1].tag != facts[0].tag ||
        facts[1].definition != facts[0].definition || facts[0].type != nominal || facts[1].type != nominal ||
        facts[0].initializer != ast::int_value(in, target, initializer, low) ||
        facts[1].initializer != ast::ConstId::none || facts[0].value != ast::int_value(in, target, byte, low) ||
        facts[1].value != ast::int_value(in, target, byte, low + 1)) return std::nullopt;
    const auto trace = pl::TuFront::show(front);
    if (!trace.contains(std::format("C fixed enumerator low = {} at ", low)) ||
        !trace.contains(std::format("C fixed enumerator high = {} at ", low + 1))) return std::nullopt;
    constexpr std::array names{"Reading", "audit", "low", "high"};
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      if (session.byte_offset(tu, front.declared[i].second) != text.find(names[i])) return std::nullopt;
      ids[i] = in.entities.fp(front.declared[i].first);
    }
    return ids;
  };
  pl::Session warm;
  setup(warm);
  edit(warm, prefix);
  const auto& opaque = warm.get<pl::TuFront>(tu);
  if (opaque.has_errors() || opaque.shapes.enums.size() != 1) {
    check(false, "the initial opaque fixed enum publishes one nominal tag");
    return;
  }
  const auto tag = opaque.shapes.enums.front().entity;
  check(!warm.get<pl::TuSema>(sibling).has_errors(), "independent fixed tag is valid");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  edit(warm, original);
  const auto first = inspect(warm, original, 254, ast::Builtin::unsigned_char);
  const auto object = warm.get<pl::Tu>({tu}).object;
  check(first && first->front() == warm.interners().entities.fp(tag),
        "the definition retains the preceding tag and publishes the two names after audit");
  for (const auto value : {254, 253}) {
    const auto text = definition(std::to_string(value));
    edit(warm, text);
    pl::Session cold;
    setup(cold);
    edit(cold, text);
    check(first && inspect(warm, text, value, ast::Builtin::int_) == first &&
          inspect(cold, text, value, ast::Builtin::int_) == first &&
          warm.get<pl::Tu>({tu}).object == object && cold.get<pl::Tu>({tu}).object == object,
          "a same-width value edit refreshes constants and trace without changing layout or identities");
  }
  const auto reject = [&](std::string_view expression, std::string_view marker, bool successor) {
    const auto text = definition(expression);
    edit(warm, text);
    const auto& bad = warm.get<pl::TuFront>(tu);
    check(bad.has_errors() && bad.shapes.enums.empty() && warm.get<pl::TuSema>(tu).fixed_enumerators.empty() &&
          bad.messages.size() == 1 && bad.messages.front().source && bad.messages.front().source->file == path &&
          bad.messages.front().source->first.line == 3 &&
          bad.messages.front().source->first.column == text.find(marker) - prefix.size() + 1 &&
          bad.messages.front().notes.size() == (successor ? 1u : 0u) &&
          (!successor || (bad.messages.front().notes.front().source &&
                          bad.messages.front().notes.front().source->file == path &&
                          bad.messages.front().notes.front().source->first.line == 3 &&
                          bad.messages.front().notes.front().source->first.column == text.find("low") - prefix.size() + 1)) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  reject("255", "high", true);
  reject("256", "256", false);
  reject("-1", "-1", false);
  edit(warm, original);
  check(first && inspect(warm, original, 254, ast::Builtin::unsigned_char) == first &&
        warm.get<pl::Tu>({tu}).object == object && !warm.get<pl::TuSema>(sibling).has_errors() &&
        warm.db().runs<pl::TuSema>(sibling) == runs,
        "repair restores the original values, declarations and object without rebuilding the independent TU");
}

void fixed_enum_shapes(const ast::Target& target, ast::Compatibility mode) {
  using FixedEnumLayoutProbe = c23_tentative_object_test::FixedEnumLayoutProbe;
  constexpr pl::TuId unit{0};
  constexpr pl::TuId other_unit{1};
  const std::string initial = "enum Reading : unsigned short;\nenum Reading : const short unsigned int;\n";
  const std::string edited = "\nenum Reading : unsigned int;\nenum Reading : int unsigned;\n";
  pl::Session warm;
  enum_source(warm, unit, initial, target, mode);
  const auto& first = warm.get<pl::TuFront>(unit);
  if (first.has_errors() || first.shapes.enums.size() != 1 || first.declared.size() != 1) {
    check(false, std::format("opaque enum publishes only its initial tag and shape on {}", target.triple));
    return;
  }
  const auto identity = first.shapes.enums.front().entity;
  const auto object = warm.get<pl::Tu>({unit}).object;
  check(first.declared.front().first == identity &&
        warm.byte_offset(unit, first.declared.front().second) == initial.find("Reading") &&
        warm.get<FixedEnumLayoutProbe>(unit) == std::vector<std::uint64_t>{2, 2} && object && object->symbols.empty(),
        "the opaque short enum has shared 2/2 layout and no native symbol");

  enum_source(warm, other_unit, initial, target, mode);
  const auto& other = warm.get<pl::TuFront>(other_unit);
  check(!other.has_errors() && other.shapes.enums.size() == 1 && other.shapes.enums.front().entity != identity,
        "a matching tag spelling in another TU has a separate nominal identity");

  enum_source(warm, unit, edited, target, mode);
  const auto& updated = warm.get<pl::TuFront>(unit);
  pl::Session cold;
  enum_source(cold, unit, edited, target, mode);
  const auto layout = warm.get<FixedEnumLayoutProbe>(unit);
  check(!updated.has_errors() && updated.shapes.enums.size() == 1 && updated.shapes.enums.front().entity == identity &&
        updated.declared.size() == 1 && warm.byte_offset(unit, updated.declared.front().second) == edited.find("Reading") &&
        layout == std::vector<std::uint64_t>{4, 4} && layout == cold.get<FixedEnumLayoutProbe>(unit),
        "an edit moves the source tag and changes layout to 4/4 while retaining nominal identity and matching cold layout");

  for (const auto& [base, width] : std::array{std::pair{"unsigned char", 1u}, std::pair{"long long", 8u}}) {
    const auto text = std::format("enum Reading : {};\n", base);
    enum_source(warm, unit, text, target, mode);
    pl::Session fresh;
    enum_source(fresh, unit, text, target, mode);
    const auto& resized = warm.get<pl::TuFront>(unit);
    const auto dimensions = warm.get<FixedEnumLayoutProbe>(unit);
    check(!resized.has_errors() && resized.shapes.enums.size() == 1 && resized.shapes.enums.front().entity == identity &&
          dimensions == std::vector<std::uint64_t>{width, width} && dimensions == fresh.get<FixedEnumLayoutProbe>(unit),
          std::format("a {} base edit preserves the tag and matches cold layout on {}", base, target.triple));
  }

  enum_source(warm, unit, initial + "enum Reading : unsigned int;\n", target, mode);
  const auto& conflict = warm.get<pl::TuFront>(unit);
  check(conflict.has_errors() && conflict.shapes.enums.empty() && conflict.messages.size() == 1 &&
        conflict.messages.front().text == "incompatible underlying type in a C fixed enum redeclaration" &&
        conflict.messages.front().source && conflict.messages.front().source->first.line == 3 &&
        conflict.messages.front().notes.size() == 1 && conflict.messages.front().notes.front().source &&
        conflict.messages.front().notes.front().source->first.line == 1 && !warm.get<pl::Tu>({unit}).object,
        "an incompatible repeat names the first declaration and publishes no partial shape or object");

  enum_source(warm, unit, initial, target, mode);
  const auto& restored = warm.get<pl::TuFront>(unit);
  check(!restored.has_errors() && restored.shapes.enums.size() == 1 && restored.shapes.enums.front().entity == identity &&
        warm.get<FixedEnumLayoutProbe>(unit) == std::vector<std::uint64_t>{2, 2} && warm.get<pl::Tu>({unit}).object == object,
        "restoring the compatible repeats recovers layout, identity and the original symbol-free object");
}

// #4797. N3096 §§6.2.4, 6.5.2.5, 6.7.10. Storage belongs to the
// outer block. Each evaluation supplies a fresh value for its own slot.
void automatic_record_literals(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/record-literal/read.c";
  constexpr auto header = "/record-literal/pair.h";
  const std::string root =
      "#include \"pair.h\"\n"
      "int compare(struct Pair *, struct Pair *);\n"
      "int read(void) { return (struct Pair){}.second; }\n"
      "int pass(void) { return compare(&(struct Pair){}, &(struct Pair){}); }\n";
  const std::string first = "struct Pair { int first; int second; };\n";
  const std::string moved = "\nstruct Pair { int pad; int first; int second; };\n";
  const std::string missing = "struct Pair { int first; int other; };\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& records = session.get<pl::UnitShapes>(tu).classes;
    const auto count = text == moved ? 3u : 2u;
    if (unit.front_failed || unit.functions.size() != 2 || records.size() != 1 ||
        records.front().fields.size() != count) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = in.intern_type(ast::TClass{records.front().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find("second"))});
    if (!site || site->path != header || site->offset != text.find("second")) return false;
    const auto literal = [&](ast::NodeId id, unsigned slot) {
      if (!tree.is<ast::Assign>(id)) return false;
      const auto init = tree.get<ast::Assign>(id);
      if (init.op != ast::AssignOp::trivial_class_copy || init.info.type != type ||
          init.info.category != ast::ValueCategory::lvalue || !tree.is<ast::LocalRef>(init.lhs.id) ||
          tree.get<ast::LocalRef>(init.lhs.id).local != slot || !tree.is<ast::InitList>(init.rhs.id)) return false;
      const auto list = tree.get<ast::InitList>(init.rhs.id);
      const auto elems = tree.children(list.elems);
      if (list.info.type != type || list.info.category != ast::ValueCategory::prvalue || elems.size() != count)
        return false;
      for (const auto elem : elems)
        if (!tree.is<ast::ValueInit>(elem.id) || tree.get<ast::ValueInit>(elem.id).info.type != integer) return false;
      return true;
    };
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != i + 1 || !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      for (unsigned j = 0; j < slots.size(); ++j) {
        const auto& slot = slots[j];
        if (slot.type != type || slot.entity != ast::EntityId::none || !in.names.spelling(slot.name).empty() ||
            !(slot.flags & ast::local_flag::indeterminate) || !tree.is<ast::LocalVar>(slot.decl)) return false;
        const auto decl = tree.get<ast::LocalVar>(slot.decl);
        if (decl.local != j || decl.init.id != ast::NodeId::none) return false;
        if (!std::ranges::any_of(body, [&](auto stmt) {
              if (stmt.at != 0 || !tree.is<ast::DeclStmt>(stmt.id)) return false;
              const auto vars = tree.children(tree.get<ast::DeclStmt>(stmt.id).decls);
              return std::ranges::any_of(vars, [&](auto var) { return var.id == slot.decl; });
            })) return false;
      }
      const auto expr = tree.get<ast::Return>(body.back().id).value.id;
      if (!i) {
        if (!tree.is<ast::ImplicitConversion>(expr)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(expr);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
            !tree.is<ast::Member>(read.operand.id)) return false;
        const auto field = tree.get<ast::Member>(read.operand.id);
        if (field.arrow || field.field != count - 1 || field.info.category != ast::ValueCategory::lvalue ||
            !literal(field.object.id, 0)) return false;
      } else {
        if (!tree.is<ast::UnsequencedCall>(expr)) return false;
        const auto args = tree.children(tree.get<ast::UnsequencedCall>(expr).args);
        if (args.size() != 2) return false;
        for (unsigned j = 0; j < args.size(); ++j) {
          if (!tree.is<ast::Unary>(args[j].id)) return false;
          const auto address = tree.get<ast::Unary>(args[j].id);
          if (address.op != ast::UnaryOp::address_of || address.info.type != ast::pointer_to(in, type) ||
              !literal(address.operand.id, j)) return false;
        }
      }
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& g = *lowered.body;
      if (!i) continue;
      // Ignore any temporaries used to form the aggregate. Both distinct
      // argument addresses must stay live across the same call.
      const auto nodes = g.nodes_of(ir::BlockId{0});
      const auto call = std::ranges::find_if(nodes, [&](auto n) { return g.node(n).op == ir::Op::call; });
      if (call == nodes.end()) return false;
      std::vector<ir::ValueId> objects;
      for (auto n : nodes) {
        if (g.node(n).op != ir::Op::alloc) continue;
        const auto addr = g.results_of(n).back();
        if (!std::ranges::contains(g.operands_of(*call), addr)) continue;
        const auto imm = g.imms_of(n);
        if (imm.size() < 2 || imm[0] != std::to_underlying(type) ||
            imm[1] != std::to_underlying(ir::Storage::automatic)) return false;
        objects.push_back(addr);
        std::vector<ir::Op> lifetime;
        for (auto use : nodes) {
          const auto op = g.node(use).op;
          if ((op == ir::Op::obj__begin || op == ir::Op::call || op == ir::Op::obj__end || op == ir::Op::dealloc) &&
              std::ranges::contains(g.operands_of(use), addr)) lifetime.push_back(op);
        }
        if (lifetime != std::vector{ir::Op::obj__begin, ir::Op::call, ir::Op::obj__end, ir::Op::dealloc}) return false;
      }
      if (objects.size() != 2 || objects.front() == objects.back()) return false;
    }
    return true;
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == missing) {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("second") &&
              !session->get<pl::Tu>({tu}).object, "removing a field diagnoses its use on the literal");
      } else {
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "typed literal slots outlive the initializer and remain distinct through a pointer call");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident compound literal objects match cold output");
    return object;
  };
  const auto before = edit(first);
  const auto after = edit(moved);
  check(before && after && before != after, "growing the record changes the storage visible to the callee");
  edit(missing);
  check(edit(first) == before, "repair restores the member binding, initializer and original object");
  const auto reject = [&](const std::string& body, std::string_view token) {
    warm.set_source(tu, file, first + body, "read.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == first.size() + body.find(token) &&
          !warm.get<pl::Tu>({tu}).object, body);
  };
  reject("int f(void) { return (const struct Pair){}.first; }", "const");
  // N3096 §6.5.2.5. Explicit static storage is permitted. The
  // initializer must still satisfy the constraints for static objects.
  warm.set_source(tu, file, first + "int f(void) { return (static struct Pair){}.first; }", "read.o", {}, config);
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
        "read a zero-initialized member from a persistent literal");
  reject("int f(void) { return (extern struct Pair){}.first; }", "extern");
  reject("int f(int n) { if (n) return (struct Pair){}.first; return 0; }", "(struct");

  // Eligibility is a property of the whole object even when the
  // selected member itself is an ordinary int.
  const auto unsupported = [&](const std::string& declarations, const std::string& operand) {
    const auto prefix = declarations + "int f(void) { return ";
    warm.set_source(tu, file, prefix + operand + "; }", "read.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset >= prefix.size() &&
          front.messages.front().offset < prefix.size() + operand.size() && !warm.get<pl::Tu>({tu}).object, operand);
  };
  unsupported("struct Pair { int first; volatile int second; };", "(struct Pair){}.first");
  unsupported("struct Pair { int first; char data[]; };", "(struct Pair){}.first");
  warm.set_source(tu, file, first + "int take(struct Pair p); int f(void) { return take((struct Pair){}); }",
                  "read.o", {}, config);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "a complete empty-initialized literal can be passed by value");

  // The named parameter precedes all four expanded occurrences. Neither
  // kind of literal can allocate slots in a separate numbering scheme.
  const auto mixed = first +
      "int check_slots(int *, struct Pair *, int *, struct Pair *);\n"
      "int f(int n) { return check_slots(&(int){n}, &(struct Pair){}, &(int){7}, &(struct Pair){}); }\n";
  warm.set_source(tu, file, mixed, "read.o", {}, config);
  const auto interleaved = [&] {
    const auto& unit = warm.get<pl::TuUnit>(tu);
    const auto& records = warm.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 1 || records.size() != 1) return false;
    auto& in = warm.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 5 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
    const auto expr = tree.get<ast::Return>(body.back().id).value.id;
    if (!tree.is<ast::UnsequencedCall>(expr)) return false;
    const auto args = tree.children(tree.get<ast::UnsequencedCall>(expr).args);
    if (args.size() != 4) return false;
    const auto record = in.intern_type(ast::TClass{records.front().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    for (unsigned j = 0; j < args.size(); ++j) {
      const auto type = j % 2 ? record : integer;
      const auto& slot = slots[j + 1];
      if (slot.type != type || !tree.is<ast::LocalVar>(slot.decl) ||
          tree.get<ast::LocalVar>(slot.decl).local != j + 1 || !tree.is<ast::Unary>(args[j].id)) return false;
      const auto addr = tree.get<ast::Unary>(args[j].id);
      if (addr.op != ast::UnaryOp::address_of || addr.info.type != ast::pointer_to(in, type)) return false;
      auto place = addr.operand.id;
      if (j % 2) {
        if (!tree.is<ast::Assign>(place)) return false;
        place = tree.get<ast::Assign>(place).lhs.id;
      } else {
        if (!tree.is<ast::OrderedBinary>(place)) return false;
        place = tree.get<ast::OrderedBinary>(place).rhs.id;
      }
      if (!tree.is<ast::LocalRef>(place) || tree.get<ast::LocalRef>(place).local != j + 1) return false;
    }
    const auto& lower = warm.get<pl::FunctionIr>({tu, fn.entity});
    return lower.body && ir::verify(*lower.body).has_value();
  };
  check(warm.get<pl::Tu>({tu}).object && interleaved(),
        "int and record literals share one sequence of distinct typed slots after parameters");
}

// #4798. N3096 §§6.2.4, 6.5.2.5, 6.7.10. Moving score changes
// which clause supplies its value. The list remains in declaration order.
void positional_record_literals(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/positional/use.c";
  constexpr auto header = "/positional/row.h";
  const std::string root =
      "#include \"row.h\"\n"
      "int consume(struct Row *);\n"
      "int read(int n) { return (struct Row){n, {}, 17U,}.score; }\n"
      "int pass(void) { int n = 6; return consume(&(struct Row){n,}); }\n";
  const std::string initial = "struct Row { int head; int gap; int score; };\n";
  const std::string moved = "struct Row { int score; int gap; int head; int spare; };\n";
  const std::string shorter = "struct Row { int head; int score; };\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 2 || shapes.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = in.intern_type(ast::TClass{shapes.front().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find("score"))});
    if (!site || site->path != header || site->offset != text.find("score")) return false;
    for (unsigned i = 0; i != 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || slots[0].type != integer || slots[1].type != type ||
          !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      auto id = tree.get<ast::Return>(body.back().id).value.id;
      if (i == 0) {
        if (!tree.is<ast::ImplicitConversion>(id)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(id);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(read.operand.id))
          return false;
        const auto member = tree.get<ast::Member>(read.operand.id);
        if (member.field != (text == moved ? 0u : 2u)) return false;
        id = member.object.id;
      } else {
        if (!tree.is<ast::Call>(id)) return false;
        const auto args = tree.children(tree.get<ast::Call>(id).args);
        if (args.size() != 1 || !tree.is<ast::Unary>(args.front().id)) return false;
        const auto address = tree.get<ast::Unary>(args.front().id);
        if (address.op != ast::UnaryOp::address_of) return false;
        id = address.operand.id;
      }
      if (!tree.is<ast::Assign>(id)) return false;
      const auto init = tree.get<ast::Assign>(id);
      if (init.op != ast::AssignOp::trivial_class_copy || !tree.is<ast::LocalRef>(init.lhs.id) ||
          tree.get<ast::LocalRef>(init.lhs.id).local != 1 || !tree.is<ast::InitList>(init.rhs.id)) return false;
      const auto list = tree.get<ast::InitList>(init.rhs.id);
      const auto fields = tree.children(list.elems);
      if (list.info.type != type || fields.size() != (text == moved ? 4u : 3u) || fields[0].at != 1 ||
          !tree.is<ast::ImplicitConversion>(fields[0].id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(fields[0].id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
          !tree.is<ast::LocalRef>(read.operand.id) || tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;
      for (unsigned j = 1; j < fields.size(); ++j) {
        const auto field = fields[j];
        if (!i && j == 2) {
          if (field.at != 6 || !tree.is<ast::ImplicitConversion>(field.id)) return false;
          const auto cast = tree.get<ast::ImplicitConversion>(field.id);
          if (cast.conversion != ast::ConversionKind::integral || cast.info.type != integer ||
              !tree.is<ast::Literal>(cast.operand.id) ||
              tree.get<ast::Literal>(cast.operand.id).value != ast::int_value(in, target, word, 17)) return false;
        } else {
          if (!tree.is<ast::ValueInit>(field.id) || tree.get<ast::ValueInit>(field.id).info.type != integer)
            return false;
          if (!i && j == 1 && (field.at != 3 || tree.width(field.id) != 2)) return false;
        }
      }
      const auto& lower = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lower.body || !ir::verify(*lower.body)) return false;
    }
    return true;
  };
  pp::Config config;
  config.target = &target;
  config.compatibility = mode;
  config.standard = ycxx::lex::SourceStandard::c23;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == shorter)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("17U") &&
              !session->get<pl::Tu>({tu}).object, "the excess clause is diagnosed at its first token");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "record literal clauses preserve reads, conversions and typed zeros in field order");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident positional record literals match cold output");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(moved);
  check(before && after && before != after, "moving score changes its value from a converted literal to a parameter");
  edit(shorter);
  check(edit(initial) == before, "repair restores the field selection and original initializer");
  const auto effect = initial + "int previous(int n) { return (struct Row){n++}.head; }";
  warm.set_source(tu, file, effect, "use.o", {}, config);
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
        "the surviving clause supplies the value before the increment");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "row.cpp", initial + "int read(int n) { return Row{n, {}, 17U}.score; }", "row.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ retains its aggregate temporary member read");
}

// #4799. N3096 §6.7.10. A designator can restart the cursor
// after the last field. Both written uses of last must resolve even
// though only the second value survives in the declaration-order list.
void automatic_record_designators(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/designators/use.c";
  constexpr auto header = "/designators/row.h";
  const std::string clauses = "{.last = 99, .first = n, 23, .last = 7}";
  const auto root = "#include \"row.h\"\n"
                    "int declared(int n) { struct Row r = " + clauses + "; return r.next; }\n"
                    "int literal(int n) { return (struct Row)" + clauses + ".next; }\n";
  const std::string first = "struct Row { int first; int next; int spare; int last; };\n";
  const std::string moved = "\nstruct Row { int next; int first; int spare; int last; };\n";
  const std::string missing = "struct Row { int first; int next; int spare; int tail; };\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto start = text == moved ? 1u : 0u;
    for (auto name : {"first", "last"}) {
      const auto needle = std::format(".{} =", name);
      unsigned uses = 0;
      for (auto at = root.find(needle); at != std::string::npos; at = root.find(needle, at + 1)) {
        const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at + 1)});
        if (!site || site->path != header || site->offset != text.find(name)) return false;
        ++uses;
      }
      if (uses != (needle == ".first =" ? 2u : 4u)) return false;
    }
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots[1].decl) || !tree.is<ast::Compound>(fn.body.tree))
        return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      const auto result = tree.get<ast::Return>(body.back().id).value;
      if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(result.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(read.operand.id))
        return false;
      const auto member = tree.get<ast::Member>(read.operand.id);
      if (member.field != 1 - start) return false;
      auto init = tree.get<ast::LocalVar>(slots[1].decl).init.id;
      if (i) {
        if (init != ast::NodeId::none || !tree.is<ast::Assign>(member.object.id)) return false;
        init = tree.get<ast::Assign>(member.object.id).rhs.id;
      }
      if (!tree.is<ast::InitList>(init)) return false;
      const auto list = tree.get<ast::InitList>(init);
      const auto fields = tree.children(list.elems);
      if (list.info.type != slots[1].type || fields.size() != 4 || fields[start].at != 9 ||
          !tree.is<ast::ImplicitConversion>(fields[start].id)) return false;
      const auto param = tree.get<ast::ImplicitConversion>(fields[start].id);
      if (param.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(param.operand.id) ||
          tree.get<ast::LocalRef>(param.operand.id).local != 0) return false;
      const auto number = [&](unsigned field, unsigned offset, unsigned value) {
        return fields[field].at == offset && tree.is<ast::Literal>(fields[field].id) &&
               tree.get<ast::Literal>(fields[field].id).value == ast::int_value(in, target, integer, value);
      };
      const auto zero = fields[start ? 0 : 2].id;
      if (!number(start + 1, 11, 23) || !number(3, 16, 7) || !tree.is<ast::ValueInit>(zero) ||
          tree.get<ast::ValueInit>(zero).info.type != integer) return false;
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ycxx::ir::verify(*lowered.body)) return false;
    }
    return true;
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == missing)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("last") &&
              !session->get<pl::Tu>({tu}).object, "removing last diagnoses its first written designator");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "automatic declarations and literals preserve designator bindings and winning value locations");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident designator edits match cold output");
    return object;
  };
  const auto before = edit(first);
  const auto after = edit(moved);
  check(before && after && before != after, "moving first redirects its following clause from next to spare");
  edit(missing);
  check(edit(first) == before, "repair restores the original field bindings and emitted values");

  for (bool literal : {false, true}) {
    const auto reject = [&](std::string_view list, std::string_view token) {
      const auto text = first + "int bad(int n) { " + (literal ? "return (struct Row)" : "struct Row r = ") +
                        std::string(list) + (literal ? ".first; }" : "; return r.first; }");
      warm.set_source(tu, file, text, "use.o", {}, config);
      const auto& front = warm.get<pl::TuFront>(tu);
      const auto at = text.find(token);
      check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == at &&
            !warm.get<pl::Tu>({tu}).object, text);
    };
    reject("{.first = unknown, .first = 7}", "unknown");
    const auto replaced = first + "int read(int n) { " + (literal ? "return (struct Row)" : "struct Row r = ") +
                          "{.first = n++, .first = 7}" + (literal ? ".first; }" : "; return r.first; }");
    warm.set_source(tu, file, replaced, "use.o", {}, config);
    check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
          "an overwritten side effect is permitted even when its evaluation is omitted");
    reject("{.last = 1, 33, .first = 7}", "33");
    reject("{.absent = 0, .first = 7}", "absent");
  }
}

// #4808. N3096 §§6.6, 6.7.10. Each block-static row starts its own
// cursor. Even a clause replaced later must bind and be constant.
void static_row_designators(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/static-rows/use.c";
  constexpr auto header = "/static-rows/row.h";
  const std::string first = "struct Row { int first; int next; int spare; int last; };\n";
  const std::string moved = "\nstruct Row { int next; int first; int spare; int last; };\n";
  const std::string missing = "struct Row { int first; int next; int spare; int tail; };\n";
  const auto source = [](std::string_view row) {
    return std::string("#include \"row.h\"\nint lookup(int n) {\n  static struct Row rows[3] = {") +
           std::string(row) + ", {.next = 14}};\n  return rows[0].next;\n}\n";
  };
  const auto root = source("{.last = 91, .first = 11, 23, .last = 7}");
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& object = session.get<pl::Tu>({tu}).object;
    if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != 1 || !object) return false;
    for (auto name : {"first", "next", "last"}) {
      const auto token = std::format(".{}", name);
      for (auto at = root.find(token); at != std::string::npos; at = root.find(token, at + 1)) {
        const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at + 1)});
        if (!site || site->path != header || site->offset != text.find(name)) return false;
      }
    }
    auto& in = session.interners();
    const auto& table = unit.variables.front();
    if (table.dynamic || table.guarded || !in.types.is<ast::TArray>(table.type) ||
        !in.values.is<ast::VAggregate>(table.init)) return false;
    const auto array = in.types.get<ast::TArray>(table.type);
    const auto value = in.values.get<ast::VAggregate>(table.init);
    const auto rows = in.seqs.elements(value.elems);
    if (value.type != table.type || rows.size() != 3 || !in.types.is<ast::TClass>(array.elem)) return false;
    std::array<unsigned, 12> expected{};
    const auto start = text == moved ? 1u : 0u;
    expected[start] = 11;
    expected[start + 1] = 23;
    expected[3] = 7;
    expected[4 + (1 - start)] = 14;
    std::vector<std::uint8_t> bytes(48);
    for (unsigned i = 0; i < rows.size(); ++i) {
      if (!in.values.is<ast::VAggregate>(rows[i])) return false;
      const auto row = in.values.get<ast::VAggregate>(rows[i]);
      const auto fields = in.seqs.elements(row.elems);
      if (row.type != array.elem || fields.size() != 4) return false;
      for (unsigned j = 0; j < fields.size(); ++j) {
        const auto slot = i * 4 + j;
        if (fields[j] != ast::int_value(in, target, ast::Builtin::int_, expected[slot])) return false;
        bytes[slot * 4] = static_cast<std::uint8_t>(expected[slot]);
      }
    }
    const auto symbol = std::ranges::find_if(object->symbols, [](const auto& sym) {
      return sym.name_view() == "lookup.rows" || sym.name_view() == "_lookup.rows";
    });
    if (symbol == object->symbols.end() || symbol->bind != ycxx::obj::binding::local ||
        !symbol->section || *symbol->section >= object->sections.size() || symbol->offset != 0) return false;
    const auto& data = object->sections[*symbol->section];
    return data.bytes == bytes && data.relocs.empty();
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  const auto edit = [&](const std::string& text, const std::string& input, std::string_view bad = {}) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      session->set_source(tu, file, input, "use.o", {}, config);
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (bad.empty())
        check(!front.has_errors() && inspect(*session, text),
              "static row designators bind every occurrence and emit only the final typed fields and zero tail");
      else
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == input.find(bad) &&
              !session->get<pl::Tu>({tu}).object, input);
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "edited static record arrays match cold output");
    return object;
  };
  const auto original = edit(first, root);
  const auto changed = edit(moved, root);
  check(original && changed && original != changed, "moving first redirects the positional clause to spare");
  edit(missing, root, "last");
  edit(first, source("{.last = n, .last = 7}"), "n,");
  edit(first, source("{.last = 1, 33, .first = 7}"), "33");
  check(original && edit(first, root) == original, "repair restores the designated table and its source bindings");
}

// #4809. N3096 §§6.6, 6.7.6.2 and 6.7.10. Rewinding to row one
// leaves the greatest selected index intact. The shorter replacement
// clears the old second field rather than merging with the earlier row.
void indexed_record_initializers(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/indexed-rows/use.c";
  constexpr auto header = "/indexed-rows/list.h";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  for (bool persistent : {false, true}) {
    const auto prefix = std::string("struct Row { int key; int tag; };\nint read(void) {\n  ") +
                        (persistent ? "static " : "") + "struct Row rows";
    const auto inspect = [&](pl::Session& session, unsigned high, unsigned count) {
      const auto& unit = session.get<pl::TuUnit>(tu);
      if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != (persistent ? 1u : 0u))
        return false;
      auto& in = session.interners();
      const auto& tree = in.ast;
      const auto& fn = unit.functions.front();
      const auto locals = in.seqs.elements(fn.body.locals);
      if (locals.size() != 1 || !in.types.is<ast::TArray>(locals.front().type)) return false;
      const auto& slot = locals.front();
      const auto array = in.types.get<ast::TArray>(slot.type);
      if (array.bound == ast::ConstId::none || ast::int_bits(in, array.bound) != ast::Bits128{count, 0} ||
          !in.types.is<ast::TClass>(array.elem)) return false;
      const auto integer = ast::builtin(in, ast::Builtin::int_);
      std::vector<std::array<unsigned, 2>> expected(count);
      expected[1] = {3, 0};
      expected[2] = {5, 6};
      expected[high] = {9, 0};
      const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!ir.body || !ycxx::ir::verify(*ir.body)) return false;
      if (persistent) {
        const auto& var = unit.variables.front();
        if (!tree.is<ast::StaticVar>(slot.decl) || var.dynamic || var.guarded || var.type != slot.type ||
            tree.get<ast::StaticVar>(slot.decl).value != var.init || !in.values.is<ast::VAggregate>(var.init))
          return false;
        const auto list = in.values.get<ast::VAggregate>(var.init);
        const auto rows = in.seqs.elements(list.elems);
        if (list.type != slot.type || rows.size() != count) return false;
        for (unsigned i = 0; i < count; ++i) {
          if (!in.values.is<ast::VAggregate>(rows[i])) return false;
          const auto row = in.values.get<ast::VAggregate>(rows[i]);
          const auto values = in.seqs.elements(row.elems);
          if (row.type != array.elem || values.size() != 2) return false;
          for (unsigned j = 0; j < 2; ++j)
            if (values[j] != ast::int_value(in, target, integer, expected[i][j])) return false;
        }
        return true;
      }
      if (!tree.is<ast::LocalVar>(slot.decl)) return false;
      const auto init = tree.get<ast::LocalVar>(slot.decl).init.id;
      if (!tree.is<ast::InitList>(init)) return false;
      const auto list = tree.get<ast::InitList>(init);
      const auto rows = tree.children(list.elems);
      if (list.info.type != slot.type || rows.size() != count) return false;
      const auto zero = [&](ast::NodeId id, ast::QualType type) {
        return tree.is<ast::ValueInit>(id) && tree.get<ast::ValueInit>(id).info.type == type;
      };
      for (unsigned i = 0; i < count; ++i) {
        if (!expected[i][0]) {
          if (!zero(rows[i].id, array.elem)) return false;
          continue;
        }
        if (!tree.is<ast::InitList>(rows[i].id)) return false;
        const auto row = tree.get<ast::InitList>(rows[i].id);
        const auto fields = tree.children(row.elems);
        if (row.info.type != array.elem || fields.size() != 2) return false;
        for (unsigned j = 0; j < 2; ++j) {
          const auto id = fields[j].id;
          const auto value = expected[i][j];
          if (!value) {
            if (!zero(id, integer)) return false;
          } else if (!tree.is<ast::Literal>(id) ||
                     tree.get<ast::Literal>(id).value != ast::int_value(in, target, integer, value)) return false;
        }
      }
      return true;
    };
    pl::Session warm;
    const auto edit = [&](bool fixed, unsigned high) {
      const auto root = prefix + (fixed ? "[5]" : "[]") +
                        " = {\n#include \"list.h\"\n  }; return rows[2].tag; }\n";
      const auto list = std::string(high == 4 ? "[2U + 2]" : "[6]") + " = {9}, [1] = {7, 8}, {5, 6}, [1] = {3}\n";
      pl::Session cold;
      for (auto* session : {&warm, &cold}) {
        session->set_source(tu, file, root, "use.o", {}, config);
        session->db().set<pp::FileContent>(pp::path_id(header), list);
        check(session->get<pl::Tu>({tu}).object && inspect(*session, high, fixed ? 5 : high + 1),
              "indexed rows preserve zero gaps, positional continuation, complete replacement and extent");
      }
      const auto object = warm.get<pl::Tu>({tu}).object;
      check(object == cold.get<pl::Tu>({tu}).object, "a header index edit matches cold array normalization");
      return object;
    };
    const auto initial = edit(false, 4);
    const auto expanded = edit(false, 6);
    check(initial && expanded && initial != expanded, "the highest index controls inferred storage after rewinding");
    edit(true, 4);
    const auto reject = [&](std::string_view text, std::string_view token) {
      const auto input = prefix + std::string(text) + "; return 0; }\n";
      warm.set_source(tu, file, input, "use.o", {}, config);
      const auto& front = warm.get<pl::TuFront>(tu);
      check(front.has_errors() && !front.messages.empty() && !warm.get<pl::Tu>({tu}).object &&
            (token.empty() || front.messages.front().offset == input.find(token)), input);
    };
    reject("[2] = {[2U] = {1}}", "2U");
    reject("[2] = {[1] = {1}, {7}}", "{7}");
    reject("[] = {[-1] = {3}}", "-1");
    reject("[] = {[1000000000] = {3}}", {});
    check(initial && edit(false, 4) == initial, "repair restores the inferred rows and native object");
  }
}

// #4810. N3096 §§6.6, 6.7.6.2, 6.7.10. The same clause sequence
// initializes an inferred automatic array and a fixed block static.
void elided_record_initializers(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/elided/use.c";
  constexpr auto header = "/elided/row.h";
  const std::string record = "struct Row { int key; int tag; };\n";
  const std::string prefix = "#include \"row.h\"\nint read(void) {\n  ";
  const auto source = [&](bool whole) {
    const auto list = std::string("{1, 2, 3, 4, ") + (whole ? "[1] = {9}" : "[1].tag = 9") +
                      ", 10, 11, [3].key = 12, [0].tag = 8};\n";
    return prefix + "struct Row rows[] = " + list + "  static struct Row saved[4] = " + list +
           "  return rows[1].key + saved[1].tag;\n}\n";
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, const std::string& text, bool whole) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || unit.variables.size() != 1) return false;
    for (auto name : {"key", "tag"}) {
      const auto token = std::format(".{} =", name);
      for (auto at = text.find(token); at != std::string::npos; at = text.find(token, at + 1)) {
        const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at + 1)});
        if (!site || site->path != header || site->offset != record.find(name)) return false;
      }
    }
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto& saved = unit.variables.front();
    if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots.front().decl) ||
        !tree.is<ast::StaticVar>(slots.back().decl) || saved.dynamic || saved.guarded ||
        saved.type != slots.front().type || !in.types.is<ast::TArray>(saved.type) ||
        !in.values.is<ast::VAggregate>(saved.init)) return false;
    const auto array = in.types.get<ast::TArray>(saved.type);
    if (array.bound == ast::ConstId::none || ast::int_bits(in, array.bound) != ast::Bits128{4, 0}) return false;
    const auto init = tree.get<ast::LocalVar>(slots.front().decl).init.id;
    if (!tree.is<ast::InitList>(init)) return false;
    const auto rows = tree.children(tree.get<ast::InitList>(init).elems);
    const auto constants = in.seqs.elements(in.values.get<ast::VAggregate>(saved.init).elems);
    if (rows.size() != 4 || constants.size() != 4) return false;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    // Relative token positions from the array opening brace. Both
    // forms of the replacement occupy seven tokens.
    const std::array sites{1u, 35u, whole ? 14u : 5u, 15u, 17u, 19u, 27u, 0u};
    const std::array expected{1, 8, whole ? 9 : 3, whole ? 0 : 9, 10, 11, 12, 0};
    for (unsigned i = 0; i < 4; ++i) {
      if (!tree.is<ast::InitList>(rows[i].id) || !in.values.is<ast::VAggregate>(constants[i])) return false;
      const auto row = tree.get<ast::InitList>(rows[i].id);
      const auto stored = in.values.get<ast::VAggregate>(constants[i]);
      const auto fields = tree.children(row.elems);
      const auto values = in.seqs.elements(stored.elems);
      if (row.info.type != array.elem || stored.type != array.elem || fields.size() != 2 || values.size() != 2)
        return false;
      for (unsigned j = 0; j < 2; ++j) {
        const auto value = expected[2 * i + j];
        if (values[j] != ast::int_value(in, target, integer, value)) return false;
        const auto id = fields[j].id;
        if (fields[j].at + tree.width(id) > tree.width(rows[i].id) ||
            (value && rows[i].at + fields[j].at != sites[2 * i + j])) return false;
        if (value == 0) {
          if (!tree.is<ast::ValueInit>(id) || tree.get<ast::ValueInit>(id).info.type != integer) return false;
        } else if (!tree.is<ast::Literal>(id) || tree.get<ast::Literal>(id).value != values[j]) return false;
      }
    }
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    return ir.body && ycxx::ir::verify(*ir.body);
  };
  pl::Session warm;
  const auto edit = [&](bool whole) {
    pl::Session cold;
    const auto text = source(whole);
    for (auto* session : {&warm, &cold}) {
      session->set_source(tu, file, text, "use.o", {}, config);
      session->db().set<pp::FileContent>(pp::path_id(header), record);
      check(session->get<pl::Tu>({tu}).object && inspect(*session, text, whole),
            "field and row replacements resume at the next row and stop before an enclosing designator");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident elided row edits match cold output");
    return object;
  };
  const auto before = edit(false);
  const auto after = edit(true);
  check(before && after && before != after, "a whole-row replacement clears the second field");
  for (bool persistent : {false, true}) {
    const auto reject = [&](std::string_view clauses, std::string_view token) {
      const auto input = prefix + (persistent ? "static " : "") + "struct Row rows[2] = {" +
                         std::string(clauses) + "}; return 0; }\n";
      warm.set_source(tu, file, input, "use.o", {}, config);
      const auto& front = warm.get<pl::TuFront>(tu);
      check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == input.find(token) &&
            !warm.get<pl::Tu>({tu}).object, input);
    };
    reject("1, [0].absent = 3, [0] = {7}", "absent");
    reject("[1].tag = 1, 33", "33");
    reject("[2U].key = 1", "2U");
  }
  check(before && edit(false) == before, "repair restores both original field selections and array values");
}

// #4811. N3096 §§6.2.3, 6.7.10. Continue inside the child,
// then resume in its parent. A later field selection preserves siblings.
void nested_auto_fields(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/nested-auto/use.c";
  constexpr auto header = "/nested-auto/fields.h";
  const std::string first = "struct Inner { int left; int mid; int right; };\n"
                            "struct Outer { int head; struct Inner child; int tail; };\n";
  auto missing = first;
  missing.replace(first.find("mid"), 3, "other");
  const std::string prefix = "#include \"fields.h\"\nint read(void) { struct Outer row = {";
  const std::string clauses = ".child = {1, 2, 3}, .child.mid = 4, 5, 6, .head = 7, ";
  const std::string end = "}; return row.child.mid; }\n";
  const auto partial = prefix + clauses + ".child.left = 8" + end;
  const auto whole = prefix + clauses + ".child = {.left = 8}" + end;
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 1 || shapes.size() != 2) return false;
    for (auto name : {"head", "child", "mid", "left"}) {
      const auto token = std::format(".{}", name);
      for (auto at = text.find(token); at != std::string::npos; at = text.find(token, at + 1)) {
        const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at + 1)});
        if (!site || site->path != header || site->offset != first.find(name)) return false;
      }
    }
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto locals = in.seqs.elements(fn.body.locals);
    if (locals.size() != 1 || !tree.is<ast::LocalVar>(locals.front().decl)) return false;
    const auto outer = in.intern_type(ast::TClass{shapes[1].entity});
    const auto inner = in.intern_type(ast::TClass{shapes[0].entity});
    const auto init = tree.get<ast::LocalVar>(locals.front().decl).init.id;
    if (locals.front().type != outer || !tree.is<ast::InitList>(init)) return false;
    const auto list = tree.get<ast::InitList>(init);
    const auto fields = tree.children(list.elems);
    if (list.info.type != outer || fields.size() != 3 || !tree.is<ast::InitList>(fields[1].id)) return false;
    const auto child = tree.get<ast::InitList>(fields[1].id);
    const auto values = tree.children(child.elems);
    if (child.info.type != inner || values.size() != 3) return false;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto matches = [&](ast::NodeId id, unsigned expected) {
      if (!expected) return tree.is<ast::ValueInit>(id) && tree.get<ast::ValueInit>(id).info.type == integer;
      return tree.is<ast::Literal>(id) && tree.get<ast::Literal>(id).value == ast::int_value(in, target, integer, expected);
    };
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    return matches(fields[0].id, 7) && matches(fields[2].id, 6) && matches(values[0].id, 8) &&
           matches(values[1].id, text == partial ? 4 : 0) && matches(values[2].id, text == partial ? 5 : 0) &&
           ir.body && ycxx::ir::verify(*ir.body);
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  const auto edit = [&](const std::string& text, const std::string& types, std::string_view error = {}) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      session->set_source(tu, file, text, "use.o", {}, config);
      session->db().set<pp::FileContent>(pp::path_id(header), types);
      const auto& front = session->get<pl::TuFront>(tu);
      if (error.empty())
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "nested designators retain their own field bindings and normalize both typed lists");
      else
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.find(error) &&
              !session->get<pl::Tu>({tu}).object, text);
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident nested field edits agree with cold compilation");
    return object;
  };
  const auto before = edit(partial, first);
  const auto after = edit(whole, first);
  check(before && after && before != after, "only replacing the entire child clears its middle and last fields");
  edit(partial, missing, "mid");
  // A later designation must not bypass unsupported volatile
  // initialization of an omitted child (N3096 §§6.7.3, 6.7.10).
  auto qualified = first;
  qualified.insert(first.find("struct Inner child"), "volatile ");
  warm.set_source(tu, file, prefix + ".tail = 1}; return 0; }\n", "use.o", {}, config);
  warm.db().set<pp::FileContent>(pp::path_id(header), qualified);
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "skipped volatile children still require qualified initialization");
  edit(prefix + ".child.right = 3, 4, 55" + end, first, "55");
  edit(prefix + ".child = {1, 2, 3, 44}" + end, first, "44");
  check(before && edit(partial, first) == before, "repair restores the original nested initializer and bindings");
}

// #4812. N3096 §§6.2.4, 6.5.2.5, 6.7.10. The same flat clauses
// cross both child boundaries in a named object, array and literal.
void nested_elision(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/nested-flat/use.c";
  constexpr auto header = "/nested-flat/types.h";
  const std::string outer = "struct Outer { int head; struct Inner child; int tail; };\n";
  const auto first = "struct Inner { int left; int right; };\n" + outer;
  const auto moved = "\nstruct Inner { int right; int left; };\n" + outer;
  const auto invalid = "struct Inner { int left; volatile int right; };\n" + outer;
  const std::string prefix = "#include \"types.h\"\nint read(void) {\n";
  const std::string named = "  struct Outer row = {1, 2, 3, 4, .child.left = 9};\n";
  const std::string array = "  struct Outer rows[] = {1, 2, 3, 4, 5, 6, [0].child.left = 9};\n";
  const std::string literal = "  return (struct Outer){1, 2, 3, 4, .child.left = 9}.tail;\n}\n";
  const auto root = prefix + named + array + literal;
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 1 || shapes.size() != 2) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    const auto inner = in.intern_type(ast::TClass{shapes[0].entity});
    const auto record = in.intern_type(ast::TClass{shapes[1].entity});
    if (slots.size() != 3 || slots[0].type != record || slots[2].type != record ||
        !in.types.is<ast::TArray>(slots[1].type) || !in.names.spelling(slots[2].name).empty()) return false;
    for (unsigned i = 0; i < 3; ++i)
      if (!tree.is<ast::LocalVar>(slots[i].decl) || tree.get<ast::LocalVar>(slots[i].decl).local != i) return false;
    const auto type = in.types.get<ast::TArray>(slots[1].type);
    if (type.elem != record || type.bound == ast::ConstId::none || ast::int_bits(in, type.bound) != ast::Bits128{2, 0})
      return false;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto scalar = [&](ast::NodeId id, unsigned value) {
      if (!value) return tree.is<ast::ValueInit>(id) && tree.get<ast::ValueInit>(id).info.type == integer;
      return tree.is<ast::Literal>(id) && tree.get<ast::Literal>(id).value == ast::int_value(in, target, integer, value);
    };
    const auto row = [&](ast::NodeId id, bool partial) {
      if (!tree.is<ast::InitList>(id)) return false;
      const auto list = tree.get<ast::InitList>(id);
      const auto fields = tree.children(list.elems);
      if (list.info.type != record || fields.size() != 3 || !tree.is<ast::InitList>(fields[1].id)) return false;
      const auto child = tree.get<ast::InitList>(fields[1].id);
      const auto values = tree.children(child.elems);
      return child.info.type == inner && values.size() == 2 && scalar(fields[0].id, partial ? 5 : 1) &&
             scalar(values[0].id, partial ? 6 : text == moved ? 2 : 9) &&
             scalar(values[1].id, partial ? 0 : text == moved ? 9 : 3) && scalar(fields[2].id, partial ? 0 : 4);
    };
    const auto rows = tree.get<ast::LocalVar>(slots[1].decl).init.id;
    if (!row(tree.get<ast::LocalVar>(slots[0].decl).init.id, false) || !tree.is<ast::InitList>(rows)) return false;
    const auto elements = tree.children(tree.get<ast::InitList>(rows).elems);
    if (elements.size() != 2 || !row(elements[0].id, false) || !row(elements[1].id, true) ||
        !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
    const auto value = tree.get<ast::Return>(body.back().id).value.id;
    if (!tree.is<ast::ImplicitConversion>(value)) return false;
    const auto field = tree.get<ast::ImplicitConversion>(value).operand.id;
    if (!tree.is<ast::Member>(field) || !tree.is<ast::Assign>(tree.get<ast::Member>(field).object.id)) return false;
    const auto assignment = tree.get<ast::Assign>(tree.get<ast::Member>(field).object.id);
    if (assignment.op != ast::AssignOp::trivial_class_copy || !tree.is<ast::LocalRef>(assignment.lhs.id) ||
        tree.get<ast::LocalRef>(assignment.lhs.id).local != 2 || !row(assignment.rhs.id, false)) return false;
    for (auto at = root.find("left"); at != std::string::npos; at = root.find("left", at + 1)) {
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at)});
      if (!site || site->path != header || site->offset != text.find("left")) return false;
    }
    const auto& ir = session.get<pl::FunctionIr>({tu, fn.entity});
    return ir.body && ycxx::ir::verify(*ir.body);
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  const auto edit = [&](const std::string& text, const std::string& source) {
    pl::Session cold;
    for (auto* session : {&warm, &cold}) {
      session->set_source(tu, file, source, "use.o", {}, config);
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == invalid)
        check(front.has_errors() && !session->get<pl::Tu>({tu}).object, "reject a nested volatile field");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "flat clauses preserve partial children, independent storage and the inferred second row");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "nested brace elision matches a cold translation");
    return object;
  };
  const auto before = edit(first, root);
  edit(moved, root);
  edit(invalid, prefix + array + "return 0; }\n");
  edit(invalid, prefix + literal);
  for (const auto& input : {prefix + "struct Outer rows[] = {1, , 2}; return 0; }",
                            prefix + "return (struct Outer){1, , 2}.tail; }"}) {
    warm.set_source(tu, file, input, "use.o", {}, config);
    warm.db().set<pp::FileContent>(pp::path_id(header), first);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == input.find(", 2") &&
          !warm.get<pl::Tu>({tu}).object, "a missing child initializer is diagnosed at the extra comma");
  }
  check(before && edit(first, root) == before, "restoration recovers all three nested initializers");
}

// #4800. N3096 §§6.2.1, 6.2.3, 6.5.2.5, 6.7.8 and 6.7.10.
// The spelled typedef owns the source reference. The object and
// pointer argument share the canonical type of the underlying record.
void record_literal_typedefs(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto file = "/literal-alias/use.c";
  constexpr auto header = "/literal-alias/entry.h";
  const std::string root =
      "#include \"entry.h\"\n"
      "int inspect(Entry *);\n"
      "int select(void) { return (Entry){3, 7}.key; }\n"
      "int pass(void) { return inspect(&(Alias){.key = 19}); }\n";
  const std::string tagged = "typedef struct Node { int head; int key; } Entry;\n";
  const auto initial = tagged + "typedef Entry Alias;\n";
  const std::string moved = "\ntypedef struct { int key; int head; } Entry;\n\ntypedef Entry Alias;\n";
  const auto other = tagged + "typedef struct Other { int head; int key; } Alias;\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 2 || shapes.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto record = in.intern_type(ast::TClass{shapes.front().entity});
    const auto key = text == moved ? 0u : 1u;
    const auto resolves = [&](std::size_t use, std::string_view name) {
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(use)});
      return site && site->path == header && site->offset == text.find(name);
    };
    if (!resolves(root.find("Entry)"), "Entry;") || !resolves(root.find("Alias)"), "Alias;") ||
        !resolves(root.find("key"), "key;") || !resolves(root.rfind("key"), "key;")) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 1 || in.canonical(slots.front().type) != record ||
          !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      auto expr = tree.get<ast::Return>(body.back().id).value.id;
      if (!i) {
        if (!tree.is<ast::ImplicitConversion>(expr)) return false;
        const auto read = tree.get<ast::ImplicitConversion>(expr);
        if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::Member>(read.operand.id))
          return false;
        const auto member = tree.get<ast::Member>(read.operand.id);
        if (member.field != key) return false;
        expr = member.object.id;
      } else {
        if (!tree.is<ast::Call>(expr)) return false;
        const auto args = tree.children(tree.get<ast::Call>(expr).args);
        if (args.size() != 1 || !tree.is<ast::Unary>(args.front().id)) return false;
        const auto address = tree.get<ast::Unary>(args.front().id);
        if (address.op != ast::UnaryOp::address_of || in.canonical(address.info.type) != ast::pointer_to(in, record))
          return false;
        expr = address.operand.id;
      }
      if (!tree.is<ast::Assign>(expr)) return false;
      const auto init = tree.get<ast::Assign>(expr);
      if (init.op != ast::AssignOp::trivial_class_copy || in.canonical(init.info.type) != record ||
          !tree.is<ast::InitList>(init.rhs.id)) return false;
      const auto list = tree.get<ast::InitList>(init.rhs.id);
      const auto fields = tree.children(list.elems);
      if (in.canonical(list.info.type) != record || fields.size() != 2 || !tree.is<ast::Literal>(fields[key].id))
        return false;
      const auto value = tree.get<ast::Literal>(fields[key].id).value;
      if (value != ast::int_value(in, target, ast::builtin(in, ast::Builtin::int_), i ? 19 : key ? 7 : 3))
        return false;
    }
    return true;
  };
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == other)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find('&') &&
              !session->get<pl::Tu>({tu}).object, "same-layout records remain incompatible argument pointees");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "literal types and member references follow the visible record typedefs");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "literal alias edits agree with cold compilation");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(moved);
  check(before && after && before != after, "the tagless edit changes key's physical ordinal");
  edit(other);
  check(edit(initial) == before, "restoring the synonym repairs the call and declaration bindings");

  const auto reject = [&](const std::string& code) {
    warm.set_source(tu, file, code, "use.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == code.rfind("Alias") &&
          !warm.get<pl::Tu>({tu}).object, code);
  };
  reject(initial + "int bad(int Alias) { return (Alias){}.key; }");
  reject(initial + "int bad(void) { int Alias = 0; return (Alias){}.key; }");
  reject(tagged + "typedef const Entry Alias; int bad(void) { return (Alias){}.key; }");
  reject("typedef unsigned Alias; int bad(void) { return (Alias){7}.key; }");
  reject("typedef union { int key; } Alias; int bad(void) { return (Alias){}.key; }");
  const auto& messages = warm.get<pl::TuFront>(tu).messages;
  check(!messages.empty() && messages.front().text.contains("unsupported C compound literal type"),
        "report a complete union alias as an unsupported literal type");
  warm.set_source(tu, file, initial + "int ok(int Entry) { return (struct Node){Entry}.head; }"
                  "int again(void) { { int Alias = 5; } return (Alias){3, 7}.key; }", "use.o", {}, config);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "shadowing preserves tags and ends at the closing brace");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "entry.cpp", initial + "int f() { return Alias{3, 7}.key; }", "entry.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ continues to use its type conversion syntax");
}

// #4801. N3096 §§6.3.1.1–3, 6.5.2.5 and 6.7.10. Both
// initializers narrow before the member is promoted for addition.
void mixed_integer_record_literals(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::RecordLayoutProbe;
  using K = ast::ConversionKind;
  constexpr auto file = "/mixed-literal/use.c";
  constexpr auto header = "/mixed-literal/fields.h";
  const std::string clauses = "{.stamp = 5, .gap = {}, .ready = n, .code = 257U}";
  const auto root = "#include \"fields.h\"\n"
                    "int literal(int n) { return (struct Data)" + clauses + ".code + 1; }\n"
                    "int declared(int n) { struct Data d = " + clauses + "; return d.code + 1; }\n";
  const auto declaration = [](std::string code) {
    return "struct Data { bool ready; " + code + "; short gap; long stamp; char tail; };\n";
  };
  const auto narrow = declaration("unsigned char code");
  const auto wide = declaration("unsigned short code");
  const auto invalid = declaration("const unsigned char code");
  const auto inspect = [&](pl::Session& session, bool widened) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto layout = widened ? Probe::Value{24, 8, 0, 2, 4, 8, 16} : Probe::Value{24, 8, 0, 1, 2, 8, 16};
    if (unit.front_failed || unit.functions.size() != 2 || session.get<Probe>(tu) != layout) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto word = ast::builtin(in, ast::Builtin::unsigned_int);
    const auto code = ast::builtin(in, widened ? ast::Builtin::unsigned_short : ast::Builtin::unsigned_char);
    const auto convert = [&](ast::NodeId node, K kind, ast::QualType type) {
      if (node == ast::NodeId::none || !tree.is<ast::ImplicitConversion>(node)) return ast::NodeId::none;
      const auto cast = tree.get<ast::ImplicitConversion>(node);
      return cast.conversion == kind && cast.info.type == type ? cast.operand.id : ast::NodeId::none;
    };
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || !tree.is<ast::LocalVar>(slots[1].decl) || !tree.is<ast::Compound>(fn.body.tree))
        return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      const auto expr = tree.get<ast::Return>(body.back().id).value.id;
      if (!tree.is<ast::Binary>(expr)) return false;
      const auto add = tree.get<ast::Binary>(expr);
      if (add.op != ast::BinaryOp::add || add.info.type != integer) return false;
      const auto read = convert(add.lhs.id, K::integral, integer);
      const auto field = convert(read, K::lvalue_to_rvalue, code);
      if (field == ast::NodeId::none || !tree.is<ast::Member>(field)) return false;
      const auto member = tree.get<ast::Member>(field);
      if (member.field != 1 || member.info.type != code) return false;
      auto init = tree.get<ast::LocalVar>(slots[1].decl).init.id;
      if (!i) {
        if (init != ast::NodeId::none || !tree.is<ast::Assign>(member.object.id)) return false;
        init = tree.get<ast::Assign>(member.object.id).rhs.id;
      }
      if (!tree.is<ast::InitList>(init)) return false;
      const auto fields = tree.children(tree.get<ast::InitList>(init).elems);
      if (fields.size() != 5) return false;
      const auto truth = convert(fields[0].id, K::boolean, ast::builtin(in, ast::Builtin::bool_));
      const auto n = convert(truth, K::lvalue_to_rvalue, integer);
      if (n == ast::NodeId::none || !tree.is<ast::LocalRef>(n) || tree.get<ast::LocalRef>(n).local != 0)
        return false;
      const auto value = convert(fields[1].id, K::integral, code);
      const auto stamp = convert(fields[3].id, K::integral, ast::builtin(in, ast::Builtin::long_));
      if (value == ast::NodeId::none || !tree.is<ast::Literal>(value) ||
          tree.get<ast::Literal>(value).value != ast::int_value(in, target, word, 257) ||
          stamp == ast::NodeId::none || !tree.is<ast::Literal>(stamp) ||
          tree.get<ast::Literal>(stamp).value != ast::int_value(in, target, integer, 5)) return false;
      const auto zero = [&](unsigned index, ast::Builtin type) {
        const auto id = fields[index].id;
        return tree.is<ast::ValueInit>(id) && tree.get<ast::ValueInit>(id).info.type == ast::builtin(in, type);
      };
      if (!zero(2, ast::Builtin::short_) || tree.width(fields[2].id) != 2 || !zero(4, ast::Builtin::char_))
        return false;
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ycxx::ir::verify(*lowered.body)) return false;
    }
    return true;
  };
  pp::Config config;
  config.target = &target;
  config.compatibility = mode;
  config.standard = ycxx::lex::SourceStandard::c23;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == invalid)
        check(front.has_errors() && !front.messages.empty() && !session->get<pl::Tu>({tu}).object,
              "a qualified field invalidates the previous literal");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text == wide),
              "declarations and literals convert to each destination and zero explicit and omitted fields");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "mixed integer literal edits match cold compilation");
    return object;
  };
  const auto before = edit(narrow);
  const auto after = edit(wide);
  check(before && after && before != after, "257 wraps to one only in the byte field");
  edit(invalid);
  check(edit(narrow) == before, "repair restores the original conversions, layout and object");
  // #4823. An empty literal initializes even a narrowed integer field.
  const auto bits = declaration("unsigned code : 5");
  warm.set_source(tu, file, bits + "int read(void) { return (struct Data){}.gap; }", "use.o", {}, config);
  check(!warm.get<pl::TuFront>(tu).has_errors() && warm.get<pl::Tu>({tu}).object,
        "an empty literal containing a bit-field materializes a zeroed object");
  for (const auto member : {"const int code", "volatile int code"}) {
    const auto fields = declaration(member);
    const auto prefix = fields + "int bad(void) { return ";
    warm.set_source(tu, file, prefix + "(struct Data){}.gap; }", "use.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset >= prefix.size() &&
          !warm.get<pl::Tu>({tu}).object, "unsupported fields prevent materializing even an empty literal");
  }
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "data.cpp", narrow + "int read() { return Data{true, 7, {}, 5, {}}.code + 1; }",
                 "data.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ accepts representable aggregate clauses and promotes the byte");
}

// #4802. N3096 §§6.3.2.1, 6.5.2.2, 6.5.2.5, 6.5.16.1.
// The literal designates a block object. Its value initializes a
// separate argument object or replaces the named destination.
void record_literal_copies(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/literal-copy/use.c";
  constexpr auto header = "/literal-copy/types.h";
  const std::string call =
      "int take(int, struct Pair);\n"
      "int send(int n) { return take(n++, (Payload){.x = 11, .y = 7}); }\n";
  const std::string store =
      "int store(void) { struct Pair p = {}; p = (Payload){.x = 11, .y = 7}; return p.y; }\n";
  const auto root = "#include \"types.h\"\n" + call + store;
  const std::string pair = "struct Pair { int x; int y; };\n";
  const std::string alias = "typedef struct Pair Payload;\n";
  const auto first = pair + alias;
  const auto moved = "struct Pair { int pad; int x; int y; };\n" + alias;
  const auto wrong = pair + "typedef struct Other { int x; int y; } Payload;\n";
  const auto inspect = [&](pl::Session& session, unsigned count) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 2 || shapes.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto type = in.intern_type(ast::TClass{shapes.front().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 2 || in.canonical(slots[1].type) != type || !tree.is<ast::Compound>(fn.body.tree))
        return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.size() < 2 || !tree.is<ast::Return>(body.back().id)) return false;
      auto value = tree.get<ast::Return>(body.back().id).value.id;
      if (!i) {
        if (!tree.is<ast::UnsequencedCall>(value)) return false;
        const auto args = tree.children(tree.get<ast::UnsequencedCall>(value).args);
        if (args.size() != 2 || !tree.is<ast::Materialize>(args[1].id)) return false;
        const auto object = tree.get<ast::Materialize>(args[1].id);
        if (object.extended != 2 || object.info.category != ast::ValueCategory::xvalue ||
            in.canonical(object.info.type) != type) return false;
        value = object.operand.id;
      } else {
        const auto stmt = body[body.size() - 2].id;
        if (!tree.is<ast::ExprStmt>(stmt)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmt).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
          return false;
        const auto assign = tree.get<ast::ScalarAssign>(discard.operand.id);
        if (assign.op != ast::AssignOp::trivial_class_copy || assign.info.category != ast::ValueCategory::prvalue ||
            in.canonical(assign.info.type) != type || !tree.is<ast::LocalRef>(assign.lhs.id) ||
            tree.get<ast::LocalRef>(assign.lhs.id).local != 0) return false;
        value = assign.rhs.id;
      }
      if (!tree.is<ast::ImplicitConversion>(value)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(value);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || in.canonical(read.info.type) != type ||
          !tree.is<ast::Assign>(read.operand.id)) return false;
      const auto init = tree.get<ast::Assign>(read.operand.id);
      if (init.op != ast::AssignOp::trivial_class_copy || init.info.category != ast::ValueCategory::lvalue ||
          !tree.is<ast::LocalRef>(init.lhs.id) || tree.get<ast::LocalRef>(init.lhs.id).local != 1 ||
          !tree.is<ast::InitList>(init.rhs.id)) return false;
      const auto fields = tree.children(tree.get<ast::InitList>(init.rhs.id).elems);
      if (fields.size() != count || (count == 3 && !tree.is<ast::ValueInit>(fields.front().id))) return false;
      for (unsigned j = 0; j < 2; ++j) {
        const auto field = fields[count - 2 + j].id;
        if (!tree.is<ast::Literal>(field) ||
            tree.get<ast::Literal>(field).value != ast::int_value(in, target, integer, j ? 7 : 11)) return false;
      }
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& graph = *lowered.body;
      const auto& nodes = graph.nodes;
      const auto find = [&](ir::Op op) { return std::ranges::find(nodes, op, &ir::Node::op); };
      const auto invoked = find(ir::Op::call);
      const auto copied = std::ranges::find_last(nodes, ir::Op::copy, &ir::Node::op).begin();
      if (copied == nodes.end()) return false;
      const auto operands = graph.operands_of(ir::NodeId(copied - nodes.begin()));
      if (operands.size() < 3 || operands[1] == operands[2]) return false;
      if (i) {
        if (invoked != nodes.end() ||
            std::ranges::find(copied, nodes.end(), ir::Op::load, &ir::Node::op) == nodes.end()) return false;
      } else {
        if (invoked == nodes.end() || copied >= invoked || std::ranges::count(nodes, ir::Op::add, &ir::Node::op) != 1)
          return false;
        const auto id = ir::NodeId(invoked - nodes.begin());
        const auto imms = graph.imms_of(id);
        const auto args = graph.operands_of(id);
        if (imms.size() < 3 || imms[2] != 2 || args.size() != 3 || args[2] != operands[1]) return false;
      }
    }
    return true;
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == wrong)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("(Payload)") &&
              !session->get<pl::Tu>({tu}).object, "a different record cannot initialize the by-value argument");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text == moved ? 3 : 2),
              "the literal is read before assignment or argument materialization");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident literal copies match cold output");
    return object;
  };
  const auto before = edit(first);
  const auto after = edit(moved);
  check(before && after && before != after, "a wider record changes both aggregate copies");
  edit(wrong);
  check(edit(first) == before, "restoring the alias restores the original by-value call and assignment");
  const auto mismatch = wrong + store;
  warm.set_source(tu, file, mismatch, "use.o", {}, config);
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && !bad.messages.empty() && bad.messages.front().offset == mismatch.find("(Payload)") &&
        !warm.get<pl::Tu>({tu}).object, "assignment rejects a distinct source tag even with identical layout");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "copy.cpp", first + "int take(int, Pair); int send(int n) { return take(n++, Payload{11, 7}); }"
                 "int store() { Pair p{}; p = Payload{11, 7}; return p.y; }", "copy.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ retains its own aggregate argument and assignment conversions");
}

// #4803. N3096 §§6.5.2.5 and 6.8.6.4. Both return paths read a
// complete record into the result object before ending the source lifetime.
void returned_record_literals(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/return-literal/use.c";
  constexpr auto header = "/return-literal/block.h";
  const std::string root =
      "#include \"block.h\"\n"
      "Result make(void) { return (struct Block){}; }\n"
      "struct Block echo(struct Block input) { return input; }\n";
  const std::string block = "struct Block { int lane[2]; };\n";
  const std::string alias = "typedef struct Block Result;\n";
  const auto small = block + alias;
  const auto large = "struct Block { int lane[5]; };\n" + alias;
  const auto other = block + "typedef struct Other { int lane[2]; } Result;\n";
  const auto inspect = [&](pl::Session& session, unsigned lanes) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 2 || shapes.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto record = in.intern_type(ast::TClass{shapes.front().entity});
    const auto array = ast::array_of(in, target, ast::builtin(in, ast::Builtin::int_),
                                     ast::int_value(in, target, target.size_type, lanes));
    if (shapes.front().fields != std::vector{array}) return false;
    for (unsigned i = 0; i < 2; ++i) {
      const auto& fn = unit.functions[i];
      const auto slots = in.seqs.elements(fn.body.locals);
      if (slots.size() != 1 || in.canonical(slots.front().type) != record ||
          !tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (body.empty() || !tree.is<ast::Return>(body.back().id)) return false;
      const auto returned = tree.get<ast::Return>(body.back().id).value;
      if (!tree.is<ast::ImplicitConversion>(returned.id)) return false;
      const auto value = tree.get<ast::ImplicitConversion>(returned.id);
      if (value.conversion != ast::ConversionKind::lvalue_to_rvalue ||
          value.info.category != ast::ValueCategory::prvalue || in.canonical(value.info.type) != record)
        return false;
      auto source = value.operand.id;
      if (!i) {
        if (!tree.is<ast::Assign>(source) || !tree.is<ast::LocalVar>(slots.front().decl) ||
            tree.get<ast::LocalVar>(slots.front().decl).init.id != ast::NodeId::none) return false;
        const auto init = tree.get<ast::Assign>(source);
        if (init.op != ast::AssignOp::trivial_class_copy || init.info.category != ast::ValueCategory::lvalue ||
            !tree.is<ast::InitList>(init.rhs.id)) return false;
        const auto fields = tree.children(tree.get<ast::InitList>(init.rhs.id).elems);
        if (fields.size() != 1 || !tree.is<ast::ValueInit>(fields.front().id) ||
            tree.get<ast::ValueInit>(fields.front().id).info.type != array) return false;
        source = init.lhs.id;
      }
      if (!tree.is<ast::LocalRef>(source) || tree.get<ast::LocalRef>(source).local != 0) return false;
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body)) return false;
      const auto& graph = *lowered.body;
      // The shared IR reserves entry position zero for the result,
      // even when the native ABI can use registers for this record.
      if (graph.byval_params != (i ? 2u : 0u)) return false;
      const auto& nodes = graph.nodes;
      const auto copy = std::ranges::find_last(nodes, ir::Op::copy, &ir::Node::op).begin();
      const auto ret = std::ranges::find(nodes, ir::Op::ret, &ir::Node::op);
      if (copy == nodes.end() || ret == nodes.end() || copy >= ret) return false;
      const auto args = graph.operands_of(ir::NodeId(copy - nodes.begin()));
      if (args.size() < 3 || !graph.value(args[1]).param || args[1] == args[2]) return false;
      if (!i) {
        const auto source_slot = args[2];
        if (graph.value(source_slot).param) return false;
        auto end = copy + 1;
        for (; end != ret; ++end)
          if (end->op == ir::Op::obj__end &&
              std::ranges::contains(graph.operands_of(ir::NodeId(end - nodes.begin())), source_slot)) break;
        if (end == ret) return false;
      }
    }
    return true;
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == other)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("(struct Block)") &&
              !session->get<pl::Tu>({tu}).object, "the return rejects an unrelated record with identical layout");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text == small ? 2 : 5),
              "literal and parameter returns both read the record into the caller's result object");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident record literal returns match cold compilation");
    return object;
  };
  const auto before = edit(small);
  const auto after = edit(large);
  check(before && after && before != after, "the header edit crosses the native indirect result threshold");
  edit(other);
  check(edit(small) == before, "repair restores the result identity and original return convention");
  const std::string pair = "struct Pair { int first; int last; };\n";
  warm.set_source(tu, file, pair + "struct Pair make(int n) { return (struct Pair){.last = 9, .first = n}; }",
                  "use.o", {}, config);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "return a nonempty literal with the parameter and constant fields");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "pair.cpp", pair + "Pair make(int n) { return Pair{n, 9}; }", "pair.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ aggregate returns retain their own initialization path");
}

// #4805. N3096 §§6.2.4, 6.5.2.5, 6.5.3.2 and 6.5.16.1.
// The pointer keeps the literal's address past the first full expression.
void stored_record_literal_addresses(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/saved-address/read.c";
  constexpr auto header = "/saved-address/x.h";
  const std::string root = "#include \"x.h\"\n"
      "int f(int n) { struct X *p; p = &(struct X){n}; return p->field; }\n";
  const std::string first = "struct X { int field; };\n";
  const std::string moved = "struct X { int pad; int field; };\n";
  const std::string missing = "struct X { int pad; };\n";
  const auto inspect = [&](pl::Session& session, unsigned ordinal) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 3 || !in.types.is<ast::TClass>(slots[2].type) ||
        slots[1].type != ast::pointer_to(in, slots[2].type) || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.size() < 2 || !tree.is<ast::ExprStmt>(body[body.size() - 2].id) ||
        !tree.is<ast::Return>(body.back().id)) return false;
    const auto stmt = tree.get<ast::ExprStmt>(body[body.size() - 2].id).expr;
    if (!tree.is<ast::ImplicitConversion>(stmt.id)) return false;
    const auto discard = tree.get<ast::ImplicitConversion>(stmt.id);
    if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id))
      return false;
    const auto store = tree.get<ast::ScalarAssign>(discard.operand.id);
    if (store.op != ast::AssignOp::assign || !tree.is<ast::LocalRef>(store.lhs.id) ||
        tree.get<ast::LocalRef>(store.lhs.id).local != 1 || !tree.is<ast::Unary>(store.rhs.id)) return false;
    const auto address = tree.get<ast::Unary>(store.rhs.id);
    if (address.op != ast::UnaryOp::address_of || address.info.type != slots[1].type ||
        !tree.is<ast::Assign>(address.operand.id)) return false;
    const auto init = tree.get<ast::Assign>(address.operand.id);
    if (init.op != ast::AssignOp::trivial_class_copy || !tree.is<ast::LocalRef>(init.lhs.id) ||
        tree.get<ast::LocalRef>(init.lhs.id).local != 2 || !tree.is<ast::InitList>(init.rhs.id)) return false;
    const auto fields = tree.children(tree.get<ast::InitList>(init.rhs.id).elems);
    if (fields.size() != ordinal + 1 || !tree.is<ast::ImplicitConversion>(fields.front().id) ||
        (ordinal && !tree.is<ast::ValueInit>(fields.back().id))) return false;
    const auto read = tree.get<ast::ImplicitConversion>(fields.front().id);
    if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || !tree.is<ast::LocalRef>(read.operand.id) ||
        tree.get<ast::LocalRef>(read.operand.id).local != 0) return false;

    const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!lowered.body || !ir::verify(*lowered.body)) return false;
    const auto& g = *lowered.body;
    std::optional<ir::ValueId> pointer, literal, receiver, field, result;
    bool ended = false;
    for (auto node : g.nodes_of(ir::BlockId{0})) {
      const auto op = g.node(node).op;
      const auto args = g.operands_of(node);
      if (op == ir::Op::alloc && g.imms_of(node).front() == std::to_underlying(slots[1].type))
        pointer = g.results_of(node).back();
      if (op == ir::Op::store && args[1] == pointer) {
        if (literal || g.value(args.back()).param) return false;
        literal = args.back();
        const auto origin = ir::NodeId(g.value(*literal).def);
        if (g.node(origin).op != ir::Op::alloc || g.imms_of(origin).front() != std::to_underlying(slots[2].type))
          return false;
      }
      if (op == ir::Op::load && args[1] == pointer && literal) receiver = g.results_of(node).back();
      if (op == ir::Op::ptr_member && args.front() == receiver &&
          g.imms_of(node).back() == ir::encode({ir::Step::field, ordinal})) field = g.results_of(node).front();
      if (op == ir::Op::load && args[1] == field) result = g.results_of(node).back();
      if (op == ir::Op::obj__end && args[1] == literal) {
        if (!result) return false;
        ended = true;
      }
      if (op == ir::Op::ret) return ended && args.back() == result;
    }
    return false;
  };
  pp::Config config;
  config.target = &target;
  config.compatibility = mode;
  config.standard = ycxx::lex::SourceStandard::c23;
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == missing)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("field") &&
              !session->get<pl::Tu>({tu}).object, "diagnose the missing field at the later pointer access");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text == moved ? 1 : 0),
              "the saved address reaches the field read before the literal lifetime ends");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "saved literal addresses compile equally cold and resident");
    return object;
  };
  const auto before = edit(first);
  const auto after = edit(moved);
  check(before && after && before != after, "the new field position selects the omitted zero initializer");
  edit(missing);
  check(edit(first) == before, "repair restores the original member read");
  const auto start = first + "int mutate(int n) { struct X *p; ";
  warm.set_source(tu, file, start + "p = &(struct X){n}; p->field = 9; return p->field; }", "read.o", {}, config);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "the saved pointer designates a mutable object");
  const auto reject = [&](const std::string& text, std::string_view token) {
    warm.set_source(tu, file, text, "read.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(token) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  reject("struct Other { int field; }; " + start + "p = &(struct Other){n}; return p->field; }", "&");
  reject(start + "if (n) goto skip; p = &(struct X){n}; skip: return p->field; }", "p->field");
}

// #4806. N3096 §§6.2.4, 6.5.2.5 and 6.7.10. Each initializer
// owns a literal. The declarator comma follows the first closing brace.
void record_literal_initializers(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  constexpr auto file = "/literal-init/use.c";
  constexpr auto header = "/literal-init/x.h";
  const std::string root = "#include \"x.h\"\n"
      "int f(int n) { struct X a = (struct X){n, 2}, b = (struct X){.y = 5}; return a.x + b.y; }\n";
  const std::string first = "struct X { int x; int y; };\n";
  const std::string moved = "\nstruct X { int y; int x; };\n";
  const std::string missing = "struct X { int x; int z; };\n";
  const auto inspect = [&](pl::Session& session, unsigned y) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    if (unit.front_failed || unit.functions.size() != 1 || shapes.size() != 1) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto record = in.intern_type(ast::TClass{shapes.front().entity});
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto slots = in.seqs.elements(fn.body.locals);
    if (slots.size() != 5 || !tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.size() < 2 || !tree.is<ast::DeclStmt>(body[body.size() - 2].id) ||
        !tree.is<ast::Return>(body.back().id)) return false;
    const auto vars = tree.children(tree.get<ast::DeclStmt>(body[body.size() - 2].id).decls);
    if (vars.size() != 2) return false;
    std::array<ast::u32, 2> literals{};
    for (unsigned i = 0; i < 2; ++i) {
      if (!tree.is<ast::LocalVar>(vars[i].id)) return false;
      const auto var = tree.get<ast::LocalVar>(vars[i].id);
      if (var.local >= slots.size() || slots[var.local].type != record || slots[var.local].decl != vars[i].id ||
          in.names.spelling(slots[var.local].name) != (i ? "b" : "a") ||
          !tree.is<ast::ImplicitConversion>(var.init.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(var.init.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != record ||
          !tree.is<ast::Assign>(read.operand.id)) return false;
      const auto init = tree.get<ast::Assign>(read.operand.id);
      if (init.op != ast::AssignOp::trivial_class_copy || init.info.category != ast::ValueCategory::lvalue ||
          !tree.is<ast::LocalRef>(init.lhs.id) || !tree.is<ast::InitList>(init.rhs.id)) return false;
      const auto slot = tree.get<ast::LocalRef>(init.lhs.id).local;
      if (slot >= slots.size() || slots[slot].type != record || !in.names.spelling(slots[slot].name).empty() ||
          !tree.is<ast::LocalVar>(slots[slot].decl) ||
          tree.get<ast::LocalVar>(slots[slot].decl).init.id != ast::NodeId::none) return false;
      literals[i] = slot;
      const auto fields = tree.children(tree.get<ast::InitList>(init.rhs.id).elems);
      if (fields.size() != 2) return false;
      const auto value = fields[i ? y : 1].id;
      if (!tree.is<ast::Literal>(value) ||
          tree.get<ast::Literal>(value).value != ast::int_value(in, target, integer, i ? 5 : 2)) return false;
      if (i) {
        if (!tree.is<ast::ValueInit>(fields[1 - y].id)) return false;
      } else {
        if (!tree.is<ast::ImplicitConversion>(fields.front().id)) return false;
        const auto param = tree.get<ast::ImplicitConversion>(fields.front().id);
        if (!tree.is<ast::LocalRef>(param.operand.id) || tree.get<ast::LocalRef>(param.operand.id).local != 0)
          return false;
      }
    }
    if (literals[0] == literals[1]) return false;
    const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& g = *generated.body;
    // Exclude short-lived initialization temporaries. Only the two
    // literals and their named destinations survive to the member reads. Pure arithmetic
    // on the loaded integers may follow the lifetime ends.
    std::vector<ir::ValueId> allocated, live;
    std::vector<std::pair<ir::ValueId, ir::ValueId>> copies;
    std::vector<ir::ValueId> bases, reads;
    bool added = false;
    for (auto node : g.nodes_of(ir::BlockId{0})) {
      const auto op = g.node(node).op;
      const auto inputs = g.operands_of(node);
      if (op == ir::Op::alloc && g.imms_of(node).front() == std::to_underlying(record))
        allocated.push_back(g.results_of(node).back());
      if (op == ir::Op::obj__begin && std::ranges::contains(allocated, inputs[1])) live.push_back(inputs[1]);
      if (op == ir::Op::copy) copies.emplace_back(inputs[1], inputs[2]);
      if (op == ir::Op::obj__end) std::erase(live, inputs[1]);
      if (op == ir::Op::load && !g.value(inputs[1]).param) {
        const auto field = ir::NodeId(g.value(inputs[1]).def);
        if (g.node(field).op != ir::Op::ptr_member) continue;
        const auto base = g.operands_of(field).front();
        if (live.size() != 4) return false;
        std::vector<ir::ValueId> seen;
        bool destination = false;
        for (const auto& [dst, src] : copies) {
          if (!std::ranges::contains(live, dst) || !std::ranges::contains(live, src)) continue;
          if (src == dst || std::ranges::contains(seen, dst) || std::ranges::contains(seen, src)) return false;
          destination |= dst == base;
          seen.push_back(dst);
          seen.push_back(src);
        }
        if (seen.size() != 4 || !destination || std::ranges::contains(bases, base)) return false;
        bases.push_back(base);
        reads.push_back(g.results_of(node).back());
      }
      if (op == ir::Op::add) {
        if (reads.size() != 2 || !std::ranges::is_permutation(inputs, reads)) return false;
        added = true;
      }
    }
    return added && live.empty();
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == missing)
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find(".y") + 1 &&
              !session->get<pl::Tu>({tu}).object, "diagnose the second initializer's missing designator");
      else
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text == moved ? 0 : 1),
              "both declarators copy distinct literal objects that live through the return expression");
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "resident literal initializers match cold output");
    return object;
  };
  const auto before = edit(first);
  const auto after = edit(moved);
  check(before && after && before != after, "swapping fields changes a.x but preserves the designated b.y");
  edit(missing);
  check(edit(first) == before, "repair restores both original initializer lists");
  const auto reject = [&](const std::string& code, std::string_view at) {
    warm.set_source(tu, file, code, "use.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == code.rfind(at) &&
          !warm.get<pl::Tu>({tu}).object, code);
  };
  reject(first + "struct Y { int x; int y; }; int f(void) { struct X a = (struct Y){}; return 0; }", "(struct Y)");
  reject(first + "typedef struct X Alias; int f(void) { struct X Alias = (Alias){}; return 0; }", "Alias)");
}

// #4796. N3096 §§6.5.2.1, 6.6 and 7.21. The stride includes
// trailing padding between records, even when the leaf is a char.
void indexed_record_offsets(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  using Stride = c23_tentative_object_test::RecordArrayStrideProbe;
  namespace ir = ycxx::ir;
  constexpr auto file = "/indexed-offset/read.c";
  constexpr auto header = "/indexed-offset/grid.h";
  const std::string root =
      "#include \"grid.h\"\n"
      "unsigned long offset(void) { return __builtin_offsetof(struct Grid, rows[1 + 1].flag); }\n";
  const std::string grid = "struct Grid { char prefix; struct Cell rows[3]; int tail; };\n";
  const auto initial = "struct Cell { int key; char flag; };\n" + grid;
  const auto changed = "\nstruct Cell { long key; char flag; };\n" + grid;
  auto shorter = changed;
  shorter.replace(shorter.find("[3]"), 3, "[2]");
  auto missing = changed;
  missing.replace(missing.find("flag"), 4, "mark");
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const bool wide = text == changed;
    const auto layout = wide ? Probe::Value{{16, 8, 0, 8}, {64, 8, 0, 8, 56}}
                             : Probe::Value{{8, 4, 0, 4}, {32, 4, 0, 4, 28}};
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 1 || session.get<Probe>(tu) != layout ||
        session.get<Stride>(tu) != layout.front().front()) return false;
    for (const auto name : {"Grid", "rows", "flag"}) {
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(root.find(name))});
      if (!site || site->path != header || site->offset != text.find(name)) return false;
    }
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto& fn = unit.functions.front();
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.size() != 1 || !tree.is<ast::Return>(body.front().id)) return false;
    const auto node = tree.get<ast::Return>(body.front().id).value.id;
    if (!tree.is<ast::Literal>(node)) return false;
    const auto literal = tree.get<ast::Literal>(node);
    const auto type = ast::builtin(in, target.size_type);
    const auto expected = ast::int_value(in, target, type, wide ? 48 : 24);
    const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
    if (literal.info.type != type || literal.value != expected || !generated.body || !ir::verify(*generated.body))
      return false;
    const auto& g = *generated.body;
    const auto ret = std::ranges::find(g.nodes, ir::Op::ret, &ir::Node::op);
    if (ret == g.nodes.end() || std::ranges::contains(g.nodes, ir::Op::ptr_add, &ir::Node::op)) return false;
    const auto v = g.value(g.operands_of(ir::NodeId(ret - g.nodes.begin())).back());
    return !v.param && v.type == ir::Ty::of(type) && g.node(ir::NodeId(v.def)).op == ir::Op::const_ &&
           g.imms_of(ir::NodeId(v.def)).front() == std::to_underlying(expected);
  };
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& text, std::string_view error = {}) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (error.empty()) {
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "an indexed offset includes both the padded stride and the leaf displacement");
      } else {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find(error) &&
              !session->get<pl::Tu>({tu}).object, "diagnose the failing index or field and withdraw the old object");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "cold and resident indexed offsets agree");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(changed);
  check(before && after && before != after, "changing the element type changes the emitted constant");
  edit(shorter, "1 + 1");
  edit(missing, "flag");
  check(edit(initial) == before, "repair restores the initial element layout, bindings and object");

  const auto source = [&](const std::string& text) { warm.set_source(tu, file, text, "read.o", {}, config); };
  source("struct Box { int keys[2]; }; unsigned long f(void) { return __builtin_offsetof(struct Box, keys[1]); }"
         "static_assert(__builtin_offsetof(struct Box, keys[1]) == 4);");
  check(warm.get<pl::Tu>({tu}).object.has_value(), "the last element of a fixed scalar array has a direct offset");
  source("struct Matrix { int n; short values[2][3]; }; enum { Row = 1 };"
         "enum { Last = __builtin_offsetof(struct Matrix, values[Row][3 - 1]) };"
         "static_assert(Last == 14);");
  check(warm.get<pl::Tu>({tu}).object.has_value(), "array dimensions use their own stride and constant index");

  // These are boundaries of the supported designators, not portability
  // assertions about one-past addresses or flexible members.
  const auto unsupported = [&](const std::string& text, std::string_view at) {
    source(text);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(at) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  const std::string prefix = "struct Box { int keys[2]; }; unsigned long f(int i) { return __builtin_offsetof(struct Box, keys[";
  for (const auto index : {"i", "i++", "-1", "2", "3", "0x100000000ULL"})
    unsupported(prefix + index + "]); }", index);
  unsupported("struct Packet { int n; char bytes[]; };"
              "unsigned long f(void) { return __builtin_offsetof(struct Packet, bytes[0]); }", "0");
  unsupported("struct Matrix { short values[2][3]; };"
              "unsigned long f(void) { return __builtin_offsetof(struct Matrix, values[0][3]); }", "3");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "stride.cpp", initial +
                 "static_assert(__builtin_offsetof(Grid, rows) + 2 * sizeof(Cell) + __builtin_offsetof(Cell, flag) == 24);",
                 "stride.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "the C++ control uses the same padded element stride");
}

// #4795. N3096 §§6.5.2.3, 6.6 and 7.21, DR 496. Each owner has
// a value member. Only the promoted leaf contributes the final offset.
void nested_record_offsets(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  namespace ir = ycxx::ir;
  constexpr auto file = "/nested-offset/read.c";
  constexpr auto header = "/nested-offset/layout.h";
  const std::string root =
      "#include \"layout.h\"\n"
      "enum { Position = __builtin_offsetof(Outer, box.node.value) };\n"
      "static_assert(Position == EXPECTED);\n"
      "unsigned long offset(void) { return __builtin_offsetof(struct Host, box.node.value); }\n";
  const std::string owners =
      "union Choice { struct Leaf node; int value; };\n"
      "struct Host { int value; union Choice box; };\n"
      "typedef struct Host Outer;\n";
  const auto initial = "struct Leaf { int mark; union { int value; int flag; }; };\n" + owners + "#define EXPECTED 8\n";
  const auto changed = "\nstruct Leaf { long mark; union { int flag; int value; }; };\n" + owners + "#define EXPECTED 16\n";
  auto missing = changed;
  missing.replace(missing.find("value"), 5, "other");
  pp::Config config;
  config.target = &target;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.compatibility = mode;
  const auto inspect = [&](pl::Session& session, const std::string& layout) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const bool wide = layout == changed;
    const auto geometry = wide ? Probe::Value{{4, 4, 0, 0}, {16, 8, 0, 8}, {16, 8, 0, 0}, {24, 8, 0, 8}}
                               : Probe::Value{{4, 4, 0, 0}, {8, 4, 0, 4}, {8, 4, 0, 0}, {12, 4, 0, 4}};
    if (unit.front_failed || unit.functions.size() != 1 || session.get<Probe>(tu) != geometry) return false;
    const auto resolves = [&](std::size_t use, std::string_view written) {
      const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(use)});
      return site && site->path == header && site->offset == layout.find(written);
    };
    if (!resolves(root.find("Outer"), "Outer;") || !resolves(root.find("Host"), "Host {")) return false;
    for (const auto start : {root.find("box.node.value"), root.rfind("box.node.value")})
      if (!resolves(start, "box;") || !resolves(start + 4, "node;") || !resolves(start + 9, "value;")) return false;
    const auto& fn = unit.functions.front();
    auto& in = session.interners();
    const auto& tree = in.ast;
    if (!tree.is<ast::Compound>(fn.body.tree)) return false;
    const auto body = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
    if (body.size() != 1 || !tree.is<ast::Return>(body.front().id)) return false;
    const auto expr = tree.get<ast::Return>(body.front().id).value;
    if (!tree.is<ast::Literal>(expr.id)) return false;
    const auto literal = tree.get<ast::Literal>(expr.id);
    const auto type = ast::builtin(in, target.size_type);
    const auto expected = ast::int_value(in, target, type, wide ? 16 : 8);
    const auto at = fn.body_offset + body.front().at + expr.at;
    if (literal.info.type != type || literal.value != expected ||
        session.byte_offset(tu, {fn.item, at}) != root.rfind("__builtin_offsetof") ||
        session.byte_offset(tu, {fn.item, at + tree.width(expr.id) - 1}) != root.rfind(')')) return false;
    const auto& generated = session.get<pl::FunctionIr>({tu, fn.entity});
    if (!generated.body || !ir::verify(*generated.body)) return false;
    const auto& g = *generated.body;
    const auto ret = std::ranges::find(g.nodes, ir::Op::ret, &ir::Node::op);
    if (ret == g.nodes.end() || std::ranges::contains(g.nodes, ir::Op::ptr_member, &ir::Node::op)) return false;
    const auto v = g.value(g.operands_of(ir::NodeId(ret - g.nodes.begin())).back());
    return !v.param && v.type == ir::Ty::of(type) && g.node(ir::NodeId(v.def)).op == ir::Op::const_ &&
           g.imms_of(ir::NodeId(v.def)).front() == std::to_underlying(expected);
  };
  pl::Session warm;
  warm.set_source(tu, file, root, "read.o", {}, config);
  const auto edit = [&](const std::string& text) {
    pl::Session cold;
    cold.set_source(tu, file, root, "read.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (text == missing) {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == root.find("value") &&
              !session->get<pl::Tu>({tu}).object, "the missing leaf cannot bind to an enclosing member");
      } else {
        check(!front.has_errors() && session->get<pl::Tu>({tu}).object && inspect(*session, text),
              "the enum and function use the same nested offsets and bind each path component");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "cold and resident nested offsets agree");
    return object;
  };
  pl::Session declarations;
  declarations.set_source(tu, file, initial, "layout.o", {}, config);
  check(declarations.get<pl::Tu>({tu}).object.has_value() &&
        declarations.get<Probe>(tu) == Probe::Value{{4, 4, 0, 0}, {8, 4, 0, 4}, {8, 4, 0, 0}, {12, 4, 0, 4}},
        "the anonymous union, leaf, named union and host have independent physical layouts");
  const auto before = edit(initial);
  const auto after = edit(changed);
  check(before && after && before != after, "alignment edits change offsets at both levels of the path");
  edit(missing);
  check(edit(initial) == before, "repair restores nested offset bindings and emitted constants");

  const std::string nested = "struct Box { int tag; struct { int prefix; int key; } item; };\n";
  const auto valid = nested + "static_assert(__builtin_offsetof(struct Box, item.key) == 8);\n";
  warm.set_source(tu, file, valid, "read.o", {}, config);
  check(warm.get<pl::Tu>({tu}).object.has_value(), "a named inline child contributes its own field offset");
  const auto reject = [&](const std::string& text, std::string_view token) {
    warm.set_source(tu, file, text, "read.o", {}, config);
    const auto& front = warm.get<pl::TuFront>(tu);
    check(front.has_errors() && !front.messages.empty() && front.messages.front().offset == text.rfind(token) &&
          !warm.get<pl::Tu>({tu}).object, text);
  };
  reject(nested + "unsigned long f(void) { return __builtin_offsetof(struct Box, absent.key); }", "absent");
  reject(nested + "unsigned long f(void) { return __builtin_offsetof(struct Box, item.absent); }", "absent");
  reject("struct Leaf { int key; }; struct Box { struct Leaf *ptr; };"
         "unsigned long f(void) { return __builtin_offsetof(struct Box, ptr.key); }", "key");
  reject("struct Bits { unsigned mask:3; }; struct Box { struct Bits bits; };"
         "unsigned long f(void) { return __builtin_offsetof(struct Box, bits.mask); }", "mask");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "inline.cpp", "struct Item { int prefix; int key; }; struct Box { int tag; Item item; };"
                 "static_assert(__builtin_offsetof(Box, item) + __builtin_offsetof(Item, key) == 8);", "inline.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ preserves the two component offsets");
}

// #4794. N3096 §§6.7.2.1, 6.5.2.3, 7.21. The promoted names
// denote their original subobjects, not additional fields of Host.
void anonymous_record_members(const ast::Target& target, ast::Compatibility mode) {
  namespace ir = ycxx::ir;
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  constexpr auto file = "/anonymous/use.c";
  constexpr auto header = "/anonymous/host.h";
  const std::string initial = "struct Host { int lead; struct { int x; int y; }; union { int u; int v; }; };\n";
  const std::string moved = "struct Host { int lead; int pad; struct { int y; int x; }; union { int v; int u; }; };\n";
  const std::string root =
      "#include \"host.h\"\n"
      "int write_x(struct Host *p) { p->x = 31; return p->x; }\n"
      "int write_u(struct Host *p) { p->u = 47; return p->u; }\n"
      "int peek(const struct Host *p) { return p->v; }\n"
      "unsigned long first(void) { return __builtin_offsetof(struct Host, x); }\n"
      "unsigned long second(void) { return __builtin_offsetof(struct Host, u); }\n"
      "unsigned long third(void) { return __builtin_offsetof(struct Host, v); }\n";
  const auto inspect = [&](pl::Session& session, const std::string& text) {
    const auto& unit = session.get<pl::TuUnit>(tu);
    const auto& shapes = session.get<pl::UnitShapes>(tu).classes;
    const bool edited = text == moved;
    const auto base = edited ? 2u : 1u;
    const auto layout = edited ? Probe::Value{{8, 4, 0, 4}, {4, 4, 0, 0}, {20, 4, 0, 4, 8, 16}}
                               : Probe::Value{{8, 4, 0, 4}, {4, 4, 0, 0}, {16, 4, 0, 4, 12}};
    if (unit.front_failed || unit.functions.size() != 6 || shapes.size() != 3 || shapes[0].union_ ||
        !shapes[1].union_ || shapes[2].union_ || shapes[2].fields.size() != base + 2 ||
        shapes[0].entity == shapes[1].entity || session.get<Probe>(tu) != layout) return false;
    auto& in = session.interners();
    const auto& tree = in.ast;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto size_type = ast::builtin(in, target.size_type);
    const std::array names{"x", "u", "v"};
    for (unsigned i = 0; i < names.size(); ++i) {
      const auto child = i == 0 ? 0u : 1u;
      const auto ordinal = (i == 2) != edited ? 1u : 0u;
      const auto type = in.intern_type(ast::TClass{shapes[child].entity});
      if (shapes[2].fields[base + child] != type || shapes[child].fields != std::vector{integer, integer}) return false;
      const auto cv = i == 2 ? ast::Cv::const_ : ast::Cv::none;
      const auto field = [&](ast::NodeId id) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto leaf = tree.get<ast::Member>(id);
        if (leaf.arrow || leaf.field != ordinal || leaf.info.category != ast::ValueCategory::lvalue ||
            leaf.info.type != in.qualified(integer, cv) || leaf.member == ast::EntityId::none ||
            !tree.is<ast::Member>(leaf.object.id)) return false;
        const auto physical = tree.get<ast::Member>(leaf.object.id);
        return physical.arrow && physical.field == base + child && physical.info.type == in.qualified(type, cv) &&
               physical.info.category == ast::ValueCategory::lvalue;
      };
      const auto& fn = unit.functions[i];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != (i == 2 ? 1u : 2u) || !tree.is<ast::Return>(stmts.back().id)) return false;
      if (i != 2) {
        if (!tree.is<ast::ExprStmt>(stmts.front().id)) return false;
        const auto expr = tree.get<ast::ExprStmt>(stmts.front().id).expr;
        if (!tree.is<ast::ImplicitConversion>(expr.id)) return false;
        const auto discard = tree.get<ast::ImplicitConversion>(expr.id);
        if (discard.conversion != ast::ConversionKind::to_void || !tree.is<ast::ScalarAssign>(discard.operand.id) ||
            !field(tree.get<ast::ScalarAssign>(discard.operand.id).lhs.id)) return false;
      }
      const auto result = tree.get<ast::Return>(stmts.back().id).value;
      if (!tree.is<ast::ImplicitConversion>(result.id)) return false;
      const auto read = tree.get<ast::ImplicitConversion>(result.id);
      if (read.conversion != ast::ConversionKind::lvalue_to_rvalue || read.info.type != integer ||
          !field(read.operand.id)) return false;
      const auto& lowered = session.get<pl::FunctionIr>({tu, fn.entity});
      if (!lowered.body || !ir::verify(*lowered.body) ||
          std::ranges::contains(lowered.body->nodes, ir::Op::copy, &ir::Node::op)) return false;

      const auto& query = unit.functions[i + 3];
      if (!tree.is<ast::Compound>(query.body.tree)) return false;
      const auto body = tree.children(tree.get<ast::Compound>(query.body.tree).stmts);
      if (body.size() != 1 || !tree.is<ast::Return>(body.front().id)) return false;
      const auto offset = tree.get<ast::Return>(body.front().id).value;
      if (!tree.is<ast::Literal>(offset.id)) return false;
      const auto literal = tree.get<ast::Literal>(offset.id);
      const auto bytes = layout.back()[base + child + 2] + layout[child][ordinal + 2];
      if (literal.info.type != size_type || literal.value != ast::int_value(in, target, size_type, bytes)) return false;
      const auto resolves = [&](std::size_t at) {
        const auto site = session.get<pl::DefinitionAt>({tu, pp::path_id(file), ast::u32(at)});
        return site && site->path == header && site->offset == text.find(std::format("{};", names[i]));
      };
      const auto access = std::format("p->{}", names[i]);
      if (!resolves(root.find(access) + 3) || !resolves(root.rfind(access) + 3) ||
          !resolves(root.find(std::format(", {});", names[i])) + 2)) return false;
    }
    return true;
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  pl::Session warm;
  warm.set_source(tu, file, root, "use.o", {}, config);
  const auto edit = [&](const std::string& text, bool collision = false) {
    pl::Session cold;
    cold.set_source(tu, file, root, "use.o", {}, config);
    for (auto* session : {&warm, &cold}) {
      session->db().set<pp::FileContent>(pp::path_id(header), text);
      const auto& front = session->get<pl::TuFront>(tu);
      if (collision) {
        check(front.has_errors() && !front.messages.empty() && front.messages.front().source &&
              front.messages.front().source->first.column == text.rfind("x;") + 1 &&
              front.messages.front().notes.size() == 1 && front.messages.front().notes.front().source &&
              front.messages.front().notes.front().source->first.column == text.find("x;") + 1 &&
              !session->get<pl::Tu>({tu}).object, "the later declaration cites the first colliding name");
      } else {
        check(!front.has_errors() && inspect(*session, text) && session->get<pl::Tu>({tu}).object,
              "promoted fields preserve physical paths, qualifiers, source bindings and offsets");
      }
    }
    const auto object = warm.get<pl::Tu>({tu}).object;
    check(object == cold.get<pl::Tu>({tu}).object, "anonymous member edits agree with cold compilation");
    return object;
  };
  const auto before = edit(initial);
  const auto after = edit(moved);
  check(before && after && before != after, "moving the leaf and physical parent changes native offsets");
  edit("struct Host { int x; struct { int x; }; };\n", true);
  edit("struct Host { union { int x; }; int x; };\n", true);
  edit("struct Host { struct { int x; }; union { int x; }; };\n", true);
  check(edit(initial) == before, "repair restores the original anonymous members and object");
  warm.set_source(tu, file, "#include \"host.h\"\nint bad(const struct Host *p) { p->x = 1; return 0; }",
                  "use.o", {}, config);
  check(warm.get<pl::TuFront>(tu).has_errors() && !warm.get<pl::Tu>({tu}).object,
        "a promoted field of a const host remains unmodifiable");
  config.standard = ycxx::lex::SourceStandard::cxx26;
  pl::Session cpp;
  cpp.set_source(tu, "union.cpp", "struct Host { int lead; union { int u; int v; }; };"
                 "int set(Host *p) { p->u = 47; return p->u; }", "union.o", {}, config);
  check(cpp.get<pl::Tu>({tu}).object.has_value(), "C++ retains its anonymous union access path");
}

// #4074.
void tagged_inline_record_members(const ast::Target& target, ast::Compatibility mode) {
  using Probe = c23_tentative_object_test::InlineRecordLayoutsProbe;
  // N3096 §§6.7.2.1, 6.7.2.3; N3220 §§6.7.3.2, 6.7.3.4.
  constexpr pl::TuId unit{0};
  const std::string forward = "struct Bundle;\n";
  const auto original = forward +
      "typedef unsigned short Bundle;\n"
      "struct Bundle {\n"
      "  struct { int code; } first;\n"
      "  struct { int code; } second;\n"
      "  union { int number; char bytes[4]; } const details;\n"
      "  Bundle stamp;\n"
      "};\n";
  auto edited = original;
  edited.replace(edited.find("int code"), 3, "long");
  const Probe::Value initial_layout{{4, 4, 0}, {4, 4, 0}, {4, 4, 0, 0}, {16, 4, 0, 4, 8, 12}};
  const Probe::Value edited_layout{{8, 8, 0}, {4, 4, 0}, {4, 4, 0, 0}, {24, 8, 0, 8, 12, 16}};
  pl::Session warm;
  enum_source(warm, unit, forward, target, mode);
  const auto& pending = warm.get<pl::TuFront>(unit);
  check(!pending.has_errors() && pending.declared.size() == 1 && pending.shapes.classes.empty(),
        "the outer forward declaration has an identity before layout is available");
  if (pending.declared.size() != 1) return;
  const auto tag = warm.interners().entities.fp(pending.declared.front().first);

  const auto inspect = [&](pl::Session& session, const std::string& text, ast::Builtin first_field)
      -> std::optional<std::array<ast::Fp128, 8>> {
    enum_source(session, unit, text, target, mode);
    const auto& front = session.get<pl::TuFront>(unit);
    const auto& records = front.shapes.classes;
    if (front.has_errors() || records.size() != 4) return std::nullopt;
    const auto& first = records[0];
    const auto& second = records[1];
    const auto& details = records[2];
    const auto& bundle = records[3];
    auto& in = session.interners();
    const auto first_type = in.intern_type(ast::TClass{first.entity});
    const auto second_type = in.intern_type(ast::TClass{second.entity});
    const auto details_type = in.intern_type(ast::TClass{details.entity});
    const auto outer = bundle.entity;
    if (in.entities.fp(outer) != tag || first.union_ || second.union_ || !details.union_ || bundle.union_ ||
        in.same_type(first_type, second_type) || first.fields != std::vector{ast::builtin(in, first_field)} ||
        second.fields != std::vector{ast::builtin(in, ast::Builtin::int_)} || bundle.fields.size() != 4 ||
        bundle.fields[0] != first_type || bundle.fields[1] != second_type ||
        bundle.fields[2] != in.qualified(details_type, ast::Cv::const_) ||
        in.canonical(bundle.fields[3]) != ast::builtin(in, ast::Builtin::unsigned_short)) return std::nullopt;

    const auto declared_at = [&](std::size_t offset) {
      const auto entry = std::ranges::find_if(front.declared, [&](const auto& declaration) {
        return session.byte_offset(unit, declaration.second) == offset;
      });
      return entry == front.declared.end() ? ast::EntityId::none : entry->first;
    };
    const auto nested = text.find("struct {");
    // Scalar typedefs are retained on their written uses. They do not
    // contribute standalone declarations to the pipeline.
    if (!in.types.is<ast::STypedef>(bundle.fields[3])) return std::nullopt;
    const auto alias = in.types.get<ast::STypedef>(bundle.fields[3]).alias;
    if (declared_at(text.find("Bundle")) != outer || alias == ast::EntityId::none || alias == outer ||
        declared_at(nested) != first.entity || declared_at(text.find("struct {", nested + 1)) != second.entity ||
        declared_at(text.find("union {")) != details.entity) return std::nullopt;

    const std::array identities{outer, alias, first.entity, second.entity, details.entity,
                                declared_at(text.find("first;")), declared_at(text.find("second;")),
                                declared_at(text.find("details;"))};
    if (std::ranges::contains(identities, ast::EntityId::none)) return std::nullopt;
    const auto code = declared_at(text.find("code;"));
    const auto sibling = declared_at(text.rfind("code;"));
    if (code == sibling || code == ast::EntityId::none || sibling == ast::EntityId::none ||
        declared_at(text.find("number;")) == ast::EntityId::none ||
        declared_at(text.find("bytes[")) == ast::EntityId::none ||
        declared_at(text.find("stamp;")) == ast::EntityId::none) return std::nullopt;
    std::array<ast::Fp128, 8> ids;
    for (std::size_t i = 0; i < ids.size(); ++i) ids[i] = in.entities.fp(identities[i]);
    return ids;
  };

  const auto identities = inspect(warm, original, ast::Builtin::int_);
  const auto object = warm.get<pl::Tu>({unit}).object;
  check(identities && object && warm.get<Probe>(unit) == initial_layout,
        "the tagged record owns distinct equal-layout children and preserves both uses of its name");

  pl::Session cold;
  check(identities && inspect(warm, edited, ast::Builtin::long_) == identities &&
        inspect(cold, edited, ast::Builtin::long_) == identities &&
        warm.get<Probe>(unit) == edited_layout && cold.get<Probe>(unit) == edited_layout &&
        warm.get<pl::Tu>({unit}).object && warm.get<pl::Tu>({unit}).object == cold.get<pl::Tu>({unit}).object,
        "editing a child type preserves declarations and anchors while recomputing the enclosing layout");

  const std::string collision = "struct Bundle { struct { int code; } item; union { int value; } item; };\n";
  enum_source(warm, unit, collision, target, mode);
  const auto& duplicate = warm.get<pl::TuFront>(unit);
  check(duplicate.has_errors() && duplicate.shapes.classes.empty() && duplicate.messages.size() == 1 &&
        duplicate.messages.front().offset == collision.rfind("item") &&
        duplicate.messages.front().notes.size() == 1 && duplicate.messages.front().notes.front().source &&
        duplicate.messages.front().notes.front().source->first.column == collision.find("item") + 1 &&
        !warm.get<pl::Tu>({unit}).object,
        "a duplicate field in the tagged parent cites both names and publishes no partial shapes");

  const auto rejects = [&](const std::string& text) {
    enum_source(warm, unit, text, target, mode);
    const auto& rejected = warm.get<pl::TuFront>(unit);
    check(rejected.has_errors() && rejected.messages.size() == 1 && rejected.shapes.classes.empty() &&
          !warm.get<pl::Tu>({unit}).object,
          "unsupported inline members diagnose without publishing a layout");
  };
  enum_source(warm, unit, "struct Bundle { struct { int code; }; };\n", target, mode);
  check(!warm.get<pl::TuFront>(unit).has_errors() &&
        warm.get<Probe>(unit) == Probe::Value{{4, 4, 0}, {4, 4, 0}},
        "an anonymous member still has a physical child type and enclosing field");
  enum_source(warm, unit, "struct Bundle { struct { struct { int code; } deep; } first; };\n", target, mode);
  check(warm.get<Probe>(unit) == Probe::Value{{4, 4, 0}, {4, 4, 0}, {4, 4, 0}},
        "each named child has its own layout");
  enum_source(warm, unit, "union Bundle { struct { int code; } first; };\n", target, mode);
  check(warm.get<Probe>(unit) == Probe::Value{{4, 4, 0}, {4, 4, 0}},
        "a union can contain a named tagless structure");

  // #4968–#4969. The two anonymous hops remain physical. The named
  // alternative requires an explicit projection even with a const receiver.
  const std::string nested =
      "struct Bundle { char lead; union { struct { int i, j; }; struct { long k, l; } w; }; int m; };\n"
      "int left(const struct Bundle *p) { return p->j; }\n"
      "long right(const struct Bundle *p) { return p->w.l; }\n";
  enum_source(warm, unit, nested, target, mode);
  const auto paths = [&] {
    const auto& result = warm.get<pl::TuUnit>(unit);
    const auto& shapes = warm.get<pl::UnitShapes>(unit).classes;
    const Probe::Value layout{{8, 4, 0, 4}, {16, 8, 0, 8}, {16, 8, 0, 0}, {32, 8, 0, 8, 24}};
    if (result.front_failed || result.functions.size() != 2 || warm.get<Probe>(unit) != layout ||
        shapes.size() != 4 || !shapes[2].union_ || shapes[0].entity == shapes[1].entity) return false;
    for (const auto& [use, first] : std::array{
             std::pair{nested.rfind("j;"), nested.find("j;")}, std::pair{nested.rfind("w.l"), nested.find("w;")},
             std::pair{nested.rfind("l;"), nested.find("l;")}}) {
      const auto site = warm.get<pl::DefinitionAt>({unit, pp::path_id("tags.c"), ast::u32(use)});
      if (!site || site->path != "tags.c" || site->offset != first) return false;
    }
    auto& in = warm.interners();
    const auto& tree = in.ast;
    for (unsigned n : {0u, 1u}) {
      const auto& fn = result.functions[n];
      if (!tree.is<ast::Compound>(fn.body.tree)) return false;
      const auto stmts = tree.children(tree.get<ast::Compound>(fn.body.tree).stmts);
      if (stmts.size() != 1 || !tree.is<ast::Return>(stmts.front().id)) return false;
      const auto value = tree.get<ast::Return>(stmts.front().id).value.id;
      if (!tree.is<ast::ImplicitConversion>(value)) return false;
      auto id = tree.get<ast::ImplicitConversion>(value).operand.id;
      const auto leaf = ast::builtin(in, n ? ast::Builtin::long_ : ast::Builtin::int_);
      const auto child = in.intern_type(ast::TClass{shapes[n].entity});
      const auto overlay = in.intern_type(ast::TClass{shapes[2].entity});
      const std::array<ast::QualType, 3> types{leaf, child, overlay};
      const std::array ordinals{1u, n, 1u};
      for (unsigned i = 0; i < types.size(); ++i) {
        if (!tree.is<ast::Member>(id)) return false;
        const auto member = tree.get<ast::Member>(id);
        if (member.field != ordinals[i] || member.arrow != (i == 2) ||
            member.info.type != in.qualified(types[i], ast::Cv::const_)) return false;
        id = member.object.id;
      }
    }
    return true;
  };
  check(paths(), "qualified member paths traverse the padded parent, overlapping alternatives and distinct leaves");

  const std::string definition = "struct Bundle { struct { int code; } first; };\n";
  if (mode == ast::Compatibility::clang) {
    enum_source(warm, unit, definition + definition, target, mode);
    check(!warm.get<pl::TuFront>(unit).has_errors() &&
          warm.get<Probe>(unit) == Probe::Value{{4, 4, 0}, {4, 4, 0}} && warm.get<pl::Tu>({unit}).object,
          "Clang accepts matching repeats and publishes the nested record and parent once");
  } else {
    rejects(definition + definition);
  }
  rejects(definition + "struct Bundle { struct { long code; } first; };\n");

  check(identities && inspect(warm, original, ast::Builtin::int_) == identities &&
        warm.get<Probe>(unit) == initial_layout && warm.get<pl::Tu>({unit}).object == object,
        "repair restores the original tagged record and all three child layouts");
}

void tag_type_identity(const ast::Target& target, ast::Compatibility mode, bool tagged) {
  constexpr pl::TuId unit{0};
  const std::string forward =
      "struct Reading;\n"
      "enum State : unsigned short;\n";
  const auto complete = forward +
      "struct References { const struct Reading *reading; };\n"
      "struct Reading { int value; };\n"
      "struct Other { int value; };\n"
      "enum State : unsigned short;\n"
      "enum Spare : unsigned short;\n" +
      // Anonymous enum layout is native-only (#3582). Keep the third
      // enum and same-spelled ordinary name on the WebAssembly models.
      (target.is_wasm() ? "enum Status : int; typedef int Reading;\n" : "enum { Reading = -1, Found };\n") +
      (tagged ? "struct Envelope {\n" : "typedef struct {\n") +
      "  struct { struct Reading first; struct Other second; } payload;\n" +
      (tagged ? "};\n" : "} Envelope;\n");
  pl::Session session;
  enum_source(session, unit, forward, target, mode);
  const auto& pending = session.get<pl::TuFront>(unit);
  if (pending.has_errors() || pending.declared.size() != 2 ||
      !pending.shapes.classes.empty() || pending.shapes.enums.size() != 1) {
    check(false, "the forward declarations publish distinct record and opaque enum tags before completion");
    return;
  }
  const auto reading = pending.declared[0].first;
  const auto state = pending.declared[1].first;
  check(reading != state && pending.shapes.enums.front().entity == state,
        "the opaque enum shape belongs to its declared tag");

  enum_source(session, unit, complete, target, mode);
  const auto& front = session.get<pl::TuFront>(unit);
  const auto& classes = front.shapes.classes;
  const auto& enums = front.shapes.enums;
  if (front.has_errors() || front.declared.size() < 2 || classes.size() != 5 || enums.size() != 3) {
    check(false, "publish the completed records, nested record and all three enum shapes");
    return;
  }
  check(front.declared[0].first == reading && front.declared[1].first == state &&
        classes[1].entity == reading && enums[0].entity == state &&
        session.byte_offset(unit, front.declared[0].second) == forward.find("Reading") &&
        session.byte_offset(unit, front.declared[1].second) == forward.find("State"),
        "completion and repetition preserve the original identities and source anchors");

  auto& in = session.interners();
  const auto reading_type = in.intern_type(ast::TClass{reading});
  const auto other_type = in.intern_type(ast::TClass{classes[2].entity});
  const auto payload_type = in.intern_type(ast::TClass{classes[3].entity});
  const auto state_type = in.intern_type(ast::TEnum{state});
  const auto spare_type = in.intern_type(ast::TEnum{enums[1].entity});
  const auto status_type = in.intern_type(ast::TEnum{enums[2].entity});
  const auto base = ast::builtin(in, ast::Builtin::unsigned_short);
  const auto signed_int = ast::builtin(in, ast::Builtin::int_);
  check(!in.same_type(reading_type, other_type) && classes[1].fields == classes[2].fields &&
        !in.same_type(state_type, spare_type) && enums[0].underlying == base && enums[1].underlying == base &&
        !in.same_type(status_type, state_type) && !in.same_type(status_type, spare_type) &&
        !in.same_type(status_type, signed_int) && enums[2].underlying == signed_int,
        "equal layouts and compatible integer types preserve separate nominal identities");
  const auto& references = classes[0].fields;
  check(references.size() == 1 && in.types.is<ast::TPointer>(references[0]) &&
        in.types.get<ast::TPointer>(references[0]).pointee == in.qualified(reading_type, ast::Cv::const_),
        "a qualified pointer written before completion points to the completed record");
  const auto& payload = classes[3].fields;
  check(payload.size() == 2 && in.canonical(payload[0]) == reading_type &&
        in.canonical(payload[1]) == other_type &&
        classes[3].entity != classes[4].entity && classes[4].fields == std::vector{payload_type},
        "the enclosing record refers to the republished child with both distinct field types");
}

// #3834. Adapt 7b41c9029 and a3ab06c6c to resident header changes.
// Session-local identities survive value edits. Compare fingerprints across sessions.
void anonymous_enum_typedef_shapes(const ast::Target& target, ast::Compatibility mode) {
  using c23_tentative_object_test::PublishedEnumAliasProbe;
  constexpr pl::TuId unit{0};
  const std::string initial = "typedef enum { Low, High } Reading;\ntypedef Reading View;\n";
  const std::string edited = "\ntypedef enum { Low = -1, High } Reading;\ntypedef Reading View;\n";
  constexpr auto header = "/c23-enum/reading.h";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(unit, "/c23-enum/reader.c", "#include \"reading.h\"\n", "reader.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, const std::string& text) {
    session.db().set<pp::FileContent>(pp::path_id(header), text);
  };
  struct Snapshot {
    ast::EntityId nominal;
    ast::EntityId alias;
    ast::EntityId synonym;
    ast::QualType compatible;
    std::uint32_t alias_offset;
    bool operator==(const Snapshot&) const = default;
  };
  const auto observe = [&](pl::Session& session, const std::string& text) -> std::optional<Snapshot> {
    edit(session, text);
    const auto& front = session.get<pl::TuFront>(unit);
    const auto& native = session.get<pl::Tu>({unit});
    if (front.has_errors() || front.shapes.enums.size() != 1 || front.declared.size() != 5 ||
        !native.object || !native.object->symbols.empty() || !session.get<PublishedEnumAliasProbe>(unit)) {
      check(false, "an anonymous enum and its two aliases publish one shape and a symbol-free object");
      return std::nullopt;
    }
    const auto& shape = front.shapes.enums.front();
    const auto alias_at = session.byte_offset(unit, front.declared[3].second);
    check(shape.entity == front.declared.front().first &&
          session.byte_offset(unit, front.declared.front().second) == text.find("enum") &&
          session.byte_offset(unit, front.declared[1].second) == text.find("Low") &&
          session.byte_offset(unit, front.declared[2].second) == text.find("High") &&
          alias_at == text.find("Reading;") && session.byte_offset(unit, front.declared[4].second) == text.find("View;"),
          "the enum specifier, typedef and synonym retain separate source anchors");
    return Snapshot{shape.entity, front.declared[3].first, front.declared[4].first, shape.underlying, alias_at};
  };

  pl::Session warm;
  setup(warm);
  const auto before = observe(warm, initial);
  const auto original_object = warm.get<pl::Tu>({unit}).object;
  const auto after = observe(warm, edited);
  pl::Session cold;
  setup(cold);
  const auto isolated = observe(cold, edited);
  const auto& warm_types = warm.interners();
  const auto& cold_types = cold.interners();
  check(after && isolated && warm_types.entities.fp(after->nominal) == cold_types.entities.fp(isolated->nominal) &&
        warm_types.entities.fp(after->alias) == cold_types.entities.fp(isolated->alias) &&
        warm_types.entities.fp(after->synonym) == cold_types.entities.fp(isolated->synonym) &&
        warm_types.types.fp(after->compatible) == cold_types.types.fp(isolated->compatible) &&
        after->alias_offset == isolated->alias_offset,
        "resident and fresh sessions agree on the edited enum and alias fingerprints and source location");
  check(before && after && before->nominal == after->nominal &&
        before->alias == after->alias && before->synonym == after->synonym &&
        before->compatible == ast::builtin(warm.interners(), ast::Builtin::unsigned_int) &&
        after->compatible == ast::builtin(warm.interners(), ast::Builtin::int_) && before->alias_offset != after->alias_offset,
        "value and source edits recompute the enum's compatible type without changing its aliases or nominal identity");

  edit(warm, edited + "typedef int Reading;\n");
  const auto& failed = warm.get<pl::TuFront>(unit);
  check(failed.has_errors() && failed.shapes.enums.empty() && failed.messages.size() == 1 &&
        failed.messages.front().text == "conflicting types for C typedef" && failed.messages.front().source &&
        failed.messages.front().source->file == header && failed.messages.front().source->first.line == 4 &&
        failed.messages.front().source->first.column == 13 && failed.messages.front().notes.size() == 1 &&
        failed.messages.front().notes.front().source && failed.messages.front().notes.front().source->first.line == 2 &&
        failed.messages.front().notes.front().source->file == header &&
        failed.messages.front().notes.front().source->first.column == edited.find("Reading;") - edited.find('\n') &&
        !warm.get<pl::Tu>({unit}).object, "a redeclaration as the compatible integer reports both typedef sites");
  const auto repaired = observe(warm, initial);
  check(before && repaired == before && original_object && warm.get<pl::Tu>({unit}).object == original_object,
        "repair restores the original anonymous enum aliases, source sites and native output");
}

// N3096 §§6.2.1/7, 6.7.2.2 and 6.7.2.3 (#3582). The nominal enum
// and enumerators survive edits to the compatible type in their header.
// #4513. N3096 §§6.2.3 and 6.7.2.2. Only the nominal declaration
// anchor differs between anonymous and tagged nonfixed declarations.
void nonfixed_enum_edits(const ast::Target& target, ast::Compatibility mode, bool named) {
  using Probe = c23_tentative_object_test::PublishedEnumProbe;
  constexpr pl::TuId sibling{1};
  constexpr auto header = "/c23-enum/colors.h";
  const std::string prefix = named ? "enum Palette " : "enum ";
  const auto initial = prefix + "{ color, limit = 2147483647, };\n";
  const auto changed = "\n" + prefix + "{ color = -1, limit = 4, };\n";
  const auto setup = [&](pl::Session& session) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(tu, "/c23-enum/use.c", "#include \"colors.h\"\n", "use.o", {}, config);
    session.set_source(sibling, "/c23-enum/other.c", initial, "other.o", {}, config);
  };
  const auto edit = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(header), std::move(text));
  };
  using Ids = std::array<ast::Fp128, 3>;
  const auto inspect = [&](pl::Session& session, pl::TuId id, const std::string& text,
                           ast::Builtin compatible) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(id);
    const auto& object = session.get<pl::Tu>({id});
    auto& in = session.interners();
    if (!session.get<Probe>(id) || !session.get<pl::TuSema>(id).fixed_enumerators.empty() ||
        front.shapes.enums.size() != 1 ||
        front.shapes.enums.front().underlying != ast::builtin(in, compatible) || !object.errors.empty() ||
        !object.object || !object.object->symbols.empty()) return std::nullopt;
    const std::array offsets{text.find(named ? "Palette" : "enum"), text.find("color"), text.find("limit")};
    Ids ids;
    for (std::size_t i = 0; i < ids.size(); ++i) {
      if (session.byte_offset(id, front.declared[i].second) != offsets[i]) return std::nullopt;
      ids[i] = in.entities.fp(front.declared[i].first);
    }
    return ids;
  };
  pl::Session warm, cold;
  setup(warm);
  edit(warm, initial);
  const auto original = inspect(warm, tu, initial, ast::Builtin::unsigned_int);
  const auto other = inspect(warm, sibling, initial, ast::Builtin::unsigned_int);
  check(original && other && (*original)[0] != (*other)[0] && (*original)[1] != (*other)[1] &&
        (*original)[2] != (*other)[2], "identical nonfixed enum declarations are local to their translation units");
  const auto runs = warm.db().runs<pl::TuSema>(sibling);
  const auto first_object = warm.get<pl::Tu>({tu}).object;
  edit(warm, changed);
  setup(cold);
  edit(cold, changed);
  check(original && inspect(warm, tu, changed, ast::Builtin::int_) == original &&
        inspect(cold, tu, changed, ast::Builtin::int_) == original,
        "a negative enumerator changes the compatible type and preserves the same identities as a cold build");
  edit(warm, changed + "extern int color;\n");
  const auto& bad = warm.get<pl::TuFront>(tu);
  check(bad.has_errors() && bad.shapes.enums.empty() && bad.messages.size() == 1 &&
        bad.messages.front().text == "a C enumerator and another ordinary declaration use the same name" &&
        bad.messages.front().where.ends_with("colors.h:3:12") && bad.messages.front().notes.size() == 1 &&
        bad.messages.front().notes[0].source && bad.messages.front().notes[0].source->first.line == 2 &&
        bad.messages.front().notes[0].source->first.column == prefix.size() + 3 && !warm.get<Probe>(tu) &&
        !warm.get<pl::Tu>({tu}).object, "a conflict reports both sites and withdraws the enum and native object");
  edit(warm, initial);
  check(original && inspect(warm, tu, initial, ast::Builtin::unsigned_int) == original &&
        warm.get<pl::Tu>({tu}).object == first_object, "repair restores the unsigned layout and symbol-free object");
  const auto mixed = prefix + "{ a }; typedef int Row[2]; enum { b }; "
                            "typedef struct { int field; } Key; enum { c };\n";
  edit(warm, mixed);
  const auto& declarations = warm.get<pl::TuFront>(tu);
  check(!declarations.has_errors() && declarations.shapes.enums.size() == 3 && declarations.declared.size() == 10 &&
        std::ranges::is_sorted(declarations.declared, {}, [&](const auto& declaration) {
          return warm.byte_offset(tu, declaration.second);
        }), "enum declarations interleave with array aliases and record members in source order");
  check(other && inspect(warm, sibling, initial, ast::Builtin::unsigned_int) == other &&
        warm.db().runs<pl::TuSema>(sibling) == runs, "an unrelated enum stays cached across header edits");
}

// N3096 §§6.7, 6.7.6 and 6.9.2. A change to a middle array
// declarator shifts the following scalar without changing its identity.
void resident_object_list() {
  constexpr std::string_view original = "int left = 7, cells[3] = {}, right = 9;";
  constexpr std::string_view edited = "int left = 7, cells[12] = {}, right = 11;";
  pl::Session warm;
  const auto inspect = [&](pl::Session& session, std::string_view text, unsigned count, int last) {
    source(session, std::string(text));
    const auto& sema = session.get<pl::TuSema>(tu);
    const auto& vars = sema.unit.variables;
    const auto object = session.get<pl::Tu>({tu}).object;
    check(!sema.has_errors() && vars.size() == 3 && object && object->symbols.size() == 3, text);
    if (vars.size() != 3 || !object) return object;
    auto& in = session.interners();
    const auto& target = ast::x86_64_linux;
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto bound = ast::int_value(in, target, target.size_type, count);
    check(vars[0].init == ast::int_value(in, target, integer, 7) &&
          vars[1].type == ast::array_of(in, target, integer, bound) && vars[1].init == ast::ConstId::none &&
          vars[2].type == integer && vars[2].init == ast::int_value(in, target, integer, last), text);
    constexpr std::array names{"left", "cells", "right"};
    for (std::size_t i = 0; i < names.size(); ++i)
      check(vars[i].at && session.byte_offset(tu, *vars[i].at) == text.find(names[i]), text);
    const auto array = std::ranges::find(object->symbols, std::string_view("cells"), &ycxx::obj::symbol::name_view);
    check(array != object->symbols.end() && array->object_size == 4 * count && array->section &&
          object->sections[*array->section].is_zerofill(), text);
    return object;
  };
  const auto first = inspect(warm, original, 3, 9);
  const auto& vars = warm.get<pl::TuSema>(tu).unit.variables;
  if (!first || vars.size() != 3) return;
  const auto right = vars.back().entity;
  const auto changed = inspect(warm, edited, 12, 11);
  pl::Session cold;
  const auto& after = warm.get<pl::TuSema>(tu).unit.variables;
  check(changed && changed != first && after.size() == 3 && after.back().entity == right &&
        changed == inspect(cold, edited, 12, 11), "the edited list matches fresh compilation");

  const std::string broken = "int left = 7, cells[12] = {}, ;";
  source(warm, broken);
  const auto& front = warm.get<pl::TuFront>(tu);
  check(front.has_errors() && front.messages.size() == 1 && front.messages.front().offset == broken.find(';') &&
        !warm.get<pl::Tu>({tu}).object, "a missing last name prevents emission of the partial list");
  check(inspect(warm, original, 3, 9) == first, "repair restores all three original definitions");
}

void aligned_scalar_keeps_type_and_entity() {
  pl::Session resident;
  constexpr auto declaration = "extern int input_level;\n";
  const auto int_type = ast::builtin(resident.interners(), ast::Builtin::int_);
  source(resident, declaration);
  const auto& initial = resident.get<pl::TuSema>(tu);
  if (initial.has_errors() || initial.unit.entities.size() != 1) {
    check(false, "publish the plain C extern before adding an aligned definition");
    return;
  }
  const auto entity = initial.unit.entities.front().id;
  check(initial.unit.entities.front().type == int_type && initial.unit.variables.empty(),
        "the plain C extern has its canonical type and allocates no storage");

  // N3096 6.2.8 and 6.7.5p7-8. Two placement requests preserve the source type and entity.
  for (const unsigned align : {8u, 32u, 8u}) {
    const auto text = std::format("{}int alignas({}) input_level = 71;\n{}", declaration, align, declaration);
    source(resident, text);
    const auto& result = resident.get<pl::TuSema>(tu);
    if (result.has_errors() || result.unit.entities.size() != 1 || result.unit.variables.size() != 1) {
      check(false, "publish one aligned definition with compatible unannotated extern declarations");
      continue;
    }
    const auto& object = result.unit.variables.front();
    check(result.unit.entities.front().id == entity && result.unit.entities.front().type == int_type &&
          object.entity == entity && object.type == int_type && object.align == align,
          "editing the requested placement changes only the variable alignment, preserving int and its entity");
  }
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

// N3096 §§6.5.15 and 6.7.3 (#4338). Inspect the conditional before
// its conversion to const void *, which accepts either profile's result.
void array_conditional_profiles() {
  using enum ast::Compatibility;
  constexpr auto header = "/c23-choice/pick.h";
  constexpr auto body =
      "int pick(int left) {\n#include \"pick.h\"\n"
      "  return left ? p != &a : p != &b;\n}\n"
      "int main(void) { return pick(0) || pick(1); }\n";
  constexpr std::string_view selection = "  const void *p = left ? &a : &b;\n";
  const auto edit = [&](pl::Session& session, bool mixed) {
    session.db().set<pp::FileContent>(pp::path_id(header),
        std::format("{}int a[2] = {{}}; const int b[2] = {{}};\n{}", mixed ? "" : "const ", selection));
  };
  const auto setup = [&](pl::Session& session, ast::Compatibility mode, bool cpp = false) {
    pp::Config config;
    config.standard = cpp ? ycxx::lex::SourceStandard::cxx26 : ycxx::lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    config.compatibility = mode;
    session.set_source(tu, cpp ? "/c23-choice/pick.cpp" : "/c23-choice/pick.c", body, "pick.o", {}, config);
  };
  const auto inspect = [&](pl::Session& session, bool warn) -> std::optional<ycxx::obj::object> {
    const auto& front = session.get<pl::TuFront>(tu);
    if (front.has_errors() || front.messages.size() != (warn ? 1u : 0u)) return std::nullopt;
    if (warn) {
      const auto& msg = front.messages.front();
      if (msg.warning != ycxx::lex::Warning::pointer_type_mismatch ||
          !msg.where.ends_with(std::format("pick.h:2:{}", selection.find('?') + 1))) return std::nullopt;
    }
    const auto& unit = session.get<pl::TuUnit>(tu);
    if (unit.front_failed || unit.functions.size() != 2) return std::nullopt;
    auto& in = session.interners();
    const auto slots = in.seqs.elements(unit.functions.front().body.locals);
    if (slots.size() != 4 || !in.ast.is<ast::LocalVar>(slots[3].decl)) return std::nullopt;
    auto id = in.ast.get<ast::LocalVar>(slots[3].decl).init.id;
    if (in.ast.is<ast::ImplicitConversion>(id)) id = in.ast.get<ast::ImplicitConversion>(id).operand.id;
    const auto expected = ast::pointer_to(in, warn ? ast::builtin(in, ast::Builtin::void_) : slots[2].type);
    if (!in.ast.is<ast::Conditional>(id) || in.ast.get<ast::Conditional>(id).info.type != expected)
      return std::nullopt;
    return session.get<pl::Tu>({tu}).object;
  };
  pl::Session warm, cold, cpp;
  setup(warm, spec);
  edit(warm, true);
  const auto common = inspect(warm, false);
  setup(warm, clang);
  const auto erased = inspect(warm, true);
  setup(cold, clang);
  edit(cold, true);
  check(erased && erased == inspect(cold, true) && pl::link_executable(std::array{*erased}, "pick").has_value(),
        "a Clang-only warning on the header question mark permits linking both branch checks");
  setup(warm, gcc);
  check(common && inspect(warm, false) == common, "GCC restores the qualified row pointer without a warning");
  setup(warm, clang);
  check(erased && inspect(warm, true) == erased, "switching back restores the Clang warning and void pointer");
  edit(warm, false);
  check(inspect(warm, false).has_value(), "equal row qualifiers clear the warning without a profile edit");
  edit(warm, true);
  check(erased && inspect(warm, true) == erased, "the header repair restores one warning and the original object");
  setup(cpp, clang, true);
  edit(cpp, true);
  check(cpp.get<pl::TuFront>(tu).messages.empty() && cpp.get<pl::Tu>({tu}).object.has_value(),
        "the same C++ conditional stays warning-free in Clang compatibility mode");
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
  initializer_conversions();
  initialized_object_layout();
  const_linkage();
  resident_initializers();
  visible_global_reads();
  nested_global_reads();
  aliased_object();
  ordinary_namespace_conflicts();
  incompatible_object_types();
  tentative_object_layout();
  pointer_header_objects();
  internal_header_objects();
  resident_object_types();
  static_local_storage();
  static_case_entry();
  resident_static_locals(false);
  resident_static_locals(true);
  for_typedef_scope();
  cpp_static_local_controls();
  named_int_bit_field_constraints();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    bit_field_profile_edits(*target);
  for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang})
    internal_inline_edits(mode);
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      string_array_edits(*target, mode, StringStorage::writable);
      string_array_edits(*target, mode, StringStorage::internal_const);
      string_array_edits(*target, mode, StringStorage::external_const);
      first_block_extern(*target, mode);
      initializer_scope(*target, mode, false);
      initializer_scope(*target, mode, true);
      tagless_union_layout(*target, mode);
      union_structure_members(*target, mode);
      tagged_union_structure_members(*target, mode);
      structure_union_members(*target, mode);
      named_union_layout(*target, mode);
      named_int_bit_fields(*target, mode);
      unnamed_int_bit_fields(*target, mode);
      record_alignment_edits(*target, mode);
      flexible_record_edits(*target, mode);
      record_pointer_alias_edits(*target, mode);
      prototype_restrict_edits(*target, mode);
      pointer_alias_lists(*target, mode);
      record_link_lists(*target, mode);
      named_struct_pointer_chains(*target, mode);
      bare_record_alias_rebinding(*target, mode);
      record_typedef_pointer_members(*target, mode);
      function_member_edits(*target, mode);
      grouped_callback_edits(*target, mode);
      record_extent_edits(*target, mode, false);
      record_extent_edits(*target, mode, true);
      record_extent_edits(*target, mode, false, 3);
      inline_record_members(*target, mode);
      tagged_inline_record_members(*target, mode);
      anonymous_record_members(*target, mode);
      nested_record_offsets(*target, mode);
      indexed_record_offsets(*target, mode);
      automatic_record_literals(*target, mode);
      positional_record_literals(*target, mode);
      automatic_record_designators(*target, mode);
      static_row_designators(*target, mode);
      indexed_record_initializers(*target, mode);
      elided_record_initializers(*target, mode);
      nested_auto_fields(*target, mode);
      nested_elision(*target, mode);
      record_literal_typedefs(*target, mode);
      mixed_integer_record_literals(*target, mode);
      record_literal_copies(*target, mode);
      returned_record_literals(*target, mode);
      stored_record_literal_addresses(*target, mode);
      record_literal_initializers(*target, mode);
      record_array_extents(*target, mode);
      by_value_record_typedef_members(*target, mode);
      record_pointer_forwarding(*target, mode);
      direct_tag_parameter_edits(*target, mode);
      edit_record_parameter_header(*target, mode);
      tagless_prototype_pointer_header(*target, mode);
      alias_result_edits(*target, mode);
      gnu_prototype_header_edits(*target, mode);
      declaration_only_stream_pointers(*target, mode);
      declaration_only_pointer_arrays(*target, mode);
      omitted_tentative_array(*target, mode);
      fixed_tentative_arrays(*target, mode);
      empty_integer_array_initializer(*target, mode);
      for (const bool internal : {false, true}) {
        inferred_array_initializer(*target, mode, ast::Builtin::int_, internal);
        inferred_array_initializer(*target, mode, ast::Builtin::unsigned_int, internal);
      }
      static_short_array_tentatives(*target, mode);
      static_table_initializers(*target, mode, ast::Builtin::unsigned_short);
      static_table_initializers(*target, mode, ast::Builtin::unsigned_char);
      static_block_uint_arrays(*target, mode);
      inline_record_object_edits(*target, mode);
      extern_record_edits(*target, mode);
      static_record_edits(*target, mode);
      static_bit_field_edits(*target, mode);
      bit_field_list_edits(*target, mode);
      bool_bit_field_edits(*target, mode);
      for (bool nested : {false, true}) record_value_edits(*target, mode, nested);
      published_record_reads(*target, mode);
      record_pointer_allocation(*target, mode);
      double_member_elements(*target, mode);
      static_array_field_edits(*target, mode);
      static_row_member_edits(*target, mode);
      static_pointer_initializers(*target, mode);
      parameter_bound_edits(*target, mode);
      nested_pointer_edits(*target, mode);
      character_cast_edits(*target, mode);
      matrix_edits(*target, mode);
      string_element_edits(*target, mode);
      if_completion_edits(*target, mode);
      array_alias_list_edits(*target, mode);
      nested_file_addresses(*target, mode);
      for (const bool block : {false, true}) {
        grouped_object_edits(*target, mode, block);
        file_address_initializers(*target, mode, false, block);
        file_address_initializers(*target, mode, true, block);
        string_address_initializers(*target, mode, block);
        static_pointer_tables(*target, mode, block);
      }
    }
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    record_typedef_edits(*target);
    named_record_edits(*target);
    pointer_member_edits(*target);
    member_typedef_edits(*target);
    record_layout_depth_limit(*target);
    nested_record_edits(*target);
    forward_struct_tags(*target);
    pointer_array_member_edits(*target);
    opaque_record_typedef(*target);
    named_record_typedefs(*target);
    named_pointer_alias_edits(*target);
    pointer_alias_members(*target);
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang})
      nested_tag_mismatch(*target, mode);
  }
  auto synthetic = ast::x86_64_linux;
  synthetic.pointer_size = 4;
  synthetic.pointer_align = 2;
  pointer_member_edits(synthetic);
  resident_object_list();
  array_conditional_profiles();
  aligned_scalar_keeps_type_and_entity();
  source_order_of_definitions();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      fixed_enum_definition_edits(*target, mode);
      nonfixed_enum_edits(*target, mode, false);
      nonfixed_enum_edits(*target, mode, true);
      anonymous_enum_typedef_shapes(*target, mode);
    }
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin,
                            &ast::wasm32_unknown, &ast::wasm64_unknown, &ast::wasm32_wasip1, &ast::wasm64_wasip1})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      fixed_enum_shapes(*target, mode);
      tag_type_identity(*target, mode, false);
      if (!target->is_wasm()) tag_type_identity(*target, mode, true);
    }
  mixed_declaration_order();
  return ycxx::unit::result("pipeline.c23_tentative_object");
}
