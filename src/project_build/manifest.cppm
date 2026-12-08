// Declarative workspace definitions and filesystem-independent glob expansion (#1253).
export module ycxx.build.manifest;

import std;

export namespace ycxx::build {

struct SourceLocation {
  std::size_t line = 1;
  std::size_t column = 1;  // one-based byte column
  std::size_t offset = 0;
};

struct SourceRange {
  SourceLocation location;
  std::size_t first;
  std::size_t end;
};

struct ManifestNote {
  SourceRange range;
  std::string message;
};

struct ManifestError {
  SourceRange range;
  std::string message;
  std::optional<ManifestNote> note{};
  std::string help{};
  std::optional<std::string> assignment_field{};
};

struct ManifestParseEvidence {
  ManifestError error;
  std::string definition;
  std::string path = "build.ycxx";
  std::string context{};
};

struct Glob {
  std::string pattern;
  std::vector<std::string> exclusions;
};

struct ArtifactRef {
  std::string target;
  std::string output;
};

struct InputArg {
  std::string name;
};

struct OutputArg {
  std::string name;
};

struct TargetTriple {};
struct HostTriple {};

struct CxxTool {
  std::optional<std::string> compiler;
};

struct ProbeRef {
  std::string package;
  std::string probe;
};

struct ValueRef {
  std::string target;
  std::string field;
};

struct Value;
using List = std::vector<Value>;
using Record = std::vector<std::pair<std::string, Value>>;

struct Value {
  SourceLocation location;
  std::variant<std::string, List, Record, Glob, ArtifactRef, InputArg, OutputArg, CxxTool, ProbeRef, ValueRef,
               TargetTriple, HostTriple> data;
  std::optional<SourceRange> field_name{};
  std::optional<SourceRange> written_value{};

  std::optional<SourceRange> written_string() const {
    return std::holds_alternative<std::string>(data) ? written_value : std::nullopt;
  }
};

struct TargetDecl {
  SourceLocation location;
  SourceRange header;
  std::string kind;
  std::string name;
  Record fields;
  SourceRange name_range{};
};

struct PluginUse {
  SourceLocation location;
  SourceRange header;
  std::string package;
  std::string alias;
};

struct Manifest {
  std::vector<TargetDecl> targets;
  std::vector<PluginUse> plugins;
};

std::expected<Manifest, ManifestError> parse_manifest(std::string_view text);

enum class EntryKind { regular, directory, other };
struct DirectoryEntry {
  std::string name;
  EntryKind kind;
};

// Names are immediate directory entries. Missing directories return an empty list; an access
// failure returns an error. The caller can record the observations with the query engine.
using DirectoryReader =
    std::function<std::expected<std::vector<DirectoryEntry>, std::string>(std::string_view)>;

// The callback receives normalized paths relative to the manifest, with "." denoting its
// directory. Results are regular files in byte order. Symlinks are reported as EntryKind::other.
std::expected<std::vector<std::string>, std::string>
expand_glob(const Glob& glob, const DirectoryReader& read);

}  // namespace ycxx::build

namespace ycxx::build {
namespace {

using Pattern = std::vector<std::string_view>;

std::expected<Pattern, std::string> split_pattern(std::string_view pattern) {
  Pattern parts;
  for (;;) {
    const std::size_t slash = pattern.find('/');
    const std::string_view part = pattern.substr(0, slash);
    if (part.empty() || part == "." || part == ".." || part.contains('\0'))
      return std::unexpected("glob patterns must be nonempty, normalized relative paths");
    if (part != "**" && part.contains("**"))
      return std::unexpected("** must occupy a whole glob path component");
    parts.push_back(part);
    if (slash == std::string_view::npos) return parts;
    pattern.remove_prefix(slash + 1);
  }
}

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Manifest document() {
    Manifest result;
    std::map<std::string, SourceRange> names;
    std::map<std::string, SourceRange> aliases;
    skip_space();
    while (pos_ != text_.size()) {
      const auto at = location();
      const auto start = pos_;
      std::string kind = identifier();
      if (kind == "use") {
        const auto plugin_keyword = next_point();
        if (identifier() != "plugin")
          fail({plugin_keyword.location, plugin_keyword.first, pos_}, "expected plugin import");
        expect('(');
        auto package = string();
        expect(')');
        const auto as = next_point();
        if (identifier() != "as") fail({as.location, as.first, pos_}, "expected 'as' in plugin import");
        const auto alias_at = next_location();
        const auto first = pos_;
        auto alias = identifier();
        const SourceRange range{alias_at, first, pos_};
        if (alias.contains('.')) fail(range, "plugin alias must be a single name");
        const auto [previous, inserted] = aliases.try_emplace(alias, range);
        if (!inserted) fail(range, std::format("duplicate plugin alias '{}'", alias),
                            ManifestNote{previous->second, "first declaration of this alias"},
                            "use a distinct alias for each plugin import");
        result.plugins.push_back({at, {at, start, pos_}, std::move(package), std::move(alias)});
        skip_space();
        continue;
      }
      const auto name_at = next_location();
      const auto first = pos_;
      std::string name = string();
      const SourceRange range{name_at, first, pos_};
      if (name.empty()) fail(range, "target name is empty");
      const auto [previous, inserted] = names.try_emplace(name, range);
      if (!inserted) fail(range, std::format("duplicate target '{}'", name),
                          ManifestNote{previous->second, "first declaration of this target"},
                          "use a distinct name for each target");
      const SourceRange header{at, start, pos_};
      expect('{');
      result.targets.push_back({at, header, std::move(kind), std::move(name), record(0), range});
      skip_space();
    }
    return result;
  }

 private:
  static bool letter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
  }

  SourceLocation location() const { return {line_, column_, pos_}; }
  SourceLocation next_location() {
    skip_space();
    return location();
  }
  SourceRange point() const { return {location(), pos_, pos_}; }
  SourceRange next_point() {
    skip_space();
    return point();
  }

  char advance() {
    const char c = text_[pos_++];
    if (c == '\n') {
      ++line_;
      column_ = 1;
    } else {
      ++column_;
    }
    return c;
  }

  void skip_space() {
    while (pos_ < text_.size()) {
      const char c = text_[pos_];
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
        advance();
      } else if (c == '#') {
        while (pos_ < text_.size() && text_[pos_] != '\n') advance();
      } else {
        return;
      }
    }
  }

  char peek() {
    skip_space();
    return pos_ < text_.size() ? text_[pos_] : '\0';
  }

  bool consume(char c) {
    if (peek() != c) return false;
    advance();
    return true;
  }

  void expect(char c, std::optional<ManifestNote> note = std::nullopt) {
    if (!consume(c)) {
      const auto end = std::min(pos_ + 1, text_.size());
      fail(SourceRange{location(), pos_, end}, std::format("expected '{}'", c), std::move(note));
    }
  }

  [[noreturn]] static void fail(SourceRange range, std::string why,
                                std::optional<ManifestNote> note = std::nullopt, std::string help = {}) {
    throw ManifestError{range, std::move(why), std::move(note), std::move(help)};
  }

  std::string identifier() {
    if (!letter(peek())) fail(point(), "expected a name");
    const std::size_t begin = pos_;
    do {
      advance();
      if (pos_ == text_.size()) break;
      const char c = text_[pos_];
      if (!letter(c) && !(c >= '0' && c <= '9') && c != '.' && c != '-') break;
    } while (true);
    return std::string(text_.substr(begin, pos_ - begin));
  }

  std::string string() {
    const auto opening = next_point();
    expect('"');
    std::string result;
    while (pos_ < text_.size()) {
      const auto at = location();
      const auto first = pos_;
      const char c = advance();
      if (c == '"') return result;
      if (static_cast<unsigned char>(c) < 0x20) {
        const SourceRange range{at, first, pos_};
        const ManifestNote start{{opening.location, opening.first, opening.first + 1},
                                 "this string starts here"};
        if (c == '\n' || c == '\r')
          fail(range, "line break inside a quoted string", start,
               R"(close the string before the line break or use \n or \r to write it as an escape)");
        if (c == '\t')
          fail(range, "tab inside a quoted string", start, R"(use \t for a tab in the string)");
        fail(range, std::format("control character 0x{:02X} inside a quoted string",
                                static_cast<unsigned char>(c)),
             start, "remove this character or replace it with the intended text");
      }
      if (c != '\\') {
        result += c;
        continue;
      }
      if (pos_ == text_.size()) fail(SourceRange{at, first, pos_}, "unterminated escape");
      switch (advance()) {
        case '"': result += '"'; break;
        case '\\': result += '\\'; break;
        case 'n': result += '\n'; break;
        case 'r': result += '\r'; break;
        case 't': result += '\t'; break;
        default: fail(SourceRange{at, first, pos_}, "invalid string escape", std::nullopt,
                      R"(use \" for a quotation mark, \\ for a backslash, or \n, \r, and \t for whitespace)");
      }
    }
    fail(point(), "unterminated string");
  }

  Record record(int depth) {
    Record result;
    std::map<std::string, SourceRange> fields;
    while (!consume('}')) {
      const auto at = location();
      const auto first = pos_;
      std::string key = peek() == '"' ? string() : identifier();
      const SourceRange range{at, first, pos_};
      const auto [previous, inserted] = fields.try_emplace(key, range);
      if (!inserted) fail(range, std::format("duplicate field '{}'", key),
                          ManifestNote{previous->second, "first assignment of this field"},
                          "keep one assignment for this field and combine the values if needed");
      if (!consume('='))
        throw ManifestError{{location(), pos_, std::min(pos_ + 1, text_.size())}, "expected '='",
                            {}, {}, std::move(key)};
      auto entry = value(depth + 1);
      entry.field_name = range;
      result.emplace_back(std::move(key), std::move(entry));
      consume(',');
    }
    return result;
  }

  List list(int depth, SourceRange opening) {
    List result;
    const auto expect_close = [&] { expect(']', ManifestNote{opening, "list opened here"}); };
    while (!consume(']')) {
      if (pos_ == text_.size()) expect_close();
      result.push_back(value(depth + 1));
      if (!consume(',')) {
        expect_close();
        break;
      }
    }
    return result;
  }

  std::string pattern() {
    const auto at = next_point();
    std::string result = string();
    const auto parts = split_pattern(result);
    if (!parts) fail({at.location, at.first, pos_}, parts.error());
    return result;
  }

  Glob glob() {
    Glob result{.pattern = pattern(), .exclusions = {}};
    if (consume(',')) {
      const auto at = next_point();
      if (identifier() != "exclude") fail({at.location, at.first, pos_}, "expected 'exclude'");
      expect('=');
      expect('[');
      while (!consume(']')) {
        result.exclusions.push_back(pattern());
        if (!consume(',')) {
          expect(']');
          break;
        }
      }
    }
    return result;
  }

  Value value(int depth) {
    const auto opening = next_point();
    auto result = value_at(depth, opening);
    result.written_value = SourceRange{opening.location, opening.first, pos_};
    return result;
  }

  Value value_at(int depth, SourceRange opening) {
    const auto at = opening.location;
    if (depth > 64) fail(opening, "value nested too deeply");
    if (peek() == '"') return {at, string()};
    if (consume('[')) return {at, list(depth, SourceRange{at, pos_ - 1, pos_})};
    if (consume('{')) return {at, record(depth)};
    const auto name = identifier();
    if (name == "glob") {
      expect('(');
      auto spec = glob();
      expect(')');
      return {at, std::move(spec)};
    }
    if (name == "artifact") {
      expect('(');
      auto target = string();
      expect(',');
      auto output = string();
      expect(')');
      if (target.empty() || output.empty()) fail(opening, "empty artifact target or output");
      return {at, ArtifactRef{std::move(target), std::move(output)}};
    }
    if (name == "cxx") {
      expect('(');
      if (consume(')')) return {at, CxxTool{}};
      const auto compiler_at = next_point();
      auto compiler = string();
      if (compiler.empty()) fail(compiler_at, "empty compiler selector");
      expect(')');
      return {at, CxxTool{std::move(compiler)}};
    }
    if (name == "probe") {
      expect('(');
      const auto package_at = next_point();
      auto package = string();
      if (package.empty()) fail(package_at, "empty probe package target");
      expect(',');
      const auto probe_at = next_point();
      auto probe = string();
      if (probe.empty()) fail(probe_at, "empty probe id");
      expect(')');
      return {at, ProbeRef{std::move(package), std::move(probe)}};
    }
    if (name == "value") {
      expect('(');
      const auto target_at = next_point();
      auto target = string();
      if (target.empty()) fail(target_at, "empty value target");
      expect(',');
      const auto field_at = next_point();
      auto field = string();
      if (field.empty()) fail(field_at, "empty value export name");
      expect(')');
      return {at, ValueRef{std::move(target), std::move(field)}};
    }
    if (name == "input" || name == "output") {
      expect('(');
      auto binding = string();
      expect(')');
      if (binding.empty()) fail(opening, "empty action argument binding");
      if (name == "input") return {at, InputArg{std::move(binding)}};
      return {at, OutputArg{std::move(binding)}};
    }
    if (name == "target_triple" || name == "host_triple") {
      expect('(');
      expect(')');
      if (name == "host_triple") return {at, HostTriple{}};
      return {at, TargetTriple{}};
    }
    fail({at, opening.first, pos_}, std::format("unknown value '{}'", name));
  }

  std::string_view text_;
  std::size_t pos_ = 0;
  std::size_t line_ = 1;
  std::size_t column_ = 1;
};

// Match within one path component. A single wildcard never consumes a directory separator.
bool match_component(std::string_view pattern, std::string_view name) {
  std::size_t p = 0, n = 0, star = std::string_view::npos, retry = 0;
  while (n < name.size()) {
    if (p < pattern.size() && pattern[p] == '*') {
      star = p++;
      retry = n;
    } else if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
      ++p;
      ++n;
    } else if (star != std::string_view::npos) {
      p = star + 1;
      n = ++retry;
    } else {
      return false;
    }
  }
  return std::ranges::all_of(pattern.substr(p), [](char c) { return c == '*'; });
}

// Match a path against one exclusion with a bounded set of positions in the pattern. Processing
// ** in order permits zero-component matches and consumes arbitrary additional components.
bool match_path(const Pattern& pattern, std::string_view path) {
  std::vector<std::uint8_t> current(pattern.size() + 1);
  current.front() = 1;
  auto consume_empty = [&] {
    for (std::size_t i = 0; i < pattern.size(); ++i)
      if (current[i] && pattern[i] == "**") current[i + 1] = 1;
  };
  consume_empty();
  while (!path.empty()) {
    const std::size_t slash = path.find('/');
    const std::string_view component = path.substr(0, slash);
    std::vector<std::uint8_t> next(current.size());
    for (std::size_t i = 0; i < pattern.size(); ++i) {
      if (!current[i]) continue;
      if (pattern[i] == "**") next[i] = 1;
      else if (match_component(pattern[i], component)) next[i + 1] = 1;
    }
    current = std::move(next);
    consume_empty();
    if (slash == std::string_view::npos) break;
    path.remove_prefix(slash + 1);
  }
  return current.back() != 0;
}

}  // namespace

std::expected<Manifest, ManifestError> parse_manifest(std::string_view text) {
  try {
    return Parser(text).document();
  } catch (ManifestError& error) {
    return std::unexpected(std::move(error));
  }
}

std::expected<std::vector<std::string>, std::string>
expand_glob(const Glob& glob, const DirectoryReader& read) {
  const auto pattern = split_pattern(glob.pattern);
  if (!pattern) return std::unexpected(pattern.error());
  std::vector<Pattern> exclusions;
  for (const auto& exclusion : glob.exclusions) {
    auto parts = split_pattern(exclusion);
    if (!parts) return std::unexpected(parts.error());
    exclusions.push_back(std::move(*parts));
  }

  using State = std::pair<std::string, std::size_t>;
  std::set<State> pending{{"", 0}};
  std::set<State> visited;
  std::map<std::string, std::vector<DirectoryEntry>> listings;
  std::set<std::string> matches;
  while (!pending.empty()) {
    auto [dir, i] = *pending.begin();
    pending.erase(pending.begin());
    if (!visited.emplace(dir, i).second) continue;
    auto listing = listings.find(dir);
    if (listing == listings.end()) {
      auto entries = read(dir.empty() ? "." : std::string_view(dir));
      if (!entries) return std::unexpected(entries.error());
      listing = listings.emplace(dir, std::move(*entries)).first;
    }
    const auto component = (*pattern)[i];
    const bool recursive = component == "**";
    const bool last = i + 1 == pattern->size();
    if (recursive && !last) pending.emplace(dir, i + 1);
    for (const auto& [name, kind] : listing->second) {
      if (!recursive && !match_component(component, name)) continue;
      std::string path = dir.empty() ? name : dir + '/' + name;
      if (kind == EntryKind::directory) {
        if (recursive) pending.emplace(std::move(path), i);
        else if (!last) pending.emplace(std::move(path), i + 1);
      } else if (kind == EntryKind::regular && last) {
        if (!std::ranges::any_of(exclusions, [&](const Pattern& exclusion) {
              return match_path(exclusion, path);
            }))
          matches.insert(std::move(path));
      }
    }
  }
  return std::vector<std::string>(matches.begin(), matches.end());
}

}  // namespace ycxx::build
