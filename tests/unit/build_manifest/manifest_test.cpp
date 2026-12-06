import std;
import ycxx.build.manifest;
import ycxx.unit;

namespace {

using namespace ycxx::build;
using ycxx::unit::check;

void declarations() {
  const auto manifest = parse_manifest(R"(# project definition
cpp.library "wire" {
    sources = ["src/one.cc", glob("src/**/*.cc", exclude = ["**/*_test.cc"]),
               artifact("schema", "implementation")]
    options = { "format" = "vulkan", }
}
cpp.executable "app" { deps = ["wire"] }
)");
  check(manifest && manifest->targets.size() == 2, "two declarations in written order");
  if (!manifest || manifest->targets.size() != 2) return;
  const auto& library = manifest->targets[0];
  check(library.kind == "cpp.library" && library.name == "wire" &&
            library.location.line == 2 && library.location.column == 1,
        "declaration kind, name, and source location");
  check(library.fields.size() == 2 && library.fields.front().first == "sources",
        "field order");
  if (library.fields.size() != 2) return;
  const auto* sources = std::get_if<List>(&library.fields[0].second.data);
  check(sources && sources->size() == 3, "list accepts literal, glob and artifact");
  if (!sources || sources->size() != 3) return;
  const auto* path = std::get_if<std::string>(&(*sources)[0].data);
  const auto* glob = std::get_if<Glob>(&(*sources)[1].data);
  const auto* ref = std::get_if<ArtifactRef>(&(*sources)[2].data);
  check(path && *path == "src/one.cc", "literal source");
  check(glob && glob->pattern == "src/**/*.cc" &&
            glob->exclusions == std::vector<std::string>{"**/*_test.cc"},
        "explicit glob pattern and recursive exclusion");
  check(ref && ref->target == "schema" && ref->output == "implementation" &&
            (*sources)[2].location.line == 4 && (*sources)[2].location.column == 16,
        "located artifact reference independent of file existence");
}

void tool_selectors() {
  const auto manifest = parse_manifest(R"(host_action "default" { tool = cxx() }
host_action "named" { tool = cxx("clang++") }
host_action "absolute" { tool = cxx("/opt/host tools/c++") }
)");
  const std::array<std::optional<std::string_view>, 3> expected{
      std::nullopt, "clang++", "/opt/host tools/c++"};
  check(manifest && manifest->targets.size() == expected.size(), "host compiler selectors parse");
  if (!manifest || manifest->targets.size() != expected.size()) return;
  for (std::size_t i = 0; i < expected.size(); ++i) {
    const auto& fields = manifest->targets[i].fields;
    const auto* tool = fields.size() == 1 ? std::get_if<CxxTool>(&fields[0].second.data) : nullptr;
    check(tool && tool->compiler == expected[i], "compiler selector preserves the optional spelling");
  }

  const auto empty = parse_manifest(R"(host_action "rules" { tool = cxx("") })");
  check(!empty && empty.error().message.contains("empty compiler selector"), "reject an empty compiler name");
  check(!parse_manifest(R"(host_action "rules" { tool = cxx("a", "b") })"), "reject more than one compiler");
  check(!parse_manifest(R"(host_action "rules" { tool = cxx(clang) })"), "require a quoted compiler string");
}

void capability_bindings() {
  const auto manifest = parse_manifest(R"(capabilities.header "profile" {
    capabilities = { compiler = probe("builtin:cpp", "header.filesystem"),
                     fast = value("wire", "fast-mode") }
})");
  check(manifest && manifest->targets.size() == 1, "mixed capability bindings parse");
  if (!manifest || manifest->targets.size() != 1) return;
  const auto& fields = manifest->targets.front().fields;
  const auto* bindings = fields.size() == 1 ? std::get_if<Record>(&fields.front().second.data) : nullptr;
  check(bindings && bindings->size() == 2, "two named capability bindings");
  if (!bindings || bindings->size() != 2) return;
  const auto* probe = std::get_if<ProbeRef>(&(*bindings)[0].second.data);
  const auto* ref = std::get_if<ValueRef>(&(*bindings)[1].second.data);
  check(probe && probe->package == "builtin:cpp" && probe->probe == "header.filesystem",
        "compiler probe retains its package and probe name");
  check(ref && ref->target == "wire" && ref->field == "fast-mode" && (*bindings)[1].second.location.line == 3,
        "package value retains its producer, export, and source location");

  const auto empty = parse_manifest(R"(a "pkg" { binding = value("wire", "") })");
  check(!empty && empty.error().message.contains("empty value export name"), "reject an empty value export name");
}

void diagnostics() {
  constexpr std::string_view repeated_target = "a \"pkg\" {}\nb \"pkg\" {}";
  const auto other_name = parse_manifest(repeated_target);
  check(!other_name && other_name.error().range.location.line == 2 &&
            other_name.error().range.location.column == 3 &&
            other_name.error().message.contains("duplicate target") &&
            other_name.error().range.first == repeated_target.rfind("\"pkg\"") &&
            other_name.error().note && other_name.error().note->range.first == repeated_target.find("\"pkg\""),
        "duplicate target names point to both written names");
  constexpr std::string_view repeated_field = "a \"pkg\" {\n  sources = []\n  \"sources\" = []\n}";
  const auto duplicate = parse_manifest(repeated_field);
  check(!duplicate && duplicate.error().range.location.line == 3 &&
            duplicate.error().range.location.column == 3 &&
            duplicate.error().message.contains("duplicate field") &&
            duplicate.error().range.first == repeated_field.find("\"sources\"") &&
            duplicate.error().range.end - duplicate.error().range.first == std::string_view{"\"sources\""}.size() &&
            duplicate.error().note && duplicate.error().note->range.first == repeated_field.find("sources"),
        "duplicate fields point to both written keys, including quotation marks");
  constexpr std::string_view invalid_escape = R"(a "pkg" { sources = ["file\q.cpp"] })";
  const auto escaped = parse_manifest(invalid_escape);
  check(!escaped && escaped.error().message == "invalid string escape" &&
            escaped.error().range.first == invalid_escape.find(R"(\q)") &&
            escaped.error().range.end == escaped.error().range.first + 2 && escaped.error().help.contains(R"(\\)"),
        "the invalid escape marks two bytes and lists supported escapes");
  const auto escaped_whitespace = parse_manifest(R"(a "first\nsecond\r\tthird" {})");
  check(escaped_whitespace && escaped_whitespace->targets.size() == 1 &&
            escaped_whitespace->targets[0].name == "first\nsecond\r\tthird",
        "quoted strings still accept escaped line breaks and tabs");
  const auto parent_glob = parse_manifest(R"(a "pkg" { sources = glob("../*.cc") })");
  check(!parent_glob && parent_glob.error().message.contains("relative paths"),
        "glob cannot enumerate above manifest directory");
  for (const std::string_view unclosed_list : {R"(cpp.library "pkg" { sources = ["a")",
                                              R"(cpp.library "pkg" { sources = ["a",)",
                                              R"(cpp.library "pkg" { sources = [)"}) {
    const auto truncated = parse_manifest(unclosed_list);
    check(!truncated && truncated.error().message == "expected ']'" &&
              truncated.error().range.first == unclosed_list.size() &&
              truncated.error().range.end == unclosed_list.size() && truncated.error().note &&
              truncated.error().note->range.first == unclosed_list.find('['),
          "truncated list points to EOF and the written opening delimiter");
  }
  constexpr std::string_view plugin_typo = R"(use plguin("rules") as r)";
  const auto bad_import = parse_manifest(plugin_typo);
  check(!bad_import && bad_import.error().message == "expected plugin import" &&
            plugin_typo.substr(bad_import.error().range.first,
                               bad_import.error().range.end - bad_import.error().range.first) == "plguin",
        "the mistaken keyword carries its written range");
}

void glob_observations() {
  using enum EntryKind;
  std::map<std::string, std::vector<DirectoryEntry>, std::less<>> files{
      {".", {{"src", directory}, {"elsewhere", directory}}},
      {"src", {{"z.cc", regular}, {"empty", directory}, {"a_test.cc", regular},
               {"link", other}, {"c.cc", regular}, {"nested", directory}}},
      {"src/empty", {}},
      {"src/nested", {{"x.cc", regular}, {"y_test.cc", regular}}},
  };
  std::vector<std::string> observations;
  const DirectoryReader read = [&](std::string_view dir)
      -> std::expected<std::vector<DirectoryEntry>, std::string> {
    observations.emplace_back(dir);
    const auto found = files.find(dir);
    if (found == files.end()) return std::unexpected("unexpected directory read");
    return found->second;
  };
  const Glob shallow{.pattern = "src/*.cc", .exclusions = {"src/*_test.cc"}};
  const auto top_level = expand_glob(shallow, read);
  check(top_level == std::vector<std::string>{"src/c.cc", "src/z.cc"},
        "nonrecursive matches are sorted and filtered");
  check(observations == std::vector<std::string>{".", "src"},
        "nonrecursive expansion only reads the relevant directory and its parent");

  const Glob deep{.pattern = "src/**/**/*.cc", .exclusions = {"src/**/*_test.cc"}};
  observations.clear();
  const auto before = expand_glob(deep, read);
  check(before == std::vector<std::string>{"src/c.cc", "src/nested/x.cc", "src/z.cc"},
        "recursive matches allow zero or multiple directory levels and deduplicate");
  check(observations == std::vector<std::string>{".", "src", "src/empty", "src/nested"},
        "recursive expansion observes empty subdirectories once and skips symlinks");

  files["src/empty"].push_back({"new.cc", regular});
  files["src/nested"].erase(files["src/nested"].begin());
  const auto after = expand_glob(deep, read);
  check(after == std::vector<std::string>{"src/c.cc", "src/empty/new.cc", "src/z.cc"},
        "directory additions and removals change expansion");
}

}  // namespace

int main() {
  declarations();
  tool_selectors();
  capability_bindings();
  diagnostics();
  glob_observations();
  return ycxx::unit::result("build manifest");
}
