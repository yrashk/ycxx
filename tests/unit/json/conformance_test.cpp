import std;
import ycxx.json;
import ycxx.json.schema;
import ycxx.unit;

namespace json = ycxx::json;
namespace fs = std::filesystem;
using ycxx::unit::check;

namespace {

std::string read(const fs::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    check(false, std::format("open fixture {}", path.native()));
    return {};
  }
  return std::string(std::istreambuf_iterator<char>{input}, {});
}

void syntax(const fs::path& directory) {
  unsigned accepted = 0, rejected = 0, optional = 0, policy = 0;
  std::vector<fs::path> files;
  for (const auto& entry : fs::recursive_directory_iterator(directory))
    if (entry.path().extension() == ".json" || entry.path().extension() == ".bin")
      files.push_back(entry.path());
  std::ranges::sort(files);
  for (const auto& file : files) {
    const auto name = (file.extension() == ".bin" ? file.stem() : file.filename()).native();
    if (name.starts_with("i_")) {
      ++optional;
      const auto data = read(file);
      const bool parsed = json::parse(data).has_value();
      const bool strict = json::parse_strict(data).has_value();
      // The suite permits either outcome here. Exercise ycxx's UTF-8, surrogate, BOM and
      // depth policies, and exercise the numeric limits without assigning a suite verdict.
      if (!name.starts_with("i_number_")) {
        ++policy;
        check(!parsed && !strict, std::format("JSONTestSuite {} follows ycxx's input policy", name));
      }
      continue;
    }
    const bool valid = name.starts_with("y_");
    check(valid || name.starts_with("n_"), std::format("known JSONTestSuite fixture kind for {}", name));
    if (valid) ++accepted;
    else ++rejected;
    const auto data = read(file);
    check(json::parse(data).has_value() == valid, std::format("JSONTestSuite {} in standard mode", name));
    const bool duplicate = name == "y_object_duplicated_key.json" || name == "y_object_duplicated_key_and_value.json";
    auto strict = json::parse_strict(data);
    check(strict.has_value() == (valid && !duplicate), std::format("JSONTestSuite {} in strict mode", name));
    if (strict) {
      auto replay = json::parse_strict(json::dump(*strict));
      check(replay && json::validate(*replay, json::Object{{"const", *strict}}),
            std::format("JSONTestSuite {} round-trips through the serializer", name));
    }
  }
  check(accepted > 0 && rejected > 0, "JSONTestSuite positive and negative fixtures are present");
  std::println("JSONTestSuite: {} valid and {} invalid files in both modes; {} discretionary files ({} policy checks)",
               accepted, rejected, optional, policy);
}

// The upstream unified corpus labels groups by release year. Resolve the first constraint
// whose version is at or beyond the tested year, otherwise use the final constraint.
bool draft_2020(std::string_view constraints) {
  if (constraints.empty()) return true;
  constexpr int dialect = 2020;
  bool compatible = true;
  while (!constraints.empty()) {
    const auto comma = constraints.find(',');
    auto term = constraints.substr(0, comma);
    const bool upper = term.starts_with("<=");
    const bool exact = term.starts_with('=');
    if (upper || exact) term.remove_prefix(upper ? 2 : 1);
    int version = 0;
    const auto parsed = std::from_chars(term.data(), term.data() + term.size(), version);
    if (parsed.ec != std::errc{} || parsed.ptr != term.data() + term.size()) {
      check(false, std::format("recognized fixture compatibility constraint '{}'", term));
      return false;
    }
    compatible = upper ? dialect <= version : exact ? dialect == version : dialect >= version;
    if (dialect <= version || comma == constraints.npos) break;
    constraints.remove_prefix(comma + 1);
  }
  return compatible;
}

std::string_view description(const json::Json& fixture) {
  const auto* field = fixture["description"];
  return field && field->string() ? std::string_view(*field->string()) : std::string_view{};
}

void schema(const fs::path& directory) {
  constexpr std::string_view suites[]{
      "additionalProperties", "allOf", "anyOf", "boolean_schema", "const", "contains", "default",
      "dependentRequired", "dependentSchemas", "enum", "if-then-else", "items",
      "maxItems", "maxLength", "maxProperties", "maximum", "minItems", "minLength", "minProperties", "minimum",
      "multipleOf", "not", "oneOf", "pattern", "patternProperties", "properties", "propertyNames", "ref", "required",
      "type", "uniqueItems",
  };
  constexpr std::string_view local_ref_groups[]{
      "root pointer ref", "relative pointer ref to object", "relative pointer ref to array",
      "escaped pointer ref", "nested refs", "ref applies alongside sibling keywords",
      "property named $ref that is not a reference", "property named $ref, containing an actual $ref",
      "naive replacement of $ref with its destination is not correct",
      "$ref to boolean schema true", "$ref to boolean schema false", "refs with quote",
      "ref to if", "ref to then", "ref to else", "empty tokens in $ref json-pointer",
  };
  // Cross-keyword tests that need an assertion outside the supported vocabulary. The original
  // groups stay in the corpus so that enabling an assertion can add its existing cases.
  constexpr std::pair<std::string_view, std::string_view> deferred_groups[]{
      {"not", "collect annotations inside a 'not', even if collection is disabled"},
      {"pattern", "pattern with Unicode property escape requires unicode mode"},
      {"pattern", "pattern with Unicode property escape"},
      {"patternProperties", "patternProperties with Unicode property escape"},
  };
  unsigned cases = 0, reference_groups = 0, deferred = 0;
  for (const auto suite : suites) {
    const auto text = read(directory / (std::string(suite) + ".json"));
    const auto file = json::parse_strict(text);
    check(file.has_value(), std::format("parse schema fixture {}", suite));
    if (!file) continue;
    const auto* groups = (*file)["tests"];
    check(groups && groups->array(), std::format("read schema fixture groups in {}", suite));
    if (!groups || !groups->array()) continue;
    for (const auto& group : *groups->array()) {
      const auto* compatibility = group["compatibility"];
      if (compatibility && !draft_2020(*compatibility->string())) continue;
      if (std::ranges::contains(deferred_groups, std::pair{suite, description(group)})) {
        ++deferred;
        continue;
      }
      if (suite == "ref") {
        if (!std::ranges::contains(local_ref_groups, description(group))) continue;
        ++reference_groups;
      }
      const auto* schema = group["schema"];
      const auto* tests = group["tests"];
      check(schema && tests && tests->array(), std::format("read {} / {}", suite, description(group)));
      if (!schema || !tests || !tests->array()) continue;
      for (const auto& test : *tests->array()) {
        const auto* valid = test["valid"];
        const auto* data = test["data"];
        const auto name = std::format("{} / {} / {}", suite, description(group), description(test));
        check(valid && valid->boolean() && data, name);
        if (!valid || !valid->boolean() || !data) continue;
        ++cases;
        const auto result = json::validate(*data, *schema);
        if (!result && result.error().invalid_schema) {
          check(false, std::format("{}: {}", name, result.error().message));
        } else {
          check(result.has_value() == *valid->boolean(),
                result ? name : std::format("{}: {}", name, result.error().message));
        }
      }
    }
  }
  check(reference_groups == std::size(local_ref_groups), "all selected local reference groups are present");
  check(deferred == std::size(deferred_groups), "all deferred cross-keyword groups are accounted for");
  check(cases > 0, "valid and invalid upstream cases are tested");
  std::println("JSON Schema Test Suite: {} Draft 2020-12 cases in {} fixture files", cases, std::size(suites));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  if (std::string_view(argv[1]) == "syntax") syntax(argv[2]);
  else if (std::string_view(argv[1]) == "schema") schema(argv[2]);
  else return 2;
  return ycxx::unit::result(argv[1]);
}
