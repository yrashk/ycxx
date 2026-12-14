// Phase 7 consumes expanded identifiers, including those spelled in included files.
import std;
import ycxx.ast.target;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using lex::Tk;
using unit::check;

namespace {

pp::Preprocessed promoted(lex::SourceStandard standard, ast::Compatibility profile) {
  pp::Config config;
  config.standard = standard;
  config.compatibility = profile;
  pp::DiskHost host;
  pp::Session session(host, config);
  pp::Flat flat;
  flat.main = session.files.id("unit");
  flat.files = {flat.main, session.files.id("shared.h")};
  flat.file_names = {session.spellings.name("unit"), session.spellings.name("shared.h")};
  const auto identifier = [&](std::string_view name, pp::TokLoc loc) {
    flat.tokens.push_back({{Tk::identifier, 0, session.spellings.name(name)}, loc});
  };
  identifier("class", {0, 0, 0});
  identifier("throw", {0, 0, 6});
  flat.tokens.push_back({{Tk::l_paren, 0, 0}, {0, 0, 11}});
  flat.tokens.push_back({{Tk::r_paren, 0, 0}, {0, 0, 12}});
  identifier("_Atomic", {1, 0, 0});
  identifier("restrict", {1, 0, 8});
  identifier("true", {1, 0, 17});
  // Model the shared header's `#define SINGLE _Float32` and a direct `_Float64`.
  flat.expansions.push_back({.macro = session.spellings.name("SINGLE"), .site_offset = 14,
                             .definition_file = 1, .definition_offset = 30});
  identifier("_Float32", {1, 1, 37});
  identifier("_Float64", {1, 0, 46});
  return pp::to_region(session, flat);
}

}  // namespace

int main() {
  for (const auto profile : {ast::Compatibility::spec, ast::Compatibility::gcc, ast::Compatibility::clang}) {
    const auto cpp_float32 = profile == ast::Compatibility::clang ? Tk::identifier : Tk::kw__Float32;
    const auto cpp_float64 = profile == ast::Compatibility::clang ? Tk::identifier : Tk::kw__Float64;
    const auto c = promoted(lex::SourceStandard::c23, profile);
    const auto cpp = promoted(lex::SourceStandard::cxx26, profile);
    const auto kinds = [](const pp::Preprocessed& result) {
      return result.region.tokens | std::views::transform(&lex::Tok::kind);
    };
    const std::array c_kinds{Tk::identifier, Tk::identifier, Tk::l_paren, Tk::r_paren, Tk::kw__Atomic,
                             Tk::kw_restrict, Tk::kw_true, Tk::identifier, Tk::identifier, Tk::eof};
    const std::array cpp_kinds{Tk::kw_class, Tk::kw_noexcept, Tk::identifier, Tk::identifier,
                               Tk::kw_true, cpp_float32, cpp_float64, Tk::eof};
    check(c.diags.empty() && std::ranges::equal(kinds(c), c_kinds),
          "C promoted tokens preserve C identifiers and select C keywords in the header");
    check(cpp.diags.empty() && std::ranges::equal(kinds(cpp), cpp_kinds),
          "C++ promoted tokens keep the C++ vocabulary and empty exception specification recovery");
    if (c.region.tokens.size() == c_kinds.size()) {
      check(c.region.name(c.region.tokens[0]) == "class" && c.region.name(c.region.tokens[1]) == "throw",
            "C identifiers retain their written name");
      check(c.region.site(4) == pp::TokLoc{1, 0, 0} && c.region.files.at(1) == "shared.h",
            "promotion keeps the header source site");
      check(c.region.spelling(c.region.tokens[7]) == "_Float32" && c.region.spelling(c.region.tokens[8]) == "_Float64" &&
                c.region.locs[7] == pp::TokLoc{1, 1, 37} && c.region.site(7) == pp::TokLoc{0, 0, 14} &&
                c.region.site(8) == pp::TokLoc{1, 0, 46},
            "C retains direct and macro-produced FloatN identifiers and their source locations");
    }
    if (cpp.region.tokens.size() == cpp_kinds.size()) {
      check(cpp.region.site(1) == pp::TokLoc{0, 0, 6} && cpp.region.locs[5] == pp::TokLoc{1, 1, 37} &&
                cpp.region.site(5) == pp::TokLoc{0, 0, 14} && cpp.region.site(6) == pp::TokLoc{1, 0, 46},
            "C++ recovery keeps the exception spelling and both FloatN source locations");
    }
  }
  return unit::result("pp.c23_keyword_promotion");
}
