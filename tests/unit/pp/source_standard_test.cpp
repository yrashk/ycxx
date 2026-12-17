import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using unit::check;

namespace {

constexpr std::array profiles{ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang};

void source_language_tokens() {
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
#ifdef __cplusplus
int cxx_value;
#else
int c_value = __STDC_VERSION__;
int class(void) { return 41; }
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
  check(direct.builtins && direct.main && !direct.main->fatal && direct.main->diags.empty(),
        "the exported low-level Unit preprocesses C23 with its predefined macros");

  const auto has_token = [](const pp::Region& region, lex::Tk kind, std::string_view spelling) {
    return std::ranges::any_of(region.tokens, [&](const auto& token) {
      return token.kind == kind && region.spelling(token) == spelling;
    });
  };
  const auto c_tokens = [&](const pp::Region& region) {
    return has_token(region, lex::Tk::identifier, "class") &&
           has_token(region, lex::Tk::identifier, "c_value") &&
           has_token(region, lex::Tk::int_lit, "202311L") &&
           !has_token(region, lex::Tk::identifier, "cxx_value") &&
           !std::ranges::contains(region.dependencies, support_header);
  };
  const auto tokens = pp::preprocess(c, input, path);
  const auto* tokens_input = c.files.content(c_file);
  check(tokens_input && tokens_input->text == input, "C23 token input keeps its authored bytes");
  check(tokens.diags.empty() && c_tokens(tokens.region) && c.stats.computed > 0,
        "C23 token production selects the C branch, promotes the edition literal and keeps class as a name");

  const auto [output, reports] = pp::preprocess_to_text(c, input, path);
  const auto* text_input = c.files.content(c_file);
  check(text_input && text_input->text == input, "C23 text input keeps its authored bytes");
  check(reports.empty() && output.contains("int c_value = 202311L;") && output.contains("int value;") &&
            output.contains("int class(void)") && !output.contains("cxx_value") && !output.contains(support_header),
        "C23 text preprocessing uses C macros and does not inject the C++ proposal header");
  const auto reused = c.stats.reused;
  const auto [resident, text_reports] = pp::preprocess_to_text(c, input, path);
  check(resident == output && text_reports.empty() && c.stats.reused > reused,
        "repeated C23 text reuses the original preprocessing result");
  const auto tokens_again = pp::preprocess(c, input, path);
  check(tokens_again.diags.empty() && tokens_again.region == tokens.region,
        "text preprocessing in the same session preserves the C token result");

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
  check(has_token(original, lex::Tk::identifier, "cxx_value") && !has_token(original, lex::Tk::identifier, "c_value") &&
            std::ranges::contains(original.dependencies, support_header),
        "the C++ control preprocesses its source and the injected support header");
  check(db.diags_of<pp::Pp>(file).empty(), "the original C++ preprocessing has no diagnostics");

  db.set<pp::SourceOf>(file, c_source);
  const auto& selected = db.get<pp::Pp>(file);
  check(c_tokens(selected) && db.diags_of<pp::Pp>(file).empty(),
        "a resident standard-only edit produces the C token result");

  db.set<pp::SourceOf>(file, cpp_source);
  check(fingerprint(db.get<pp::Pp>(file)) == cpp_fingerprint,
        "restoring the C++ standard recovers the original result");
  check(db.diags_of<pp::Pp>(file).empty(), "the restored C++ preprocessing has no diagnostics");
}

void versioned_targets() {
  struct TargetCase {
    std::string_view spelling;
    std::string_view equivalent;
    std::string_view declaration;
  };
  constexpr std::array cases{
      TargetCase{"x86_64-pc-linux-gnu", "x86_64-linux-gnu", "gnu_default"},
      TargetCase{"x86_64-pc-linux-gnu.2.28", "x86_64-unknown-linux-gnu.2.28", "gnu_228"},
      TargetCase{"x86_64-pc-linux-gnu.2.34", "x86_64-linux-gnu.2.34.0", "gnu_234"},
      TargetCase{"x86_64-unknown-linux-ycxx", "x86_64-linux-ycxx", "linux_ycxx"},
      TargetCase{"arm64-apple-darwin", "aarch64-apple-macos", "darwin_default"},
      TargetCase{"arm64-apple-macos13.0", "arm64-apple-darwin22", "macos_13"},
      TargetCase{"arm64-apple-macos14.0", "aarch64-apple-darwin23", "macos_14"},
  };
  constexpr std::string_view input = R"(#if defined(__ycxx_linux__)
int linux_ycxx;
#elif __YCXX_TARGET_GLIBC_MINOR__ == 28
int gnu_228;
#elif __YCXX_TARGET_GLIBC_MINOR__ == 34
int gnu_234;
#elif defined(__gnu_linux__)
int gnu_default;
#elif __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ == 130000
int macos_13;
#elif __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__ == 140000
int macos_14;
#else
int darwin_default;
#endif
)";
  constexpr pp::FileId file{0};
  pp::DiskHost host;
  engine::Db db;
  db.set<pp::FileText>(file, std::string(input));
  std::set<Fp128> identities;
  std::set<const pp::Session*> sessions;
  for (const auto& entry : cases) {
    const auto target = ast::parse_target(entry.spelling);
    const auto alias = ast::parse_target(entry.equivalent);
    check(target && alias && *target == *alias, "equivalent target spellings have the same specification");
    if (!target || !alias) continue;
    const auto canonical = ast::format_target_spec(*target);
    for (const auto profile : profiles) {
      pp::Source cpp{"target.c", {}, {}};
      cpp.config.target = target->target;
      cpp.config.target_env = target->environment;
      cpp.config.target_version = target->version;
      cpp.config.compatibility = profile;
      auto c = cpp;
      c.config.standard = lex::SourceStandard::c23;
      engine::Sink cpp_bytes;
      engine::serialize(cpp_bytes, cpp);
      for (const auto& source : {cpp, c}) {
        identities.insert(fingerprint(source));
        sessions.insert(&pp::session_for(source.config));

        engine::Sink bytes;
        engine::serialize(bytes, source);
        engine::Source in(bytes.bytes());
        const auto restored = engine::deserialize<pp::Source>(in);
        check(!in.failed() && in.done() && restored.config.target_spec() == *target &&
                  restored.config.standard == source.config.standard && restored.config.compatibility == profile &&
                  fingerprint(restored) == fingerprint(source),
              "source round trip preserves the canonical target specification, standard, and profile");

        auto equivalent = source;
        equivalent.config.target = alias->target;
        equivalent.config.target_env = alias->environment;
        equivalent.config.target_version = alias->version;
        engine::Sink alias_bytes;
        engine::serialize(alias_bytes, equivalent);
        check(fingerprint(equivalent) == fingerprint(source) &&
                  &pp::session_for(equivalent.config) == &pp::session_for(source.config) &&
                  std::ranges::equal(alias_bytes.bytes(), bytes.bytes()),
              "target aliases share a cache identity, session, and wire representation");

        auto wire = std::ranges::to<std::vector>(bytes.bytes());
        if (source.config.standard == lex::SourceStandard::c23) {
          auto without_standard = wire;
          without_standard[without_standard.size() - 5] ^= std::byte{2};  // Bit 33, followed by the statics byte.
          check(std::ranges::equal(without_standard, cpp_bytes.bytes()),
                "C23 adds only its standard bit to the existing target record");
        }
        const auto target_bytes = std::as_bytes(std::span(canonical.data(), canonical.size()));
        const auto encoded_target = std::ranges::search(wire, target_bytes);
        check(!encoded_target.empty(), "the source record contains the formatted target specification");
        if (!encoded_target.empty()) {
          *encoded_target.begin() = std::byte{'?'};
          engine::Source malformed(wire);
          (void)engine::deserialize<pp::Source>(malformed);
          check(malformed.failed(), "the source codec rejects an invalid encoded target");
        }
      }
      if (target->environment == ast::default_environment(*target->target)) {
        auto implied = cpp;
        implied.config.target_env.reset();
        engine::Sink implied_bytes;
        engine::serialize(implied_bytes, implied);
        check(fingerprint(implied) == fingerprint(cpp) && std::ranges::equal(implied_bytes.bytes(), cpp_bytes.bytes()),
              "the explicit default environment retains the implied default's key and bytes");
      }

      db.set<pp::SourceOf>(file, cpp);
      const auto& accepted = db.get<pp::Pp>(file);
      const auto before = fingerprint(accepted);
      check(accepted.size() == 4 && accepted.spelling(accepted.tokens[1]) == entry.declaration &&
                db.diags_of<pp::Pp>(file).empty(),
            "resident C++ sees only the selected target's predefined macros");
      pp::Session text(host, c.config);
      const auto [c_output, c_reports] = pp::preprocess_to_text(text, input, c.path);
      check(c_reports.empty() && c_output.contains(std::format("int {};", entry.declaration)),
            "C text sees the selected target's predefined macros across the original profile matrix");

      db.set<pp::SourceOf>(file, c);
      const auto& selected = db.get<pp::Pp>(file);
      check(selected.size() == 4 && selected.spelling(selected.tokens[1]) == entry.declaration &&
                db.diags_of<pp::Pp>(file).empty(),
            "resident C token production uses the selected target's predefined macros");
      db.set<pp::SourceOf>(file, cpp);
      check(fingerprint(db.get<pp::Pp>(file)) == before && db.diags_of<pp::Pp>(file).empty(),
            "restoring C++ recovers the original target result and diagnostics");
    }
  }
  const auto expected = cases.size() * profiles.size() * 2;
  check(identities.size() == expected && sessions.size() == expected,
        "distinct effective target specifications, profiles, and standards use distinct keys and sessions");
}

}  // namespace

int main() {
  using enum lex::SourceStandard;
  check(pp::Config{}.standard == cxx26 && lex::source_language(cxx26) == lex::SourceLanguage::cxx &&
            lex::source_language(c23) == lex::SourceLanguage::c,
        "C++26 is the default and the source standard determines the language");

  const std::array targets{&ast::wasm32_wasip1, &ast::wasm64_wasip1, &ast::x86_64_linux};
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
  source_language_tokens();
  versioned_targets();
  return unit::result("pp.source_standard");
}
