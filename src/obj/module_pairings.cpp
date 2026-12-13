// Declaration identity records for native objects that provide or import a module (#2903).
module ycxx.obj;

import std;

namespace ycxx::obj {
namespace {

constexpr std::string_view prefix = "__ycxx_module.";
constexpr std::string_view provider = "1.have.";
constexpr std::string_view importer = "1.need.";
constexpr std::size_t fingerprint_size = 32;

bool hexadecimal(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

bool valid_name(std::string_view name) {
  return std::ranges::all_of(std::views::split(name, '.'), [](auto word) {
    return !word.empty() && std::ranges::all_of(word, [](unsigned char c) {
      return c >= 0x80 || c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
             (c >= '0' && c <= '9');
    });
  }) && !name.empty();
}

}  // namespace

std::optional<std::string> stamp_module_declarations(object& object,
                                                    std::span<const module_declaration> declarations) {
  if (declarations.empty() || is_wasm(object.arch)) return std::nullopt;
  if (std::ranges::any_of(object.symbols, [](const auto& s) { return s.name_view().starts_with(prefix); }))
    return "a symbol uses the reserved native module metadata prefix";
  // Use an ordinary non-COMDAT section so the record survives archive extraction and group selection.
  const auto anchor = object.add_section(standard_section::rodata);
  object.sections[anchor].bytes.push_back(0);
  for (const auto& entry : declarations)
    object.define(std::format("{}{}{:016x}{:016x}.{}", prefix, entry.provides ? provider : importer,
                              entry.fingerprint.hi, entry.fingerprint.lo, entry.module_name),
                  binding::local, anchor, 0);
  return std::nullopt;
}

std::optional<std::string> module_pairings::add(std::string_view origin, std::string_view symbol,
                                               bool local_definition) {
  if (!symbol.starts_with(prefix)) return std::nullopt;
  symbol.remove_prefix(prefix.size());
  const auto malformed = [&] { return std::format("{}: malformed native module declaration metadata", origin); };
  const bool provides = symbol.starts_with(provider);
  if (!local_definition || (!provides && !symbol.starts_with(importer))) return malformed();
  symbol.remove_prefix(provides ? provider.size() : importer.size());
  if (symbol.size() <= fingerprint_size || symbol[fingerprint_size] != '.') return malformed();
  const auto fingerprint = symbol.substr(0, fingerprint_size);
  const auto name = symbol.substr(fingerprint_size + 1);
  if (!std::ranges::all_of(fingerprint, hexadecimal) || !valid_name(name)) return malformed();
  record entry{std::string(origin), std::string(name), std::string(fingerprint)};
  if (provides) providers_.emplace(std::string(name), std::move(entry));
  else importers_.push_back(std::move(entry));
  return std::nullopt;
}

std::optional<std::string> module_pairings::check() const {
  for (const auto& required : importers_) {
    const auto [first, last] = providers_.equal_range(required.module_name);
    for (auto found = first; found != last; ++found) {
      const auto& provided = found->second;
      if (provided.fingerprint != required.fingerprint)
        return std::format("{}: compiled module interface mismatch for '{}' with provider {}",
                           required.origin, required.module_name, provided.origin);
    }
  }
  return std::nullopt;
}

std::optional<std::string> check_module_pairings(std::span<const object> objects) {
  module_pairings pairings;
  for (const auto& object : objects)
    for (const auto& symbol : object.symbols)
      if (auto error = pairings.add(object.name, symbol.name_view(), symbol.bind == binding::local && symbol.defined()))
        return error;
  return pairings.check();
}

}  // namespace ycxx::obj
