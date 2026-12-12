module ycxx.items;

import std;

namespace ycxx::items {

// [module.unit], [module.import], [module.global.frag], [module.private.frag].
// Only phase-4 keywords start directives. Stop at the next such keyword if recovery is needed.
std::optional<ModuleDirectiveSyntax> module_directive(const pp::Region& region, u32 begin) {
  if (begin >= region.size() || !region.tokens[begin].has(lex::tok_flag::directive)) return {};
  const bool exported = region.tokens[begin].kind == Tk::kw_export;
  u32 pos = begin + (exported ? 1 : 0);
  if (pos >= region.size()) return {};
  auto kind = [&] {
    if (pos >= region.size() || region.tokens[pos].has(lex::tok_flag::directive)) return Tk::eof;
    return region.tokens[pos].kind;
  };
  auto take = [&](Tk expected) {
    if (kind() != expected) return false;
    ++pos;
    return true;
  };
  using Kind = ModuleDirectiveKind;
  const bool is_import = region.name(region.tokens[pos++]) == "import";
  if (!is_import && !exported) {
    if (take(Tk::semi)) return ModuleDirectiveSyntax{Kind::global_fragment, false, {}, pos};
    if (kind() == Tk::colon && pos + 1 < region.size() && region.tokens[pos + 1].kind == Tk::kw_private) {
      pos += 2;
      if (take(Tk::semi)) return ModuleDirectiveSyntax{Kind::private_fragment, false, {}, pos};
      return {};
    }
  }

  std::string name;
  auto dotted_name = [&] {
    while (kind() == Tk::identifier) {
      auto component = region.name(region.tokens[pos++]);
      if (component == "module" || component == "import") return false;
      name += component;
      if (!take(Tk::period)) return true;
      name += '.';
    }
    return false;
  };
  const bool header_name = is_import && kind() == Tk::header_name;
  if (header_name) {
    name = region.names[region.tokens[pos++].payload];
  } else if (is_import && take(Tk::colon)) {
    name += ':';
    if (!dotted_name()) return {};
  } else {
    if (!dotted_name()) return {};
    if (!is_import && take(Tk::colon)) {
      name += ':';
      if (!dotted_name()) return {};
    }
  }

  // Attributes end at a balanced ]] and may themselves contain bracketed tokens.
  while (take(Tk::l_square)) {
    if (!take(Tk::l_square)) return {};
    std::vector<Tk> closing{Tk::r_square};
    while (!closing.empty()) {
      const auto token = kind();
      switch (token) {
      case Tk::eof: return {};
      case Tk::l_paren: closing.push_back(Tk::r_paren); break;
      case Tk::l_brace: closing.push_back(Tk::r_brace); break;
      case Tk::l_square: closing.push_back(Tk::r_square); break;
      case Tk::l_splice: closing.push_back(Tk::r_splice); break;
      case Tk::r_paren: case Tk::r_brace: case Tk::r_square: case Tk::r_splice:
        if (token != closing.back()) return {};
        closing.pop_back();
        break;
      default: break;
      }
      ++pos;
    }
    if (!take(Tk::r_square)) return {};
  }
  if (!take(Tk::semi)) return {};
  return ModuleDirectiveSyntax{is_import ? Kind::import : Kind::declaration, exported, std::move(name), pos, header_name};
}

}  // namespace ycxx::items
