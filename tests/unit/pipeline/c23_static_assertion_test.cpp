import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir.lower;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace ast = ycxx::ast;

namespace c23_static_assertion_test {

// N3096 §§6.2.1p7, 6.5.3.4, 6.6, 6.7p3, 6.7.6.2 and 6.7.8 (#3889).
// Read the alias through the same declaration and layout queries as a consumer.
struct FixedArrayTypedefProbe {
  struct Array {
    ast::Fp128 type;
    ast::Builtin element;
    ast::Bits128 count;
    std::uint64_t size;
    std::uint64_t alignment;
    bool operator==(const Array&) const = default;
  };
  struct Alias {
    Array array;
    std::string name;
    ast::Loc at;
    bool operator==(const Alias&) const = default;
  };
  using Key = pl::TuId;
  using Value = std::vector<Alias>;

  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors()) co_return Value{};
    const auto& shapes = co_await cx.fetch<pl::UnitShapes>(tu);
    const auto& index = co_await cx.fetch<pl::UnitShapeIndex>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    const auto& target = *source.config.target;
    auto& world = *pl::universe().world_for(target);
    auto& in = world.ins;
    pl::QueryLayout layout(cx, shapes, index, target, source.config.compatibility);
    Value aliases;
    for (const auto& [entity, at] : front.declared) {
      const auto* alias = world.entities.find(entity);
      if (!alias || alias->kind != ycxx::sema::EntityKind::type_alias) continue;
      const auto canonical = in.canonical(alias->type);
      if (!in.types.is<ast::TArray>(canonical)) continue;
      const auto& array = in.types.get<ast::TArray>(canonical);
      const auto element = ast::builtin_of(in, array.elem);
      if (!element || array.bound == ast::ConstId::none || !in.values.is<ast::VInt>(array.bound) ||
          alias->lang != ast::LangLinkage::c || alias->linkage != ast::Linkage::none)
        co_return Value{};
      const auto& bound = in.values.get<ast::VInt>(array.bound);
      const auto extent = layout.type(canonical);
      if (bound.type != ast::builtin(in, target.size_type) || extent.kind != ycxx::ir::TypeKind::array)
        co_return Value{};
      aliases.push_back({{in.types.fp(canonical), *element, bound.bits, extent.size, extent.align},
                         std::string(in.names.spelling(alias->name)), at});
    }
    co_return aliases;
  }
};

}  // namespace c23_static_assertion_test

namespace {

using c23_static_assertion_test::FixedArrayTypedefProbe;

constexpr pl::TuId program{0}, assertion_only{1};
constexpr auto header_path = "/c23-assert/limits.h";
constexpr auto initial = "#define CODE 41\nstatic_assert(CODE > 0, \"require a positive code\");\n";
constexpr auto invalid = "#define CODE 0\nstatic_assert(CODE > 0, \"require a positive code\");\n";
constexpr auto invalid_arithmetic = "#define TRAP (7 / 0)\nstatic_assert(1 && TRAP);\n#define CODE 41\n";
constexpr auto restored = "\n#define CODE 41\nstatic_assert(CODE > 0, \"require a positive code\");\n";

void sources(pl::Session& session) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(program, "/c23-assert/main.c", "#include \"limits.h\"\nint main(void) { return CODE; }\n",
                     "main.o", {}, config);
  session.set_source(assertion_only, "/c23-assert/empty.c", "#include \"limits.h\"\n", "empty.o", {}, config);
}

void header(pl::Session& session, std::string text) {
  session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(text));
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& result = session.get<pl::Tu>({program});
  if (!result.object || !result.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*result.object, 1), "c23-assertion");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

// #3597. N3096 §§6.2.1, 6.6, 6.7.2.2 and 6.7.11. Adapt f62063e7d
// to distinguish each occurrence even when the closed value is shared.
void enumerator_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId route{0};
  constexpr auto root_path = "/c23-assert/routing.c";
  constexpr auto enum_path = "/c23-assert/routing.h";
  constexpr auto original = "enum { limit = 11U, backup = 11U };\n";
  constexpr auto changed = "enum { limit = 12U, backup = 11U };\n";
  constexpr auto use_limit =
      "#include \"routing.h\"\n#define QUOTA limit\n"
      "static_assert(QUOTA - 12 < 0, \"routing limit changed\");\n"
      "static_assert(backup == 11);\nint main(void) { return 42; }\n";
  constexpr auto use_backup =
      "#include \"routing.h\"\n#define QUOTA backup\n"
      "static_assert(QUOTA - 12 < 0, \"routing limit changed\");\n"
      "static_assert(backup == 11);\nint main(void) { return 42; }\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto set_root = [&](pl::Session& session, const char* text) {
    session.set_source(route, root_path, text, "routing.o", {}, config);
  };
  const auto set_header = [&](pl::Session& session, const char* text) {
    session.db().set<pp::FileContent>(pp::path_id(enum_path), std::string(text));
  };

  const auto object = [&](pl::Session& session) { return session.get<pl::Tu>({route}).object; };
  const auto refers = [&](pl::Session& session, std::string_view text, std::string_view name) {
    const auto use = text.find("QUOTA -");
    const auto site = session.get<pl::DefinitionAt>({route, pp::path_id(root_path), static_cast<ast::u32>(use)});
    return site && site->path == enum_path && site->offset == std::string_view(original).find(name);
  };
  pl::Session warm;
  set_root(warm, use_limit);
  set_header(warm, original);
  const auto first = object(warm);
  const bool native = &target == &ast::x86_64_linux;
  const auto executable = native ? image(warm) : std::nullopt;
  const auto trace = [&](pl::Session& session) { return pl::TuFront::show(session.get<pl::TuFront>(route)); };
  const auto initial_trace = trace(warm);
  const auto first_use = initial_trace.find("C enumerator limit at /c23-assert/routing.c:3:15 "
      "(spelled at /c23-assert/routing.c:2:15) declared at /c23-assert/routing.h:1:8");
  const auto second_assertion = initial_trace.find("C StaticAssert at /c23-assert/routing.c:4:1");
  const auto second_use = initial_trace.find("C enumerator backup at /c23-assert/routing.c:4:15 "
      "declared at /c23-assert/routing.h:1:21");
  check(first && (!native || executable) && first_use < second_assertion && second_assertion < second_use &&
        second_use != std::string::npos && refers(warm, use_limit, "limit"),
        "the assertion trace and macro navigation identify the earlier enumerator");

  for (const bool fail : {true, false}) {
    pl::Session cold;
    set_root(cold, use_limit);
    for (auto* session : {&warm, &cold}) {
      set_header(*session, fail ? changed : original);
      const auto& front = session->get<pl::TuFront>(route);
      if (fail) {
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().where.ends_with("routing.c:3:15") &&
              front.messages.front().text == "static assertion failed: routing limit changed" &&
              pl::TuFront::show(front).empty() && !object(*session),
              "changing 11U to 12U invalidates the signed condition at the macro use and blocks emission");
      } else {
        check(first && object(*session) == first && trace(*session) == initial_trace &&
              refers(*session, use_limit, "limit") && (!native || image(*session) == executable),
              "repair restores the cold object, navigation, assertion trace and native image");
      }
    }
  }

  set_root(warm, use_backup);
  pl::Session cold;
  set_root(cold, use_backup);
  set_header(cold, original);
  const auto rebound = trace(warm);
  check(first && object(warm) == first && object(cold) == first && rebound == trace(cold) &&
        rebound.contains("C enumerator backup at /c23-assert/routing.c:3:15 "
                         "(spelled at /c23-assert/routing.c:2:15) declared at /c23-assert/routing.h:1:21") &&
        !rebound.contains("C enumerator limit at") && refers(warm, use_backup, "backup") &&
        refers(cold, use_backup, "backup") && (!native || (image(warm) == executable && image(cold) == executable)),
        "same-value rebinding moves only the declaration reference and keeps native output stable");
  set_header(warm, changed);
  check(first && object(warm) == first && refers(warm, use_backup, "backup"),
        "the predicate remains true after a change to the previously referenced enumerator");

  pl::Session declarations;
  set_root(declarations, "#include \"routing.h\"\nstatic_assert(limit == backup);\n");
  set_header(declarations, original);
  const auto empty = object(declarations);
  check(empty && empty->symbols.empty(), "enumerators and static assertions introduce no object symbols");
}

// #3658 and #3825. N3096 §§6.3.1.3, 6.5.4, 6.6 and 6.7.2.2.
void enum_cast_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto root = "/c23-assert/cast.c";
  constexpr auto source = "#include \"limits.h\"\nstatic_assert(count == 1);\n";
  const auto type_and_enum = [](std::string_view spelling) {
    return std::format("typedef {} Width;\nenum {{ count = (Width)257 }};\n", spelling);
  };
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto setup = [&](pl::Session& session) {
    session.set_source(assertion_only, root, source, "cast.o", {}, config);
  };

  pl::Session warm;
  setup(warm);
  header(warm, type_and_enum("unsigned char"));
  const auto first = warm.get<pl::Tu>({assertion_only}).object;
  const auto trace = pl::TuFront::show(warm.get<pl::TuFront>(assertion_only));
  check(first && first->symbols.empty() && trace.contains("declared at /c23-assert/limits.h:2:8"),
        "trace the cast-valued enum and emit a declaration-only native object");

  const auto widened = type_and_enum("unsigned short");
  header(warm, widened);
  pl::Session cold;
  setup(cold);
  header(cold, widened);
  const auto& changed = warm.get<pl::TuFront>(assertion_only);
  const auto& isolated = cold.get<pl::TuFront>(assertion_only);
  check(changed.has_errors() && changed.messages.size() == 1 && isolated.messages.size() == 1 &&
        changed.messages.front().where.ends_with("cast.c:2:15") &&
        changed.messages.front().text == "static assertion failed" &&
        changed.messages.front().text == isolated.messages.front().text &&
        changed.messages.front().where == isolated.messages.front().where &&
        !warm.get<pl::Tu>({assertion_only}).object && !cold.get<pl::Tu>({assertion_only}).object,
        "widening the alias changes the folded value in both cold and resident compilations");

  const auto repaired = "\n" + type_and_enum("unsigned char");
  header(warm, repaired);
  pl::Session fresh;
  setup(fresh);
  header(fresh, repaired);
  check(first && warm.get<pl::Tu>({assertion_only}).object == first && fresh.get<pl::Tu>({assertion_only}).object == first &&
        pl::TuFront::show(warm.get<pl::TuFront>(assertion_only)).contains("declared at /c23-assert/limits.h:3:8"),
        "restoring the narrow alias restores the object and reports the moved const declaration");

  const auto setup_enum = [&](pl::Session& session) {
    session.set_source(program, "/c23-assert/colors.c", "#include \"limits.h\"\n", "colors.o", {}, config);
  };
  constexpr auto positive = "enum { color = +1L + 0, limit = (color < 0 ? 4 : 8) };\n";
  constexpr auto negative = "enum { color = -1L + 0, limit = (color < 0 ? 4 : 8) };\n";
  using Ids = std::array<ast::Fp128, 3>;
  const auto inspect = [&](pl::Session& session, ast::Builtin compatible) -> std::optional<Ids> {
    const auto& front = session.get<pl::TuFront>(program);
    const auto& object = session.get<pl::Tu>({program}).object;
    auto& in = session.interners();
    if (front.has_errors() || front.shapes.enums.size() != 1 || front.declared.size() != 3 ||
        front.shapes.enums.front().underlying != ast::builtin(in, compatible) || !object || !object->symbols.empty())
      return std::nullopt;
    Ids ids;
    for (unsigned i = 0; i < ids.size(); ++i) ids[i] = in.entities.fp(front.declared[i].first);
    return ids;
  };
  pl::Session resident, isolated_enum;
  setup_enum(resident);
  setup_enum(isolated_enum);
  header(resident, positive);
  const auto ids = inspect(resident, ast::Builtin::unsigned_int);
  header(resident, negative);
  header(isolated_enum, negative);
  check(ids && inspect(resident, ast::Builtin::int_) == ids && inspect(isolated_enum, ast::Builtin::int_) == ids,
        "a one-token edit changes enum ABI signedness but retains nominal and member identities");
  const std::string bad_shift = "enum { color = -1, limit = 1U << 4294967296ULL, };\n";
  header(resident, bad_shift);
  const auto& invalid = resident.get<pl::TuFront>(program);
  check(invalid.has_errors() && invalid.shapes.enums.empty() && invalid.messages.size() == 1 &&
        invalid.messages.front().text.contains("4294967296") &&
        invalid.messages.front().where.ends_with("limits.h:1:28") && !resident.get<pl::Tu>({program}).object,
        "a wide shift count fails without truncation and withdraws the previous enum and object");
  header(resident, positive);
  check(ids && inspect(resident, ast::Builtin::unsigned_int) == ids,
        "restoring the nonnegative initializer recovers the unsigned compatible type");
}

void assertion_trace_limits() {
  constexpr auto path = "/c23-assert/limits.c";
  const std::string name(1024, 'e');
  auto source = "enum { " + name + " = 1, tail_check = 1 };\n#define CHECK " + name + "\n";
  for (unsigned i = 0; i < 80; ++i) source += "static_assert(CHECK);\n";
  source += "static_assert(tail_check);\n";

  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.compatibility = ast::Compatibility::spec;
  config.target = &ast::x86_64_linux;
  pl::Session session;
  session.set_source(program, path, source, "limits.o", {}, config);
  const auto& front = session.get<pl::TuFront>(program);
  const auto rendered = pl::TuFront::show(front);
  check(!front.has_errors() && rendered.size() <= 65536 && rendered.contains("C assertion trace truncated") &&
        !rendered.contains("C enumerator tail_check at"),
        "repeated assertion expansions cap the displayed trace at 64 KiB and omit the final reference");
  const auto last = session.get<pl::DefinitionAt>(
      {program, pp::path_id(path), static_cast<ast::u32>(source.rfind("tail_check"))});
  check(last && last->path == path && last->offset == source.find("tail_check"),
        "the final assertion still navigates to its distinct equal-valued enumerator after trace truncation");
}

// N3096 §6.5.7 vs C++ [expr.shift]. Reuse the very same input path
// and tokens in one session, changing only the effective language.
void shift_language_controls() {
  using enum ycxx::lex::SourceStandard;
  pl::Session session;
  const auto analyze = [&](ycxx::lex::SourceStandard language, std::string source) -> const pl::FrontResult& {
    pp::Config config;
    config.standard = language;
    config.target = &ycxx::ast::x86_64_linux;
    config.compatibility = ycxx::ast::Compatibility::spec;
    session.set_source(program, "/c23-assert/shift.h", std::move(source), "shift.o", {}, config);
    return session.get<pl::TuFront>(program);
  };
  for (const auto text : {"static_assert((-3 << 1) == -6);", "static_assert((2 << 30) < 0);"}) {
    check(!analyze(cxx26, text).has_errors(), "C++26 signed left shift has modular semantics");
    const auto& c = analyze(c23, text);
    check(c.has_errors() && c.messages.size() == 1 && c.messages.front().where.ends_with("shift.h:1:16") &&
          c.messages.front().text.contains("not an integer constant expression"), text);
    check(!analyze(cxx26, text).has_errors(), "switching back clears the C-only shift failure");
  }
  for (const auto language : {c23, cxx26}) {
    check(analyze(language, "static_assert(1U << 4294967296ULL);").has_errors(),
          "neither language truncates the wide shift count to zero");
    check(!analyze(language, "static_assert(1U << 31ULL);").has_errors(),
          "both languages recover on an in-range wide count");
  }
}

// N3096 §§6.5.1.1, 6.6. Both the assertion evaluator and native
// lowering see the selected child. Only the type of the controller matters.
void generic_header_edits() {
  pl::Session warm;
  sources(warm);
  constexpr auto valid = "static_assert(_Generic(1 / 0, int: 41, default: 9 / 0) == 41);\n"
                         "#define CODE _Generic(1u, unsigned: 41, default: 9 / 0)\n";
  header(warm, valid);
  const auto selected = image(warm);
  check(selected.has_value(), "the controller and skipped arm perform no division");
  header(warm, "static_assert(41 == 41);\n#define CODE 41\n");
  check(selected && image(warm) == selected, "native output agrees with the selected result alone");

  const auto reject = [&](std::string text, std::string_view token, std::string_view diagnostic) {
    const auto column = text.find(token) + 1;
    header(warm, std::move(text));
    const auto& front = warm.get<pl::TuFront>(program);
    check(front.has_errors() && front.messages.size() == 1 &&
          front.messages.front().where.ends_with(std::format("limits.h:1:{}", column)) &&
          front.messages.front().text.contains(diagnostic) && !image(warm),
          "a failed generic selection points into the edited association and blocks native output");
  };
  reject("static_assert(_Generic(1u / 0, int: 41, default: 9 / 0) == 41);\n#define CODE 41\n",
         "9 / 0", "division by zero");
  reject("static_assert(_Generic(1, int: 41, default: missing) == 41);\n#define CODE 41\n",
         "missing", "integer constant expression");
  header(warm, valid);
  pl::Session cold;
  sources(cold);
  header(cold, valid);
  const auto repaired = image(warm);
  check(selected && repaired == selected && repaired == image(cold),
        "header restoration replaces both evaluation and skipped-arm diagnostics");
}

void escaped_assertion_trace() {
  pl::Session session;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(program, "/c23-assert/\033[31m.c", "#define SAFE 1\nstatic_assert(SAFE);\n",
                     "escaped.o", {}, config);
  const auto& front = session.get<pl::TuFront>(program);
  const auto& trace = pl::TuFront::show(front);
  check(!front.has_errors() && !trace.contains('\033') &&
        trace.contains("C StaticAssert at /c23-assert/\\u{1b}[31m.c:2:1") &&
        trace.contains("condition at /c23-assert/\\u{1b}[31m.c:2:15 (spelled at /c23-assert/\\u{1b}[31m.c:1:14)"),
        "escape the control byte in the assertion, expansion and macro spelling paths");
}

// Change only compatibility, retaining the source, path, target and language.
void shift_compatibility_controls() {
  using enum ycxx::ast::Compatibility;
  const auto probe = [](pl::Session& session, ycxx::ast::Compatibility mode) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &ycxx::ast::x86_64_linux;
    config.compatibility = mode;
    session.set_source(program, "/c23-assert/sign.c",
        "static_assert(2 << 30);\nstatic_assert((3 << 30) == -1073741824);\n"
        "static_assert(1LL << 63);\nint main(void) { return 0; }\n", "sign.o", {}, config);
    const auto& front = session.get<pl::TuFront>(program);
    const auto& trace = pl::TuFront::show(front);
    auto native = image(session);
    if (mode == clang) {
      check(!front.has_errors() && native && trace.contains("C StaticAssert at /c23-assert/sign.c:3:1"),
            "Clang mode accepts all three sign-bit assertions");
    } else {
      check(front.has_errors() && front.messages.size() == 1 && !native && trace.empty() &&
            front.messages.front().where.ends_with("sign.c:1:15") &&
            front.messages.front().text.ends_with(": signed integer overflow"),
            "spec and GCC modes reject the first shift without stale trace or output");
    }
    return std::pair{trace, std::move(native)};
  };
  pl::Session warm;
  const auto initial_result = probe(warm, clang);
  for (const auto mode : {spec, clang, gcc, clang}) {
    pl::Session cold;
    const auto result = probe(warm, mode);
    check(result == probe(cold, mode), "a compatibility-only edit matches a cold compilation");
    if (mode == clang) check(result == initial_result, "restoring Clang mode restores the trace and executable");
  }
}

void fixed_array_typedef_edits(const ast::Target& target, ast::Compatibility mode) {
  constexpr pl::TuId tu{0};
  constexpr auto root = "/c23-fixed-array-typedef/packet.c";
  constexpr auto include = "/c23-fixed-array-typedef/width.h";
  constexpr std::string_view text =
      "#include \"width.h\"\n"
      "typedef unsigned char PacketCheck[sizeof(PacketWidth) == 2 ? LIMIT : -1];\n"
      "typedef unsigned char Reference[LIMIT + 0UL];\n"
      "typedef unsigned char PacketCheck[LIMIT + 0L];\n"
      "typedef PacketWidth Words[2];\n";
  constexpr auto original_header = "typedef unsigned short PacketWidth;\n#define LIMIT 2\n";
  constexpr auto changed = "typedef unsigned short PacketWidth;\n#define LIMIT 3\n";
  constexpr auto invalid_header = "typedef unsigned int PacketWidth;\n#define LIMIT 3\n";
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  const auto set_source = [&](pl::Session& session, std::string_view contents) {
    session.set_source(tu, root, std::string(contents), "packet.o", {}, config);
  };
  const auto set_header = [&](pl::Session& session, std::string contents) {
    session.db().set<pp::FileContent>(pp::path_id(include), std::move(contents));
  };
  struct Snapshot {
    FixedArrayTypedefProbe::Array bytes;
    FixedArrayTypedefProbe::Array words;
    bool operator==(const Snapshot&) const = default;
  };
  const auto observe = [&](pl::Session& session, std::uint64_t count) -> std::optional<Snapshot> {
    const auto& aliases = session.get<FixedArrayTypedefProbe>(tu);
    const auto& object = session.get<pl::Tu>({tu});
    if (aliases.size() != 3 || !object.errors.empty() || !object.object) return std::nullopt;
    constexpr std::array<std::string_view, 3> names{"PacketCheck", "Reference", "Words"};
    for (std::size_t i = 0; i < names.size(); ++i) {
      if (aliases[i].name != names[i] || session.byte_offset(tu, aliases[i].at) != text.find(names[i]))
        return std::nullopt;
    }
    const auto& bytes = aliases[0].array;
    const auto& words = aliases[2].array;
    const auto& short_layout = target[ast::Builtin::unsigned_short];
    if (bytes != aliases[1].array || bytes.type == words.type ||
        bytes.element != ast::Builtin::unsigned_char || bytes.count != ast::Bits128{count, 0} ||
        bytes.size != count || bytes.alignment != 1 || words.element != ast::Builtin::unsigned_short ||
        words.count != ast::Bits128{2, 0} || words.size != 2u * short_layout.size ||
        words.alignment != short_layout.align || !object.object->symbols.empty() ||
        !std::ranges::all_of(object.object->sections, [](const auto& section) { return section.size() == 0; }))
      return std::nullopt;
    return Snapshot{bytes, words};
  };

  pl::Session warm;
  set_source(warm, text);
  set_header(warm, original_header);
  const auto before = observe(warm, 2);
  const auto original_object = warm.get<pl::Tu>({tu}).object;
  check(before.has_value(), "fixed C array typedefs use normalized array types and emit no data or symbols");

  set_header(warm, changed);
  const auto edited = observe(warm, 3);
  pl::Session cold;
  set_source(cold, text);
  set_header(cold, changed);
  check(before && edited && edited == observe(cold, 3) && edited->bytes.type != before->bytes.type &&
        edited->words == before->words && warm.get<pl::Tu>({tu}).object == original_object,
        "an extent edit changes only the affected array type and agrees with cold compilation");

  const auto rejects = [&](pl::Session& session, std::string_view cause, unsigned line, std::size_t column) {
    const auto& front = session.get<pl::TuFront>(tu);
    if (!front.has_errors() || front.messages.size() != 1 || session.get<pl::Tu>({tu}).object)
      return false;
    const auto& problem = front.messages.front();
    return problem.text == cause && problem.where == std::format("{}:{}:{}", root, line, column);
  };
  set_header(warm, invalid_header);
  pl::Session invalid_cold;
  set_source(invalid_cold, text);
  set_header(invalid_cold, invalid_header);
  const auto expression_column = text.substr(text.find("typedef unsigned char")).find("sizeof") + 1;
  constexpr auto positive_bound = "C array typedef bound must be positive";
  check(rejects(warm, positive_bound, 2, expression_column) &&
        rejects(invalid_cold, positive_bound, 2, expression_column),
        "a typedef-width edit selects the negative conditional arm in both cold and resident compilation");

  constexpr std::string_view conflict = "typedef unsigned char PacketCheck[4];\n";
  set_header(warm, original_header);
  set_source(warm, std::string(text) + std::string(conflict));
  const auto& conflicting = warm.get<pl::TuFront>(tu);
  const auto name_column = conflict.find("PacketCheck") + 1;
  check(rejects(warm, "conflicting types for C typedef", 6, name_column) &&
        conflicting.messages.front().notes.size() == 1 && conflicting.messages.front().notes.front().source &&
        conflicting.messages.front().notes.front().source->file == root &&
        conflicting.messages.front().notes.front().source->first.line == 2 &&
        conflicting.messages.front().notes.front().source->first.column == name_column,
        "different fixed extents conflict at the later alias with a note on its first declaration");

  constexpr std::string_view declarator = "typedef unsigned short Invalid[";
  const auto bound_column = declarator.size() + 1;
  const auto reject_bound = [&](std::string_view bound, std::string_view cause) {
    set_source(warm, std::format("{}{}];\n", declarator, bound));
    return rejects(warm, cause, 1, bound_column);
  };
  check(reject_bound("0", positive_bound), "a zero C array typedef bound fails the constraint at the bound");
  check(reject_bound("1.5", "C array typedef bound needs a supported integer constant expression"),
        "a floating C array typedef bound fails before array normalization");
  check(reject_bound("0 ? 2UL : -1", "C array typedef bound exceeds the target object-size limit"),
        "a conditional converted to unsigned is checked at its full width before normalizing the extent");
  set_source(warm, std::format("{}sizeof(Future)];\ntypedef unsigned int Future;\n", declarator));
  check(rejects(warm, "use of an undeclared name in a C array typedef bound", 1,
                bound_column + std::string_view("sizeof(").size()),
        "a later typedef is invisible while resolving the earlier bound operand");

  set_source(warm, text);
  const auto repaired = observe(warm, 2);
  check(before && repaired == before && warm.get<pl::Tu>({tu}).object == original_object,
        "repair restores the earlier alias publication and declaration-only object");
}

void fixed_array_typedef_byte_limits(const ast::Target& target) {
  constexpr pl::TuId tu{0};
  constexpr auto root = "/c23-fixed-array-typedef/extent.c";
  constexpr std::string_view declaration = "typedef {} Limit[{}];\n";
  constexpr std::uint64_t clang_boundary = std::uint64_t{1} << 61;
  constexpr std::uint64_t spec_boundary = std::uint64_t{1} << 63;
  struct Extent {
    std::string_view element;
    std::string_view bound;
    ast::Builtin builtin;
    std::uint64_t count;
    std::uint64_t bytes;
  };
  constexpr std::array extents{
      Extent{"unsigned char", "(1ULL << 61) - 1", ast::Builtin::unsigned_char, clang_boundary - 1, clang_boundary - 1},
      Extent{"unsigned char", "1ULL << 61", ast::Builtin::unsigned_char, clang_boundary, clang_boundary},
      Extent{"unsigned long long", "1ULL << 58", ast::Builtin::unsigned_long_long, std::uint64_t{1} << 58, clang_boundary},
      Extent{"unsigned char", "(1ULL << 63) - 1", ast::Builtin::unsigned_char, spec_boundary - 1, spec_boundary - 1},
      Extent{"unsigned short", "1ULL << 62", ast::Builtin::unsigned_short, std::uint64_t{1} << 62, spec_boundary},
  };
  for (const auto& extent : extents) {
    const std::string text = std::format(declaration, extent.element, extent.bound);
    const auto observe = [&](pl::Session& session, ast::Compatibility mode)
        -> std::optional<FixedArrayTypedefProbe::Array> {
      pp::Config config;
      config.standard = ycxx::lex::SourceStandard::c23;
      config.target = &target;
      config.compatibility = mode;
      session.set_source(tu, root, text, "extent.o", {}, config);
      const auto& front = session.get<pl::TuFront>(tu);
      const auto& aliases = session.get<FixedArrayTypedefProbe>(tu);
      const auto& object = session.get<pl::Tu>({tu});
      const auto limit = mode == ast::Compatibility::clang ? clang_boundary : spec_boundary;
      if (extent.bytes >= limit) {
        const auto bound_at = std::format("{}:1:{}", root, text.find(extent.bound) + 1);
        check(front.has_errors() && front.messages.size() == 1 &&
              front.messages.front().text == "C array typedef bound exceeds the target object-size limit" &&
              front.messages.front().where == bound_at && aliases.empty() && !object.object,
              "a fixed array typedef exceeding the active byte limit has a located range diagnostic");
        return std::nullopt;
      }
      const auto& element_layout = target[extent.builtin];
      const bool valid = !front.has_errors() && aliases.size() == 1 && aliases.front().name == "Limit" &&
          aliases.front().array.element == extent.builtin && aliases.front().array.count == ast::Bits128{extent.count, 0} &&
          aliases.front().array.size == extent.bytes && aliases.front().array.alignment == element_layout.align &&
          object.errors.empty() && object.object && object.object->symbols.empty() &&
          std::ranges::all_of(object.object->sections, [](const auto& section) { return section.size() == 0; });
      check(valid, "an admitted large array typedef retains its target layout without emitting native storage");
      if (!valid) return std::nullopt;
      return aliases.front().array;
    };

    pl::Session resident;
    const auto baseline = observe(resident, ast::Compatibility::spec);
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::clang, ast::Compatibility::gcc}) {
      pl::Session cold;
      const auto warm_result = observe(resident, mode);
      check(warm_result == observe(cold, mode) && (!warm_result || warm_result == baseline),
            "switching the same C input's compatibility mode agrees with a fresh compilation");
    }
    observe(resident, ast::Compatibility::clang);
    check(observe(resident, ast::Compatibility::spec) == baseline,
          "restoring specification mode after Clang mode restores the earlier fixed array result");
  }
}

}  // namespace

int main() {
  assertion_trace_limits();
  shift_language_controls();
  generic_header_edits();
  shift_compatibility_controls();
  escaped_assertion_trace();
  pl::Session warm;
  sources(warm);
  header(warm, initial);
  const auto first = image(warm);
  const auto first_trace = pl::TuFront::show(warm.get<pl::TuFront>(program));
  check(first && first_trace.contains("C StaticAssert at /c23-assert/limits.h:2:1") &&
        first_trace.contains("condition at /c23-assert/limits.h:2:15"),
        "trace the accepted assertion and its condition to the physical header and macro invocation");
  const auto& empty = warm.get<pl::Tu>({assertion_only});
  check(empty.object && empty.errors.empty() && empty.object->symbols.empty() &&
        std::ranges::all_of(empty.object->sections, [](const auto& section) { return section.size() == 0; }),
        "an assertion-only C translation unit emits no symbols or section bytes");

  header(warm, invalid);
  const auto& failed = warm.get<pl::TuFront>(program);
  check(failed.has_errors() && failed.messages.size() == 1 &&
        failed.messages.front().where.ends_with("limits.h:2:15") &&
        failed.messages.front().text == "static assertion failed: require a positive code" &&
        pl::TuFront::show(failed).empty() && !image(warm),
        "a false header assertion replaces the earlier trace with a located diagnostic and blocks native output");

  header(warm, invalid_arithmetic);
  const auto& arithmetic = warm.get<pl::TuFront>(program);
  check(arithmetic.has_errors() && arithmetic.messages.size() == 1 &&
        arithmetic.messages.front().where.ends_with("limits.h:2:20") &&
        arithmetic.messages.front().text.contains("not an integer constant expression") && !image(warm),
        "an evaluated arithmetic error points to the nested macro invocation in the header");

  header(warm, restored);
  pl::Session cold;
  sources(cold);
  header(cold, restored);
  const auto repaired = image(warm);
  const auto repaired_trace = pl::TuFront::show(warm.get<pl::TuFront>(program));
  check(first && repaired == first && repaired == image(cold) &&
        repaired_trace == pl::TuFront::show(cold.get<pl::TuFront>(program)) &&
        repaired_trace.contains("limits.h:3:1"),
        "repair restores cold native output and updates the assertion's location");
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin}) {
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      enumerator_edits(*target, mode);
      enum_cast_edits(*target, mode);
      fixed_array_typedef_edits(*target, mode);
    }
    fixed_array_typedef_byte_limits(*target);
  }
  return ycxx::unit::result("pipeline.c23_static_assertion");
}
