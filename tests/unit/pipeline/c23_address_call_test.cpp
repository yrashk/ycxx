import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.obj.elf;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

namespace obj = ycxx::obj;
namespace pl = ycxx::pipeline;
namespace pp = ycxx::pp;
using ycxx::unit::check;

namespace {

constexpr pl::TuId tu{0};

void source(pl::Session& session, std::string file, std::string text) {
  pp::Config config;
  config.standard = ycxx::lex::SourceStandard::c23;
  config.target = &ycxx::ast::x86_64_linux;
  session.set_source(tu, std::move(file), std::move(text), "local-address.o", {}, config);
}

std::optional<std::vector<std::uint8_t>> image(pl::Session& session) {
  const auto& generated = session.get<pl::Tu>({tu});
  if (!generated.object || !generated.errors.empty()) return std::nullopt;
  auto linked = pl::link_executable(std::span(&*generated.object, 1), "local-address");
  if (!linked) return std::nullopt;
  return std::move(*linked);
}

void resident(const std::optional<std::filesystem::path>& output) {
  constexpr auto file = "/c23-address/call.c";
  const std::string provider = "int read_value(const int *point) { return *point; }\n";
  const std::string initial = provider + "int main(void) { int stored = 42; return read_value(&stored); }\n";
  const std::string changed = provider + "int main(void) { int stored = 47; return read_value(&stored); }\n";
  pl::Session warm;
  source(warm, file, initial);
  const auto first = image(warm);
  check(first.has_value(), "a direct local address call compiles and links");
  source(warm, file, changed);
  const auto updated = image(warm);
  check(first && updated && first != updated, "native caller output tracks an edit to the pointed-to object's initializer");
  pl::Session cold;
  source(cold, file, changed);
  check(updated && image(cold) == updated, "cold and resident native images agree after the initializer edit");

  const auto bad_call = provider + "int main(void) { int stored = 47; return read_value(stored); }\n";
  source(warm, file, bad_call);
  const auto& invalid = warm.get<pl::TuFront>(tu);
  check(invalid.has_errors() && invalid.messages.size() == 1 &&
        invalid.messages.front().text == "unsupported C pointer argument; use the address of an int local" &&
        invalid.messages.front().offset == bad_call.rfind("stored") && !image(warm),
        "an int argument at the pointer slot is diagnosed at the written token without native output");
  source(warm, file, initial);
  const auto restored = image(warm);
  check(first && restored == first, "repair restores the original native image");

  if (output && first && updated && restored) {
    check(!pl::write_file(*output / "initial", *first, true), "write the first native image");
    check(!pl::write_file(*output / "edited", *updated, true), "write the edited native image");
    check(!pl::write_file(*output / "restored", *restored, true), "write the restored native image");
  }
}

void write_fixture_object(const char* input, const char* output) {
  std::ifstream file(input);
  std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  check(!text.empty(), "read the independent C caller fixture");
  pl::Session session;
  source(session, input, std::move(text));
  const auto& generated = session.get<pl::Tu>({tu});
  check(generated.errors.empty() && generated.object, "compile the independent C caller fixture");
  if (!generated.object) return;
  const auto bytes = obj::elf::write_object(*generated.object);
  check(bytes.has_value(), "serialize the caller as ELF");
  if (bytes) check(!pl::write_file(output, *bytes, false), "write the independent caller object");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3) write_fixture_object(argv[1], argv[2]);
  else resident(argc == 2 ? std::optional{std::filesystem::path(argv[1])} : std::nullopt);
  return ycxx::unit::result("pipeline.c23_address_call");
}
