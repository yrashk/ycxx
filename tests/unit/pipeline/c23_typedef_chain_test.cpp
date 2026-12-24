import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir;
import ycxx.lex;
import ycxx.obj;
import ycxx.obj.elf;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace c23_typedef_chain_test {

// #3815. Check both C aliases directly against the C++ linkage control.
struct FunctionAliasType {
  using Key = pl::TuId;
  using Value = ast::Fp128;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    if (front.has_errors() || front.declared.size() != 2) co_return Value{};
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    constexpr std::array names{"Reader", "Synonym"};
    Value fingerprint{};
    for (std::size_t i = 0; i < names.size(); ++i) {
      const auto* alias = world.entities.find(front.declared[i].first);
      if (!alias || alias->kind != ycxx::sema::EntityKind::type_alias || alias->linkage != ast::Linkage::none ||
          world.ins.names.spelling(alias->name) != names[i]) co_return Value{};
      const auto type = world.ins.canonical(alias->type);
      if (!world.ins.types.is<ast::TFunction>(type) ||
          world.ins.types.get<ast::TFunction>(type).linkage != ast::LangLinkage::c) co_return Value{};
      const auto signature = world.ins.types.fp(type);
      if (i && signature != fingerprint) co_return Value{};
      fingerprint = signature;
    }
    co_return fingerprint;
  }
};

struct PublishedTypedefs {
  using Key = pl::TuId;
  // Entity fingerprints compare raw anchor identities across cold and resident sessions.
  // The third field records whether the anchor denotes the target's builtin va_list type.
  using Value = std::vector<std::tuple<std::string, ast::Fp128, bool>>;
  static ycxx::engine::query_task<Value> run(ycxx::engine::Ctx& cx, Key tu) {
    const auto& front = co_await cx.fetch<pl::TuFront>(tu);
    const auto& source = cx.fetch<pp::SourceOf>(pl::tu_file(cx, tu));
    auto& world = *pl::universe().world_for(*source.config.target);
    Value aliases;
    for (const auto& [entity, at] : front.declared) {
      const auto* binding = world.entities.find(entity);
      if (!binding) co_return Value{};
      if (binding->kind != ycxx::sema::EntityKind::type_alias) continue;
      if (binding->linkage != ast::Linkage::none) co_return Value{};
      aliases.emplace_back(world.ins.names.spelling(binding->name), world.ins.entities.fp(entity),
                           world.ins.same_type(binding->type, world.builtin_va_list()));
    }
    co_return aliases;
  }
};

}  // namespace c23_typedef_chain_test

namespace {

constexpr pl::TuId consumer{0}, aliases_only{1};
constexpr auto header_path = "/c23-alias/number.h";

void source(pl::Session& session, pl::TuId tu, std::string path, std::string text,
            const ast::Target& target = ast::x86_64_linux, ast::Compatibility mode = ast::Compatibility::spec) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &target;
  config.compatibility = mode;
  session.set_source(tu, std::move(path), std::move(text), std::format("alias-{}.o", tu.n), {}, std::move(config));
}

void header(pl::Session& session, std::string text) {
  session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(text));
}

std::optional<ast::Builtin> return_type(pl::Session& session) {
  const auto& unit = session.get<pl::TuUnit>(consumer);
  if (unit.front_failed || unit.entities.size() != 1) return std::nullopt;
  const auto& in = session.interners();
  const auto fn = in.types.get<ast::TFunction>(in.canonical(unit.entities.front().type));
  return ast::builtin_of(in, fn.ret);
}

std::optional<std::vector<std::uint8_t>> object_bytes(pl::Session& session) {
  const auto& generated = session.get<pl::Tu>({consumer});
  if (!generated.object || !generated.errors.empty()) return std::nullopt;
  const auto bytes = ycxx::obj::elf::write_object(*generated.object);
  if (!bytes) return std::nullopt;
  return *bytes;
}

// N3096 §§6.7.6.3, 6.7.8. The declaration and definition both depend on
// Base in the header. Changing its width must also update native arithmetic.
void edit_header() {
  const std::string source_text = "#include \"number.h\"\nTotal total(Total value);\n"
                                  "Total total(Total value) { return value + 2; }\n";
  const std::string initial = "typedef int Base;\ntypedef Base Total;\n";
  const std::string changed = "typedef long Base;\ntypedef Base Total;\n";
  pl::Session resident;
  source(resident, consumer, "/c23-alias/source.c", source_text);
  source(resident, aliases_only, "/c23-alias/types.c", "#include \"number.h\"\n");
  header(resident, initial);
  check(return_type(resident) == ast::Builtin::int_, "resolve a chained header alias in a direct prototype");
  const auto original = object_bytes(resident);
  check(original.has_value(), "emit a function with a typedef in its parameter and result");
  const auto& native = resident.get<pl::Tu>({aliases_only});
  check(native.errors.empty() && native.object && native.object->symbols.empty(),
        "alias-only translation units emit no native symbols");

  header(resident, changed);
  check(return_type(resident) == ast::Builtin::long_, "update a consumer's canonical return type after a header edit");
  const auto edited = object_bytes(resident);
  check(original && edited && original != edited, "changing int to long changes the native definition");
  pl::Session cold;
  source(cold, consumer, "/c23-alias/source.c", source_text);
  header(cold, changed);
  check(return_type(cold) == return_type(resident) && edited && edited == object_bytes(cold),
        "the edited header gives the same signature and ELF bytes in cold and resident sessions");

  header(resident, "typedef Unknown Total;\ntypedef long Unknown;\n");
  const auto& invalid = resident.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().where.ends_with("number.h:1:9") &&
        invalid.messages.front().text == "expected a supported C type specifier" &&
        !object_bytes(resident) && !resident.get<pl::Tu>({aliases_only}).object,
        "a forward typedef names its actual header error site");

  header(resident, initial);
  check(return_type(resident) == ast::Builtin::int_ && resident.get<pl::Tu>({aliases_only}).object.has_value() &&
        original && object_bytes(resident) == original,
        "restoring a failed header recovers the declaration and native object");
}

void edit_sizeof_header() {
  constexpr auto root = "#include \"number.h\"\nint measure(void) { return 40 + sizeof(Total); }\n";
  constexpr auto narrow = "typedef short Base;\ntypedef Base Total;\n";
  constexpr auto wide = "typedef long Base;\ntypedef Base Total;\n";
  const auto setup = [&](pl::Session& session, std::string alias) {
    source(session, consumer, "/c23-alias/sizeof-source.c", root);
    header(session, std::move(alias));
  };
  pl::Session resident;
  setup(resident, narrow);
  const auto first = object_bytes(resident);
  check(first.has_value(), "emit code for sizeof of a chained typedef in an included file");

  header(resident, wide);
  const auto updated = object_bytes(resident);
  pl::Session cold;
  setup(cold, wide);
  check(first && updated && first != updated && object_bytes(cold) == updated,
        "editing the earlier typedef changes emitted bytes and matches an independent build");

  header(resident, "typedef void Total;\n");
  const auto& invalid = resident.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().where.ends_with("sizeof-source.c:2:40") &&
        invalid.messages.front().text == "C sizeof requires a complete object type" &&
        !object_bytes(resident), "the incomplete alias is diagnosed at its use and invalidates the old object");

  header(resident, narrow);
  pl::Session fresh;
  setup(fresh, narrow);
  check(first && object_bytes(resident) == first && object_bytes(fresh) == first,
        "restoring the original alias recovers the same native object in warm and fresh sessions");
}

// N3096 §§6.3.1.3 and 6.5.4. Only the cast depends on the header.
// The function signature and every token in the body stay unchanged.
void edit_cast_header() {
  constexpr auto root = "#include \"number.h\"\nint convert(int n) { return (Total)n; }\n";
  constexpr auto path = "/c23-alias/cast.c";
  constexpr auto byte = "typedef unsigned char Base; typedef Base Total;\n";
  constexpr auto word = "typedef unsigned short Base; typedef Base Total;\n";
  pl::Session warm;
  source(warm, consumer, path, root);
  header(warm, byte);
  const auto initial = object_bytes(warm);
  check(initial && return_type(warm) == ast::Builtin::int_, "emit a cast through a chained header typedef");
  header(warm, "typedef const unsigned char Base; typedef Base Total;\n");
  check(initial && object_bytes(warm) == initial, "top-level qualification leaves the integer conversion unchanged");
  header(warm, word);
  const auto wide = object_bytes(warm);
  pl::Session cold;
  source(cold, consumer, path, root);
  header(cold, word);
  check(initial && wide && initial != wide && object_bytes(cold) == wide && return_type(warm) == ast::Builtin::int_,
        "changing only the cast destination updates the resident function like a cold compilation");
  header(warm, "typedef int *Total;\n");
  const auto& invalid = warm.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().where.ends_with("cast.c:2:36") &&
        invalid.messages.front().text == "unsupported C cast between these types" &&
        !object_bytes(warm), "a nonconstant integer cannot yet be cast to the pointer alias");
  header(warm, byte);
  check(initial && object_bytes(warm) == initial, "repairing the typedef restores the initial conversion");
}

// N3096 §§6.3.2.3, 6.5.4 and 6.7.7 (#4259). A header edit changes
// only the cast destination. The dereference must use the new load width.
void edit_pointer_cast_header() {
  constexpr auto path = "/c23-alias/load.c";
  constexpr auto root = "#include \"number.h\"\nint load(void *opaque) { return *(Total)opaque; }\n";
  constexpr auto word = "typedef int *Total;\n";
  constexpr auto byte = "typedef const unsigned char *Total;\n";
  pl::Session warm;
  source(warm, consumer, path, root);
  header(warm, word);
  const auto original = object_bytes(warm);
  check(original && return_type(warm) == ast::Builtin::int_, "dereference an int pointer cast from void *");
  header(warm, byte);
  const auto narrow = object_bytes(warm);
  pl::Session cold;
  source(cold, consumer, path, root);
  header(cold, byte);
  check(original && narrow && original != narrow && object_bytes(cold) == narrow &&
        return_type(warm) == ast::Builtin::int_,
        "changing the pointed-to type changes the native load and reproduces the cold object");

  header(warm, "typedef int Total;\n");
  const auto& invalid = warm.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().offset == std::string_view(root).rfind("opaque") &&
        invalid.messages.front().text == "unsupported C cast between these types" && !object_bytes(warm),
        "changing the alias to an integer diagnoses the unsupported pointer conversion at its operand");
  header(warm, word);
  check(original && object_bytes(warm) == original, "restoring the pointer typedef recovers the original load");
}

// N3096 §6.5.4 and [expr.cast]. Compare within each language so the
// alias must lower exactly like its builtin spelling in both frontends.
void equivalent_casts() {
  using Standard = ycxx::lex::SourceStandard;
  for (const auto standard : {Standard::c23, Standard::cxx26}) {
    const auto lower = [&](std::string_view type) {
      pl::Session session;
      pp::Config config;
      config.standard = standard;
      config.target = &ast::x86_64_linux;
      const auto text = std::format("typedef unsigned char Byte; typedef Byte Unit; "
                                    "int convert(int n) {{ return ({})n * 3; }}", type);
      session.set_source(consumer, standard == Standard::c23 ? "cast.c" : "cast.cpp", text, "cast.o", {}, config);
      const auto& unit = session.get<pl::TuUnit>(consumer);
      if (unit.front_failed || unit.functions.size() != 1) return std::string{};
      const auto& ir = session.get<pl::FunctionIr>({consumer, unit.functions.front().entity});
      return ir.body && !ir.error && ycxx::ir::verify(*ir.body) ? pl::FunctionIr::show(ir) : std::string{};
    };
    const auto builtin = lower("unsigned char");
    check(!builtin.empty() && lower("Unit") == builtin, "a typedef cast and builtin cast have identical L1");
  }
}

// N3096 §§6.2.7, 6.5.2.2 and 6.7.6.3. A header-only change
// modifies both the argument conversion and the incoming result ABI.
void edit_narrow_prototype() {
  constexpr auto root = "#include \"number.h\"\nint read(unsigned long n) { return relay(n); }\n";
  constexpr auto path = "/c23-alias/narrow.c";
  constexpr auto first = "typedef signed char Word;\nWord relay(Word);\n";
  constexpr auto second = "typedef unsigned short Word;\nWord relay(Word);\n";
  pl::Session warm;
  source(warm, consumer, path, root);
  header(warm, first);
  const auto original = object_bytes(warm);
  header(warm, second);
  const auto edited = object_bytes(warm);
  pl::Session cold;
  source(cold, consumer, path, root);
  header(cold, second);
  check(original && edited && original != edited && object_bytes(cold) == edited,
        "changing the signed byte prototype to unsigned short rebuilds the caller as in a cold session");
  header(warm, std::string(second) + "Word relay(short);\n");
  const auto& invalid = warm.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().text == "incompatible declarations of C function" &&
        invalid.messages.front().where.ends_with("number.h:3:6") &&
        invalid.messages.front().notes.size() == 1 && invalid.messages.front().notes.front().source &&
        invalid.messages.front().notes.front().source->first.line == 2 &&
        invalid.messages.front().notes.front().source->first.column == 6 && !object_bytes(warm),
        "the conflicting signedness is diagnosed at the second header declaration with its prior site");
  header(warm, second);
  check(edited && object_bytes(warm) == edited, "removing the conflicting prototype repairs the caller");
  header(warm, first);
  check(original && object_bytes(warm) == original, "restoring the original signedness restores the original ELF");
}

void edit_pointer_header() {
  const std::string text = "#include \"number.h\"\nint inspect(Timer value) { return 7; }\n"
                           "int inspect(void *value);\n";
  const std::string initial = "typedef void *Timer;\n";
  const std::string pointer_const = "typedef void *const Timer;\n";
  const auto signature = [](pl::Session& session) -> std::optional<ast::Fp128> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    if (unit.front_failed || unit.entities.size() != 1) return std::nullopt;
    const auto& in = session.interners();
    return in.types.fp(in.canonical(unit.entities.front().type));
  };
  pl::Session resident;
  source(resident, consumer, "/c23-alias/source.c", text);
  source(resident, aliases_only, "/c23-alias/types.c", "#include \"number.h\"\n");
  header(resident, initial);
  const auto first = signature(resident);
  const auto original = object_bytes(resident);
  check(first && original, "resolve a void pointer alias and its compatible explicit-pointer declaration");
  const auto& native = resident.get<pl::Tu>({aliases_only});
  check(native.errors.empty() && native.object && native.object->symbols.empty(),
        "a translation unit of pointer aliases emits no symbols");

  header(resident, pointer_const);
  check(first && signature(resident) == first,
        "qualifying the pointer itself preserves the adjusted parameter signature");
  pl::Session cold;
  source(cold, consumer, "/c23-alias/source.c", text);
  header(cold, pointer_const);
  const auto edited = object_bytes(resident);
  check(first && signature(cold) == first && edited && edited == object_bytes(cold),
        "the edited pointer signature and native definition agree between cold and resident");

  header(resident, "typedef const void *Timer;\n");
  const auto& incompatible = resident.get<pl::TuFront>(consumer);
  check(incompatible.has_errors() && incompatible.messages.size() == 1 &&
        incompatible.messages.front().offset == text.rfind("inspect") &&
        incompatible.messages.front().text == "incompatible declarations of C function" &&
        !resident.get<pl::Tu>({consumer}).object, "qualifying the pointee conflicts at the explicit-pointer declaration");
  header(resident, initial);
  check(first && signature(resident) == first && original && object_bytes(resident) == original &&
        resident.get<pl::Tu>({aliases_only}).object.has_value(),
        "restoring the pointer alias recovers the original signature and native object");
}

// N3096 §§6.7.6.1, 6.7.6.3/4,6,14 and 6.7.8 (#3590). A grouped-star
// qualifier affects the typedef but drops out of an adjusted parameter.
void edit_callback_header(const ast::Target& target, ast::Compatibility mode) {
  const std::string initial = "typedef void *(*Choose)(void *);\n";
  const std::string qualified = "typedef void *(*const Choose)(void *);\n";
  const std::string changed = "typedef void *(*Choose)(const void *);\n";
  const auto setup = [&](pl::Session& session, const std::string& text) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(consumer, "/c23-alias/callback.c", "#include \"number.h\"\nint inspect(Choose selected);\n",
                       "inspect.o", {}, config);
    session.set_source(aliases_only, "/c23-alias/types.c", "#include \"number.h\"\n", "types.o", {}, config);
    header(session, text);
  };
  const auto signature = [](pl::Session& session, ast::Cv cv) -> std::optional<ast::Fp128> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    const auto& object = session.get<pl::Tu>({consumer});
    const auto& aliases = session.get<pl::Tu>({aliases_only});
    if (unit.front_failed || unit.entities.size() != 1 || !object.object || !object.object->symbols.empty() ||
        !aliases.object || !aliases.object->symbols.empty()) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(unit.entities.front().type);
    const auto args = in.seqs.elements(in.types.get<ast::TFunction>(type).params);
    if (args.size() != 1 || !ast::is_pointer(in, args.front()) || ast::cv_of(args.front()) != ast::Cv::none ||
        !ast::is_function(in, ast::pointee_of(in, args.front()))) return std::nullopt;
    const auto inner = in.types.get<ast::TFunction>(ast::pointee_of(in, args.front()));
    const auto params = in.seqs.elements(inner.params);
    if (inner.linkage != ast::LangLinkage::c ||
        inner.ret != ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_)) ||
        params.size() != 1 || params[0] != ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, cv)))
      return std::nullopt;
    return in.types.fp(type);
  };
  pl::Session warm, cold;
  setup(warm, initial);
  const auto first = signature(warm, ast::Cv::none);
  check(first.has_value(), "publish a nested C signature with no native symbols");
  if (!first) return;
  const auto entity = warm.get<pl::TuUnit>(consumer).entities.front().id;
  const auto object = warm.get<pl::Tu>({consumer}).object;
  header(warm, qualified);
  check(signature(warm, ast::Cv::none) == first && warm.get<pl::TuUnit>(consumer).entities.front().id == entity &&
        warm.get<pl::Tu>({consumer}).object == object, "adjusting grouped-star CV keeps the outer declaration and ABI");
  header(warm, changed);
  setup(cold, changed);
  const auto update = signature(warm, ast::Cv::const_);
  check(update && update != first && update == signature(cold, ast::Cv::const_),
        "changing the inner pointee updates the outer function type as in a cold compilation");
  header(warm, initial + qualified);
  const auto& conflict = warm.get<pl::TuFront>(consumer);
  check(conflict.has_errors() && conflict.messages.size() == 1 &&
        conflict.messages.front().where.ends_with("number.h:2:23") && conflict.messages.front().notes.size() == 1 &&
        conflict.messages.front().notes.front().source &&
        conflict.messages.front().notes.front().source->first.line == 1 &&
        conflict.messages.front().notes.front().source->first.column == 17 &&
        !warm.get<pl::Tu>({consumer}).object && !warm.get<pl::Tu>({aliases_only}).object,
        "incompatible grouped-star CV identifies both aliases and suppresses both objects");
  const auto result_cv = initial + "typedef const int (*Metric)(int);\ntypedef int (*Metric)(int);\n";
  header(warm, result_cv);
  pl::Session fresh;
  setup(fresh, result_cv);
  for (auto* session : {&warm, &fresh}) {
    if (mode == ast::Compatibility::clang) {
      const auto& invalid = session->get<pl::TuFront>(consumer);
      check(invalid.has_errors() && invalid.messages.size() == 1 &&
            invalid.messages.front().where.ends_with("number.h:3:15") && invalid.messages.front().notes.size() == 1 &&
            !session->get<pl::Tu>({consumer}).object, "Clang mode preserves top-level callback result CV");
    } else {
      check(signature(*session, ast::Cv::none) == first, "spec and GCC ignore top-level callback result CV");
    }
  }
  header(warm, initial);
  check(signature(warm, ast::Cv::none) == first && warm.get<pl::Tu>({consumer}).object == object,
        "repair restores the original callback signature and native object");
}

// #3615. N3096 §7.16/4. Preserve the shipped header's partial-request protocol.
using c23_typedef_chain_test::PublishedTypedefs;

bool symbol_free(pl::Session& session, pl::TuId tu) {
  const auto& native = session.get<pl::Tu>({tu});
  return native.errors.empty() && native.object && native.object->symbols.empty() &&
         std::ranges::all_of(native.object->sections, [](const auto& section) { return section.relocs.empty(); });
}

void edit_word_mode_typedef(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto attributed = "typedef int Register __attribute__ ((__mode__ (__word__)));\n";
  constexpr auto plain = "typedef int Register;\n";
  constexpr auto root = "#include \"number.h\"\nRegister read(Register value);\n";
  const auto signature_is = [](pl::Session& session, ast::Builtin expected) {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    const auto entity = std::ranges::find(unit.entities, std::string_view("read"), &pl::Entity::name);
    if (unit.front_failed || entity == unit.entities.end()) return false;
    auto& in = session.interners();
    const auto type = in.canonical(entity->type);
    if (!in.types.is<ast::TFunction>(type)) return false;
    const auto fn = in.types.get<ast::TFunction>(type);
    const auto params = in.seqs.elements(fn.params);
    return ast::builtin_of(in, fn.ret) == expected && params.size() == 1 &&
           ast::builtin_of(in, params.front()) == expected;
  };
  // The C++ path currently retains the written int for this attribute.
  pl::Session cpp;
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::cxx26;
  config.target = &target;
  config.compatibility = mode;
  cpp.set_source(consumer, "/c23-alias/mode.cpp", root, "cpp.o", {}, config);
  header(cpp, attributed);
  check(signature_is(cpp, ast::Builtin::int_), "preserve existing C++ GNU word-mode handling");

  pl::Session resident;
  source(resident, consumer, "/c23-alias/mode.c", root, target, mode);
  source(resident, aliases_only, "/c23-alias/mode-aliases.c", "#include \"number.h\"\n", target, mode);
  header(resident, attributed);
  check(signature_is(resident, ast::Builtin::long_) && symbol_free(resident, aliases_only),
        "a word-mode typedef produces the builtin long ABI without emitting symbols");

  header(resident, plain);
  pl::Session cold;
  source(cold, consumer, "/c23-alias/mode.c", root, target, mode);
  header(cold, plain);
  check(signature_is(resident, ast::Builtin::int_) && signature_is(cold, ast::Builtin::int_),
        "removing the mode attribute changes the signature to int in both engine paths");

  header(resident, std::string(attributed) + plain);
  const auto& incompatible = resident.get<pl::TuFront>(consumer);
  check(incompatible.has_errors() && incompatible.messages.size() == 1 &&
        incompatible.messages.front().where.ends_with("number.h:2:13") &&
        incompatible.messages.front().text == "conflicting types for C typedef" &&
        incompatible.messages.front().notes.size() == 1 && incompatible.messages.front().notes.front().source &&
        incompatible.messages.front().notes.front().source->first.line == 1 &&
        incompatible.messages.front().notes.front().source->first.column == 13 &&
        !resident.get<pl::Tu>({consumer}).object && !resident.get<pl::Tu>({aliases_only}).object,
        "a mode-derived long typedef conflicts with a later int typedef at its written name");

  header(resident, attributed);
  pl::Session fresh;
  source(fresh, consumer, "/c23-alias/mode.c", root, target, mode);
  header(fresh, attributed);
  check(signature_is(resident, ast::Builtin::long_) && signature_is(fresh, ast::Builtin::long_) &&
        symbol_free(resident, consumer) && symbol_free(fresh, consumer) &&
        symbol_free(resident, aliases_only), "repair restores the normalized type and symbol-free object");
}

// #3803. A marker belongs to the file-scope declaration, including through a macro.
void edit_external_prefix(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto initial = "typedef int Sample;\n";
  constexpr auto marked = "#define PREFIX __extension__\nPREFIX __extension__ typedef int Sample;\n";
  constexpr std::string_view misplaced = "#define PREFIX __extension__\ntypedef PREFIX int Sample;\n";
  const auto open = [&](pl::Session& session, std::string contents) {
    source(session, consumer, "/c23-alias/prefix.c", "#include \"number.h\"\nSample read(Sample);\n", target, mode);
    header(session, std::move(contents));
  };
  const auto fingerprint = [](pl::Session& session) -> std::optional<ast::Fp128> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    if (unit.front_failed || unit.entities.size() != 1 || unit.entities.front().name != "read" ||
        !symbol_free(session, consumer)) return std::nullopt;
    auto& in = session.interners();
    return in.types.fp(in.canonical(unit.entities.front().type));
  };
  pl::Session warm;
  open(warm, initial);
  const auto original = fingerprint(warm);
  header(warm, marked);
  check(original && fingerprint(warm) == original, "repeat and macro prefixes preserve the symbol-free C prototype");

  const auto rejected = [&](pl::Session& session) {
    const auto& front = session.get<pl::TuFront>(consumer);
    if (!front.has_errors() || front.messages.size() != 1 ||
        !front.messages.front().where.ends_with("number.h:2:9") ||
        !front.messages.front().text.contains("expected a supported C type specifier") ||
        session.get<pl::Tu>({consumer}).object) return false;
    const auto& region = session.get<pp::Pp>(pp::FileId{consumer.n});
    for (std::size_t i = 0; i < region.tokens.size(); ++i) {
      const auto spelling = region.locs[i];
      if (!spelling.expansion || region.files[spelling.file] != header_path) continue;
      const auto use = region.site(i);
      if (spelling.offset == misplaced.find("__extension__") && region.files[use.file] == header_path &&
          use.offset == misplaced.rfind("PREFIX")) return true;
    }
    return false;
  };
  header(warm, std::string(misplaced));
  pl::Session invalid;
  open(invalid, std::string(misplaced));
  check(rejected(warm) && rejected(invalid), "retain the misplaced marker's spelling and diagnostic at its invocation");
  header(warm, marked);
  pl::Session fresh;
  open(fresh, marked);
  check(original && fingerprint(warm) == original && fingerprint(fresh) == original,
        "restoring the macro prefix restores the cold prototype without stale diagnostics");

  constexpr std::string_view definition =
      "#define PREFIX __extension__\n"
      "PREFIX __extension__ int sample_value(void) { return 37; }\n";
  pl::Session program;
  source(program, consumer, "/c23-alias/prefixed-definition.c", std::string(definition), target, mode);
  const auto& unit = program.get<pl::TuUnit>(consumer);
  check(!unit.front_failed && unit.functions.size() == 1, "publish one prefixed function definition");
  if (!unit.front_failed && unit.functions.size() == 1) {
    const auto& fn = unit.functions.front();
    const auto width = program.interners().ast.width(fn.body.tree);
    const auto at = [&](ast::u32 token) { return program.byte_offset(consumer, {fn.item, token}); };
    check(at(0) == definition.rfind("PREFIX") && at(1) == definition.rfind("__extension__") &&
          at(3) == definition.find("sample_value") && at(fn.body_offset) == definition.find('{') &&
          width && at(fn.body_offset + width - 1) == definition.find('}'),
          "the function spans both written markers, its declarator and the entire body");
  }
  const auto& native = program.get<pl::Tu>({consumer});
  check(native.errors.empty() && native.object &&
        std::ranges::count_if(native.object->symbols, [](const auto& symbol) {
          return symbol.defined() && (symbol.name_view() == "sample_value" || symbol.name_view() == "_sample_value");
        }) == 1, "publish the prefixed definition as a native C symbol");
}

void stock_va_list_header() {
  std::ifstream file(YCXX_C23_COMMON_INCLUDE "/stdarg.h");
  const std::string header{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  check(!header.empty(), "load the shipped stdarg.h without adapting its declarations");
  if (header.empty()) return;
  constexpr auto full = "#include \"stdarg.h\"\ntypedef va_list Final;\n";
  constexpr auto partial_then_full =
      "#define __need___va_list\n#include \"stdarg.h\"\n"
      "#define __need___va_list\n#include \"stdarg.h\"\n"
      "#if defined(__need___va_list) || defined(va_start)\n#error partial include leaked macros\n#endif\n"
      "typedef __gnuc_va_list BeforeFull;\n#include \"stdarg.h\"\n"
      "#ifndef va_start\n#error full include did not publish macros\n#endif\n"
      "typedef va_list AfterFull;\n";
  const auto exercise = [&](const ast::Target& target, ast::Compatibility mode) {
    pl::Session session;
    session.db().set<pp::FileContent>(pp::path_id("/c23-va-list/stdarg.h"), header);
    source(session, consumer, "/c23-va-list/full.c", full, target, mode);
    source(session, aliases_only, "/c23-va-list/partial.c", partial_then_full, target, mode);
    const auto& ordinary = session.get<PublishedTypedefs>(consumer);
    const auto& partial = session.get<PublishedTypedefs>(aliases_only);
    const auto named_builtin = [](const auto& alias, std::string_view name) {
      return std::get<0>(alias) == name && std::get<2>(alias);
    };
    check(ordinary.size() == 3 && named_builtin(ordinary[0], "va_list") &&
          named_builtin(ordinary[1], "__gnuc_va_list") && named_builtin(ordinary[2], "Final"),
          "full stdarg retains its two ABI aliases and the user's alias in source order");
    check(partial.size() == 4 && named_builtin(partial[0], "__gnuc_va_list") &&
          named_builtin(partial[1], "BeforeFull") && named_builtin(partial[2], "va_list") &&
          named_builtin(partial[3], "AfterFull"), "repeated partial requests preserve the first alias across full inclusion");
    check(ordinary.size() == 3 && partial.size() == 4 && std::get<1>(ordinary[1]) != std::get<1>(partial[0]),
          "the same header alias has separate anchors in distinct C translation units");
    const auto& front = session.get<pl::TuFront>(consumer);
    check(front.declared.size() == 3 && front.shapes.classes.empty() &&
          session.byte_offset(consumer, front.declared.front().second) == header.find("va_list;"),
          "the published anchor locates the alias name in the shipped header without declaring an ABI record");
    check(symbol_free(session, consumer) && symbol_free(session, aliases_only),
          "header-only builtin va_list declarations emit no native symbols");
  };
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang})
      exercise(*target, mode);
}

void edit_va_list_alias(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto initial = "typedef __builtin_va_list Value;\n";
  constexpr auto changed = "typedef struct { int element; } Value;\n";
  constexpr auto edit_path = "/c23-va-list/edit.h";
  constexpr auto root = "#include \"edit.h\"\n";
  const auto set_header = [&](pl::Session& session, std::string text) {
    session.db().set<pp::FileContent>(pp::path_id(edit_path), std::move(text));
  };
  pl::Session resident;
  set_header(resident, initial);
  source(resident, consumer, "/c23-va-list/edit.c", root, target, mode);
  const auto first = resident.get<PublishedTypedefs>(consumer);
  const auto original = resident.get<pl::Tu>({consumer}).object;
  check(first.size() == 1 && std::get<2>(first.front()) && symbol_free(resident, consumer),
        "publish the C ABI alias without emitting native symbols");

  set_header(resident, changed);
  const auto record = resident.get<PublishedTypedefs>(consumer);
  pl::Session cold;
  set_header(cold, changed);
  source(cold, consumer, "/c23-va-list/edit.c", root, target, mode);
  check(first.size() == 1 && record.size() == 1 && !std::get<2>(record.front()) &&
        std::get<1>(record.front()) != std::get<1>(first.front()) && record == cold.get<PublishedTypedefs>(consumer) &&
        symbol_free(resident, consumer), "rebinding to a user record publishes the current type in warm and cold sessions");

  set_header(resident, "typedef int Value;\n");
  check(resident.get<PublishedTypedefs>(consumer).empty() && symbol_free(resident, consumer),
        "rebinding to an ordinary scalar typedef removes the former published ABI alias");

  set_header(resident, "typedef __builtin_va_list Value;\ntypedef int Value;\n");
  const auto& invalid = resident.get<pl::TuFront>(consumer);
  check(invalid.has_errors() && invalid.messages.size() == 1 && invalid.declared.empty() &&
        invalid.messages.front().where.ends_with("edit.h:2:13") && invalid.messages.front().notes.size() == 1 &&
        invalid.messages.front().notes.front().source && invalid.messages.front().notes.front().source->file == edit_path &&
        invalid.messages.front().notes.front().source->first.line == 1 &&
        invalid.messages.front().notes.front().source->first.column == 27 &&
        invalid.messages.front().text == "conflicting types for C typedef" && !resident.get<pl::Tu>({consumer}).object,
        "an incompatible redeclaration reports the new header name without publishing a stale alias");

  set_header(resident, initial);
  set_header(cold, initial);
  check(first.size() == 1 && resident.get<PublishedTypedefs>(consumer) == first &&
        cold.get<PublishedTypedefs>(consumer) == first && symbol_free(resident, consumer) &&
        resident.get<pl::Tu>({consumer}).object == original && cold.get<pl::Tu>({consumer}).object == original,
        "repair restores the same ABI alias and symbol-free object in both engine paths");
}

// #3777 and #3863. N3096 §§6.7.6.3 and 7.16/4. Preserve the profile
// linkage distinction from 01a9d35e6 and f75253c39.
void direct_va_list_record_signature(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto unit_path = "/c23-va-signature/consume.c";
  constexpr auto include_path = "/c23-va-signature/ledger.h";
  const std::string aliases = "typedef __builtin_va_list LedgerCursor;\n"
                              "typedef LedgerCursor ReportCursor;\n"
                              "typedef ReportCursor DispatchCursor;\n";
  const std::string root = "#include \"ledger.h\"\n"
                           "extern int route_log(unsigned, LedgerCursor, int);\n"
                           "extern int route_log(unsigned channel, DispatchCursor state, int tag);\n";
  const auto provide = [&](pl::Session& session, const std::string& contents) {
    session.db().set<pp::FileContent>(pp::path_id(include_path), contents);
  };
  const auto open = [&](pl::Session& session, const std::string& contents) {
    pp::Config config;
    config.standard = ycxx::lex::SourceStandard::c23;
    config.target = &target;
    config.compatibility = mode;
    session.set_source(consumer, unit_path, root, "consume.o", {}, std::move(config));
    provide(session, contents);
  };
  struct Signature {
    ast::LangLinkage type_linkage;
    ast::Fp128 canonical_type;
    ast::Fp128 c_linkage_type;
    bool operator==(const Signature&) const = default;
  };
  const auto signature = [&](pl::Session& session) -> std::optional<Signature> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    const auto entry = std::ranges::find(unit.entities, std::string_view("route_log"), &pl::Entity::name);
    if (unit.front_failed || !unit.functions.empty() || entry == unit.entities.end()) return std::nullopt;
    auto& in = session.interners();
    const auto type = in.canonical(entry->type);
    if (!entry->is_function || entry->lang != ast::LangLinkage::c || entry->linkage != ast::Linkage::external ||
        !in.types.is<ast::TFunction>(type))
      return std::nullopt;
    const auto& function = in.types.get<ast::TFunction>(type);
    const auto parameters = in.seqs.elements(function.params);
    if (function.variadic || parameters.size() != 3 ||
        in.canonical(function.ret) != ast::builtin(in, ast::Builtin::int_) ||
        in.canonical(parameters[0]) != ast::builtin(in, ast::Builtin::unsigned_int) ||
        in.canonical(parameters[2]) != ast::builtin(in, ast::Builtin::int_))
      return std::nullopt;
    const auto valist = in.canonical(parameters[1]);
    if (&target == &ast::x86_64_linux) {
      if (!in.types.is<ast::TPointer>(valist) || !in.types.is<ast::TClass>(in.types.get<ast::TPointer>(valist).pointee))
        return std::nullopt;
    } else if (!in.types.is<ast::TClass>(valist)) {
      return std::nullopt;
    }
    auto c_linkage = function;
    c_linkage.linkage = ast::LangLinkage::c;
    return Signature{function.linkage, in.types.fp(type), in.types.fp(in.intern_type(c_linkage))};
  };

  if (&target == &ast::aarch64_darwin) {
    pl::Session darwin;
    open(darwin, aliases);
    const auto& rejected = darwin.get<pl::TuFront>(consumer);
    check(rejected.has_errors() && rejected.messages.size() == 1 &&
          rejected.messages.front().where.ends_with("consume.c:2:32") && !darwin.get<pl::Tu>({consumer}).object,
          "a Darwin builtin alias in a prototype stays deferred at its first written use");
    return;
  }

  pl::Session resident;
  open(resident, aliases);
  const auto first = signature(resident);
  check(first && first->type_linkage == ast::LangLinkage::c && symbol_free(resident, consumer),
        "publish a canonical C va_list parameter of the target's kind in a C function type");
  const auto object = resident.get<pl::Tu>({consumer}).object;
  pl::Session cxx;
  pp::Config cxx_config;
  cxx_config.standard = ycxx::lex::SourceStandard::cxx26;
  cxx_config.target = &target;
  cxx_config.compatibility = mode;
  cxx.set_source(consumer, "/c23-va-signature/consume.cpp", aliases +
                 "extern \"C\" int route_log(unsigned, DispatchCursor, int);\n",
                 "consume.o", {}, std::move(cxx_config));
  const auto cxx_signature = signature(cxx);
  const bool spec = mode == ast::Compatibility::spec;
  const auto cxx_type_linkage = spec ? ast::LangLinkage::c : ast::LangLinkage::cxx;
  check(first && cxx_signature && cxx_signature->type_linkage == cxx_type_linkage &&
        first->c_linkage_type == cxx_signature->c_linkage_type &&
        (first->canonical_type == cxx_signature->canonical_type) == spec && symbol_free(cxx, consumer),
        "match C and C++ signature components and apply the profile's C++ function-type linkage rule");

  std::string moved = "\n" + aliases;
  provide(resident, moved);
  pl::Session fresh;
  open(fresh, moved);
  check(first && signature(resident) == first && signature(fresh) == first &&
        resident.get<pl::Tu>({consumer}).object == object && fresh.get<pl::Tu>({consumer}).object == object,
        "moving the alias preserves its signature and native object in resident and fresh sessions");
  constexpr std::string_view spelling = "typedef ReportCursor DispatchCursor;";
  moved.replace(moved.find(spelling), spelling.size(), "typedef int DispatchCursor;");
  provide(resident, moved);
  const auto& failure = resident.get<pl::TuFront>(consumer);
  check(failure.has_errors() && failure.messages.size() == 1 &&
        failure.messages.front().where.ends_with("consume.c:3:12") &&
        failure.messages.front().notes.size() == 1 && failure.messages.front().notes.front().source &&
        failure.messages.front().notes.front().source->first.line == 2 &&
        failure.messages.front().notes.front().source->first.column == 12 &&
        !resident.get<pl::Tu>({consumer}).object,
        "rebinding the alias diagnoses the incompatible declaration with its first source site");
  provide(resident, aliases);
  check(first && signature(resident) == first && resident.get<pl::Tu>({consumer}).object == object,
        "restoring the va_list alias restores the original declaration and object");
}

// #3815, N3096 §§6.7.6.3 and 6.7.8. Adapt 151ce1e25 and fab1573b0.
void edit_direct_function_typedef_header() {
  using Probe = c23_typedef_chain_test::FunctionAliasType;
  constexpr auto path = "/c23-alias/function-type.c";
  constexpr auto root = "#include \"number.h\"\n"
                        "typedef Reader Synonym;\n"
                        "typedef long Reader(void *, const char *, unsigned long);\n";
  constexpr auto initial = "typedef long Reader(void *, const char values[], unsigned long);\n";
  constexpr auto adjusted = "typedef long Reader(void *context, const char values[3], unsigned long count);\n";
  constexpr auto incompatible = "\ntypedef long Reader(void *, char *, unsigned long);\n";
  const auto exercise = [&](const ast::Target& target, ast::Compatibility mode) {
    pl::Session resident;
    source(resident, consumer, path, root, target, mode);
    header(resident, initial);
    const auto original = resident.get<pl::Tu>({consumer}).object;
    const auto signature = resident.get<Probe>(consumer);
    const auto& front = resident.get<pl::TuFront>(consumer);
    check(signature != ast::Fp128{} && front.declared.size() == 2 &&
          resident.byte_offset(consumer, front.declared[0].second) == std::string_view(initial).find("Reader") &&
          resident.byte_offset(consumer, front.declared[1].second) == std::string_view(root).find("Synonym"),
          "the header and source each publish one alias at its first written name");
    const auto& unit = resident.get<pl::TuUnit>(consumer);
    check(!unit.front_failed && unit.entities.empty() && unit.variables.empty() && original &&
          original->symbols.empty() &&
          std::ranges::all_of(original->sections, [](const auto& section) { return section.relocs.empty(); }),
          "a direct function typedef and its typedef synonym require no native binding, symbol or relocation");

    pl::Session cold;
    source(cold, consumer, path, root, target, mode);
    header(cold, adjusted);
    header(resident, adjusted);
    check(original && resident.get<Probe>(consumer) == signature && cold.get<Probe>(consumer) == signature &&
          resident.get<pl::Tu>({consumer}).object == original &&
          cold.get<pl::Tu>({consumer}).object == original,
          "adding the bound and parameter names leaves the adjusted typedef type and both objects equivalent");

    const std::string bounded = "typedef long Reader(void *context, const char values[3], unsigned long count);\n"
                                "typedef int Scan(int length, char data[length]);\n";
    header(resident, bounded);
    const auto limit = resident.get<pl::DefinitionAt>(
        {consumer, pp::path_id(header_path), static_cast<ast::u32>(bounded.rfind("length"))});
    check(limit && limit->path == header_path && limit->offset == bounded.find("length") &&
          resident.get<pl::Tu>({consumer}).object == original,
          "an adjusted array in a function typedef navigates to its own prior parameter");

    header(resident, incompatible);
    const auto& bad = resident.get<pl::TuFront>(consumer);
    if (bad.has_errors() && bad.messages.size() == 1) {
      const auto& message = bad.messages.front();
      check(message.text == "conflicting types for C typedef" &&
            message.where.ends_with("function-type.c:3:14") && message.notes.size() == 1 &&
            message.notes.front().source && message.notes.front().source->file.ends_with("number.h") &&
            message.notes.front().source->first.line == 2 && message.notes.front().source->first.column == 14 &&
            !resident.get<pl::Tu>({consumer}).object,
            "an incompatible pointed-to qualification reports the new name and the moved prior header site");
    } else {
      check(false, "an incompatible edited function typedef produces one diagnostic");
    }
    header(resident, initial);
    check(original && resident.get<Probe>(consumer) == signature && resident.get<pl::Tu>({consumer}).object == original,
          "restoring the function typedef regenerates the same declaration-only type and object");
    return signature;
  };

  pl::Session cxx;
  pp::Config cxx_config;
  cxx_config.standard = ycxx::lex::SourceStandard::cxx26;
  cxx_config.target = &ast::x86_64_linux;
  cxx.set_source(consumer, "/c23-alias/function-type.cpp",
                 "extern \"C\" {\n"
                 "typedef long Reader(void *, const char *, unsigned long);\n"
                 "long read_sample(void *, const char *, unsigned long);\n"
                 "static_assert(__is_same(Reader, decltype(read_sample)));\n"
                 "}\n",
                 "function-type.o", {}, std::move(cxx_config));
  const auto c_linkage_signature = [](pl::Session& session) -> std::optional<ast::Fp128> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    if (unit.front_failed || unit.entities.size() != 1) return std::nullopt;
    const auto& in = session.interners();
    const auto type = in.canonical(unit.entities.front().type);
    if (!in.types.is<ast::TFunction>(type) || in.types.get<ast::TFunction>(type).linkage != ast::LangLinkage::c)
      return std::nullopt;
    return in.types.fp(type);
  };
  const auto cpp_signature = c_linkage_signature(cxx);
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      const auto actual = exercise(*target, mode);
      if (target == &ast::x86_64_linux)
        check(cpp_signature && actual == *cpp_signature, "the C function aliases match the explicit C-linkage C++ type");
    }
}

void edit_callback_result_header(const ast::Target& target, ast::Compatibility mode) {
  constexpr auto path = "/c23-alias/callback-result.c";
  constexpr auto root = "#include \"number.h\"\nextern Alias (select)(Handle *, Handler);\n";
  constexpr auto opaque = "typedef struct Slot Handle;\n"
                          "typedef int (*Handler)(Handle *);\n"
                          "typedef Handler Alias;\n"
                          "extern Handler select(Handle *, Handler);\n";
  constexpr auto complete = "typedef struct Slot { int index; } Handle;\n"
                            "typedef int (*Handler)(Handle *);\n"
                            "typedef Handler Alias;\n"
                            "extern Handler select(Handle *, Handler);\n";
  constexpr auto conflicting = "\ntypedef struct Slot { int index; } Handle;\n"
                               "typedef int (*Handler)(Handle *);\n"
                               "typedef long (*Alias)(Handle *);\n"
                               "extern Handler select(Handle *, Handler);\n";
  const auto signature = [](pl::Session& session) -> std::optional<std::pair<ast::Fp128, ast::Fp128>> {
    const auto& unit = session.get<pl::TuUnit>(consumer);
    if (unit.front_failed || unit.entities.size() != 1) return std::nullopt;
    const auto& entity = unit.entities.front();
    const auto& in = session.interners();
    const auto type = in.canonical(entity.type);
    if (entity.name != "select" || !entity.is_function || entity.lang != ast::LangLinkage::c ||
        entity.linkage != ast::Linkage::external || !in.types.is<ast::TFunction>(type))
      return std::nullopt;
    const auto function = in.types.get<ast::TFunction>(type);
    const auto params = in.seqs.elements(function.params);
    if (params.size() != 2 || !ast::is_pointer(in, params[0]) ||
        !in.types.is<ast::TClass>(ast::pointee_of(in, params[0])) ||
        !ast::is_pointer(in, function.ret) || !in.same_type(function.ret, params[1]))
      return std::nullopt;
    const auto result = ast::pointee_of(in, function.ret);
    if (!in.types.is<ast::TFunction>(result)) return std::nullopt;
    const auto callback = in.types.get<ast::TFunction>(result);
    const auto callback_params = in.seqs.elements(callback.params);
    if (callback.linkage != ast::LangLinkage::c || ast::builtin_of(in, callback.ret) != ast::Builtin::int_ ||
        callback_params.size() != 1 || !in.same_type(callback_params[0], params[0]))
      return std::nullopt;
    return std::pair{in.entities.fp(entity.id), in.types.fp(type)};
  };
  pl::Session resident;
  source(resident, consumer, path, root, target, mode);
  header(resident, opaque);
  const auto original_type = signature(resident);
  const auto original_object = resident.get<pl::Tu>({consumer}).object;
  check(original_type && original_object && original_object->symbols.empty() &&
        std::ranges::all_of(original_object->sections, [](const auto& section) { return section.relocs.empty(); }),
        "reconcile the grouped and ungrouped callback result prototypes without native symbols or relocations");

  pl::Session cold;
  source(cold, consumer, path, root, target, mode);
  header(cold, complete);
  header(resident, complete);
  check(original_type && signature(resident) == original_type && signature(cold) == original_type &&
        resident.get<pl::Tu>({consumer}).object == original_object && cold.get<pl::Tu>({consumer}).object == original_object,
        "completing the callback's opaque record preserves the function group, signature and cold object");

  // N3096 §6.7.6.3/4,14. Qualify the returned pointer, leaving
  // its pointee and the parameter unchanged.
  for (const bool first : {false, true}) {
    const auto declarations = std::string{"typedef struct Slot Handle;\n"
                                          "typedef int (*Handler)(Handle *);\n"} +
        (first ? "typedef Handler Alias;\nextern const Handler select(Handle *, Handler);\n"
               : "typedef const Handler Alias;\nextern Handler select(Handle *, Handler);\n");
    pl::Session fresh;
    source(fresh, consumer, path, root, target, mode);
    for (auto* session : {&resident, &fresh}) {
      header(*session, declarations);
      if (mode == ast::Compatibility::clang) {
        const auto& invalid = session->get<pl::TuFront>(consumer);
        check(invalid.has_errors() && invalid.messages.size() == 1 &&
              invalid.messages.front().where.ends_with("callback-result.c:2:15") &&
              invalid.messages.front().notes.size() == 1 && !session->get<pl::Tu>({consumer}).object,
              "Clang distinguishes top-level callback pointer result qualification in both orders");
      } else {
        check(original_type && signature(*session) == original_type &&
              session->get<pl::Tu>({consumer}).object == original_object,
              "spec and GCC drop top-level callback pointer qualification in both orders");
      }
    }
  }

  header(resident, conflicting);
  const auto& bad = resident.get<pl::TuFront>(consumer);
  if (bad.has_errors() && bad.messages.size() == 1) {
    const auto& message = bad.messages.front();
    check(message.text == "incompatible declarations of C function" && message.source &&
          message.source->file.ends_with("callback-result.c") &&
          message.source->first.line == 2 && message.source->first.column == 15 &&
          message.notes.size() == 1 && message.notes.front().source &&
          message.notes.front().source->file.ends_with("number.h") &&
          message.notes.front().source->first.line == 5 && message.notes.front().source->first.column == 16 &&
          !resident.get<pl::Tu>({consumer}).object,
          "a callback result conflict reports the grouped identifier and the moved header declaration");
  } else {
    check(false, "changing the callback alias result produces one C declaration conflict");
  }

  header(resident, opaque);
  check(original_type && signature(resident) == original_type && resident.get<pl::Tu>({consumer}).object == original_object,
        "restoring the opaque callback alias recovers the declaration group and native output");
}

}  // namespace

int main() {
  stock_va_list_header();
  edit_direct_function_typedef_header();
  edit_header();
  edit_sizeof_header();
  edit_cast_header();
  edit_pointer_cast_header();
  equivalent_casts();
  edit_pointer_header();
  edit_narrow_prototype();
  for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const auto mode : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
      edit_callback_header(*target, mode);
      edit_callback_result_header(*target, mode);
      edit_word_mode_typedef(*target, mode);
      edit_external_prefix(*target, mode);
      edit_va_list_alias(*target, mode);
      direct_va_list_record_signature(*target, mode);
    }
  return ycxx::unit::result("pipeline.c23_typedef_chain");
}
