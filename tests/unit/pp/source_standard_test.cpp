import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using unit::check;

namespace {

void guarded_source() {
  pp::DiskHost host;
  pp::Config cpp_config;
  constexpr std::array<std::string_view, 1> args{"-fproposal=p2688r6"};
  std::size_t index = 0;
  const auto option = pp::take_option(args, index, cpp_config);
  check(option && *option, "the C++ proposal option is enabled for the control");
  constexpr std::string_view input = R"(#if 0
int hidden(int n) {
  return match (n) { case _ => 0; };
}
#endif
int value;
)";
  constexpr std::string_view path = "source.c";
  constexpr std::string_view include_dir = "/c23-source-standard";
  constexpr std::string_view support_header = "/c23-source-standard/ycxx/proposals/p2688.hpp";
  cpp_config.angle_dirs.emplace_back(include_dir);

  pp::Session cpp(host, cpp_config);
  const auto cpp_file = cpp.files.id(path);
  cpp.files.set_content(cpp_file, std::string(input));
  const auto* rewritten = cpp.files.content(cpp_file);
  check(rewritten && rewritten->text != input, "the C++ control rewrites the input");

  auto c_config = cpp_config;
  c_config.standard = lex::SourceStandard::c23;
  pp::Session c(host, c_config);
  const auto c_file = c.files.id(path);
  c.files.set_content(c_file, std::string(input));
  const auto direct = pp::Unit(c).run(c_file, path);
  check(!direct.builtins && direct.main && direct.main->fatal && direct.main->diags.size() == 1 &&
            direct.main->diags.front().kind == lex::LexDiag::unavailable_c23,
        "the exported low-level Unit rejects C23 before emitting predefined macros");

  const auto tokens = pp::preprocess(c, input, path);
  const auto* tokens_input = c.files.content(c_file);
  check(tokens_input && tokens_input->text == input, "C23 token input keeps its authored bytes");
  check(tokens.region.size() == 1 && tokens.region.tokens.front().kind == lex::Tk::eof &&
            tokens.diags.size() == 1 && tokens.diags.front().offset == 0,
        "the token interface rejects C23 at the start of the source");

  const auto [output, reports] = pp::preprocess_to_text(c, input, path);
  const auto* text_input = c.files.content(c_file);
  check(text_input && text_input->text == input, "C23 text input keeps its authored bytes");
  check(output.empty() && reports.size() == 1 && reports.front().message.error &&
            reports.front().message.file == path && reports.front().message.line == 1 &&
            reports.front().message.column == 1 && reports.front().message.text == "C23 preprocessing is unavailable",
        "the text interface reports C23 at the authored source");
  check(c.stats.computed == 0 && c.stats.reused == 0, "rejected preprocessing computes and reuses no regions");

  engine::Db db;
  constexpr pp::FileId file{0};
  db.set<pp::FileText>(file, std::string(input));
  // Rewriting inserts a support include even though the match itself is skipped.
  db.set<pp::FileContent>(pp::path_id(support_header), std::string{});
  const pp::Source cpp_source{std::string(path), {}, cpp_config};
  const pp::Source c_source{std::string(path), {}, c_config};
  db.set<pp::SourceOf>(file, cpp_source);
  const auto& original = db.get<pp::Pp>(file);
  const auto cpp_fingerprint = fingerprint(original);
  check(original.size() > 1 && std::ranges::contains(original.dependencies, support_header),
        "the C++ control preprocesses its source and the injected support header");
  check(db.diags_of<pp::Pp>(file).empty(), "the original C++ preprocessing has no diagnostics");

  db.set<pp::SourceOf>(file, c_source);
  const auto& rejected = db.get<pp::Pp>(file);
  check(rejected.size() == 1 && rejected.tokens.front().kind == lex::Tk::eof &&
            rejected.error_details.contains("C23 preprocessing is unavailable") && db.diags_of<pp::Pp>(file).size() == 1,
        "the resident input rejects C23 after a standard-only edit");

  db.set<pp::SourceOf>(file, cpp_source);
  check(fingerprint(db.get<pp::Pp>(file)) == cpp_fingerprint,
        "restoring the C++ standard recovers the original result");
  check(db.diags_of<pp::Pp>(file).empty(), "the restored C++ preprocessing has no diagnostics");
}

}  // namespace

int main() {
  using enum lex::SourceStandard;
  check(pp::Config{}.standard == cxx26 && lex::source_language(cxx26) == lex::SourceLanguage::cxx &&
            lex::source_language(c23) == lex::SourceLanguage::c,
        "C++26 is the default and the source standard determines the language");

  const std::array targets{&ast::wasm32_wasip1, &ast::wasm64_wasip1, &ast::x86_64_linux};
  const std::array profiles{ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang};
  std::set<Fp128> identities;
  for (const auto* target : targets) {
    for (const auto profile : profiles) {
      pp::Source source{"source", {}, {}};
      source.config.target = target;
      source.config.compatibility = profile;
      source.config.proposals.bits = 1;
      source.config.openmp = true;
      const auto& cpp_session = pp::session_for(source.config);
      source.config.standard = c23;
      check(&pp::session_for(source.config) != &cpp_session, "different standards use separate region caches");

      for (const auto standard : {cxx26, c23}) {
        source.config.standard = standard;
        source.config.threadsafe_statics = true;
        const auto enabled = fingerprint(source);
        const auto& enabled_session = pp::session_for(source.config);
        for (const bool threadsafe : {true, false}) {
          source.config.threadsafe_statics = threadsafe;
          const auto identity = fingerprint(source);
          identities.insert(identity);
          if (!threadsafe) {
            check((identity != enabled) == target->threads &&
                      (&pp::session_for(source.config) != &enabled_session) == target->threads,
                  "threadsafe statics split the fingerprint and session only on threaded targets");
          }

          engine::Sink bytes;
          engine::serialize(bytes, source);
          const auto wire = bytes.bytes();
          // With no overlay, the proposal and OpenMP bits remain in their original
          // option word, followed by the independent WASI threadsafe-statics byte.
          const std::array tail{std::byte{1}, std::byte{0}, std::byte{0}, std::byte{0},
                                standard == c23 ? std::byte{3} : std::byte{1},
                                std::byte{0}, std::byte{0}, std::byte{0}, std::byte(threadsafe ? 1 : 0)};
          check(std::ranges::equal(wire.last(tail.size()), tail), "source options retain their wire layout");
          engine::Source in(wire);
          const auto restored = engine::deserialize<pp::Source>(in);
          check(!in.failed() && in.done() && restored.config.target == target &&
                    restored.config.standard == standard && restored.config.compatibility == profile &&
                    restored.config.threadsafe_statics == threadsafe && restored.config.proposals.bits == 1 &&
                    restored.config.openmp && fingerprint(restored) == identity,
                "source codec preserves target, standard, profile, and independent flags");

          const auto rejects = [&](std::size_t offset, std::byte mask) {
            auto invalid = std::ranges::to<std::vector>(wire);
            invalid[invalid.size() - offset] |= mask;
            engine::Source bad(invalid);
            (void)engine::deserialize<pp::Source>(bad);
            return bad.failed();
          };
          check(rejects(1, std::byte{2}), "the source codec rejects an invalid threadsafe-statics byte");
          check(rejects(5, std::byte{4}), "the source codec rejects an unknown standard");
          check(rejects(2, std::byte{0x80}), "the source codec rejects unknown high standard bits");
        }
      }
    }
  }
  // Each WASI target contributes six identities, and threaded Linux contributes twelve.
  check(identities.size() == 24, "source identities isolate language, profile, and target across the matrix");
  guarded_source();
  return unit::result("pp.source_standard");
}
