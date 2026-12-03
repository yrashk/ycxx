module ycxx.proposals;

import std;

namespace ycxx::proposals {

namespace {
consteval auto proposal_enumerators() { return std::define_static_array(std::meta::enumerators_of(^^proposal)); }
}  // namespace

std::optional<proposal> proposal_named(std::string_view name) {
  template for (constexpr auto e : proposal_enumerators()) {
    if (name == std::meta::identifier_of(e)) return [:e:];
  }
  return std::nullopt;
}

std::string_view name_of(proposal p) {
  template for (constexpr auto e : proposal_enumerators()) {
    if (p == [:e:]) return std::meta::identifier_of(e);
  }
  std::unreachable();
}

std::vector<std::string_view> proposal_names() {
  std::vector<std::string_view> names;
  template for (constexpr auto e : proposal_enumerators()) names.push_back(std::meta::identifier_of(e));
  return names;
}

std::expected<Set, std::string> parse_list(std::string_view list, Set into) {
  if (list.empty()) return std::unexpected(std::string("'-fproposal=' requires a proposal name"));
  for (auto part : list | std::views::split(',')) {
    std::string name;
    for (char c : part) name += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    auto p = proposal_named(name);
    if (!p) {
      std::string known;
      for (std::string_view n : proposal_names()) known += (known.empty() ? "" : ", ") + std::string(n);
      return std::unexpected(std::format("unknown proposal '{}' in '-fproposal={}'; known: {}", name, list, known));
    }
    into.add(*p);
  }
  return into;
}

std::string to_list(Set s) {
  std::string out;
  template for (constexpr auto e : proposal_enumerators()) {
    if (s.has([:e:])) out += (out.empty() ? "" : ",") + std::string(std::meta::identifier_of(e));
  }
  return out;
}

Result rewrite(std::string_view text, Set proposals, const Options& options) {
  if (proposals.has(proposal::p2688r6)) return rewrite_p2688(text, options);
  return Result{std::string(text), false, {}};
}

}  // namespace ycxx::proposals
