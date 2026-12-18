import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;
import ycxx.obj;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace ast = ycxx::ast;
namespace lex = ycxx::lex;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId c{0}, cpp{1};
constexpr auto header_path = "/c23-array-prototype/inspect.h";

void inputs(pl::Session& session, std::string header) {
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &ast::x86_64_linux;
  session.set_source(c, "/c23-array-prototype/caller.c",
      "#include \"inspect.h\"\nint inspect(int count, const int *values);\nint main(void) { return 47; }\n",
      "caller.o", {}, config);
  config.standard = lex::SourceStandard::cxx26;
  session.set_source(cpp, "/c23-array-prototype/pointer.cpp",
      "extern \"C\" int inspect(int count, const int *values);\n", "pointer.o", {}, config);
  session.db().set<pp::FileContent>(pp::path_id(header_path), std::move(header));
}

std::optional<ast::QualType> signature(pl::Session& session, pl::TuId tu) {
  const auto& unit = session.get<pl::TuUnit>(tu);
  for (const auto& entity : unit.entities)
    if (entity.name == "inspect") return session.interners().canonical(entity.type);
  return std::nullopt;
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& native = session.get<pl::Tu>({c});
  if (!native.object || !native.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*native.object, 1), "array-prototype");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

}  // namespace

int main() {
  const std::string named = "int inspect(int count, const int values[count]);\n";
  const std::string omitted = "int inspect(int count, const int values[]);\n";
  const std::string star = "int inspect(int count, const int values[*]);\n";
  pl::Session resident;
  inputs(resident, named);
  const auto adjusted = signature(resident, c);
  check(adjusted && adjusted == signature(resident, cpp),
        "C array and C++ extern-C pointer spellings share the same type in one interner");
  const auto before = image(resident);
  const auto& object = resident.get<pl::Tu>({c}).object;
  check(before && object && object->symbols.size() == 1 && object->symbols.front().name_view() == "main",
        "prototype-only bounds emit no extra symbols and the ordinary body links");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), star);
  const auto after = image(resident);
  check(adjusted && signature(resident, c) == adjusted && before && after == before,
        "editing a named bound to star preserves the type and emits identical machine code");
  pl::Session cold;
  inputs(cold, star);
  check(after && image(cold) == after, "cold and resident output match after editing the array prototype");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), omitted);
  check(adjusted && signature(resident, c) == adjusted && before && image(resident) == before,
        "an omitted bound also preserves the adjusted signature and executable");

  resident.db().set<pp::FileContent>(pp::path_id(header_path), "int inspect(int count, int values[*]);\n");
  const auto& incompatible = resident.get<pl::TuFront>(c);
  check(incompatible.has_errors() && incompatible.messages.size() == 1 &&
        incompatible.messages.front().text == "incompatible declarations of C function" &&
        !image(resident), "a changed element qualifier conflicts with the compatible pointer redeclaration");
  resident.db().set<pp::FileContent>(pp::path_id(header_path), named);
  check(before && image(resident) == before, "repair restores the original executable");

  // N3096 §6.7.6.3. Exercise adjustment on a definition through native
  // emission, with the existing pointer consumer and a local address argument.
  const auto define = [](pl::Session& session, std::string_view parameter) {
    pp::Config config;
    config.standard = lex::SourceStandard::c23;
    config.target = &ast::x86_64_linux;
    session.set_source(c, "/c23-array-prototype/caller.c",
        std::format("#include \"inspect.h\"\nint inspect(int count, const int {}) {{ return *values; }}\n"
                    "int main(void) {{ int x = 47; return inspect(1, &x); }}\n", parameter), "caller.o", {}, config);
  };
  define(resident, "*values");
  const auto pointer_image = image(resident);
  define(resident, "values[]");
  const auto array_image = image(resident);
  check(pointer_image && array_image && adjusted && signature(resident, c) == adjusted,
        "pointer and omitted-bound definitions both link and retain the shared signature");
  pl::Session fresh;
  inputs(fresh, named);
  define(fresh, "values[]");
  check(array_image && image(fresh) == array_image, "cold and edited array definitions emit identical executables");
  return ycxx::unit::result("pipeline.c23_array_prototype");
}
