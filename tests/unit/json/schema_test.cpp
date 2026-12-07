import std;
import ycxx.json;
import ycxx.json.schema;
import ycxx.unit;

namespace json = ycxx::json;
using ycxx::unit::check;

int main() {
  const auto schema = json::parse_strict(R"({
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$defs": {"bits/word": {"type": "string", "minLength": 2, "pattern": "^[0-9a-f]+$"}},
    "type": "object",
    "required": ["values"],
    "properties": {
      "values": {"type": "array", "minItems": 1,
                 "prefixItems": [{"$ref": "#/$defs/bits~1word"}], "items": false}
    },
    "additionalProperties": false
  })");
  check(schema.has_value(), "the schema parses");
  if (!schema) return ycxx::unit::result("JSON Schema");

  auto valid = json::parse_strict(R"({"values":["e0"]})");
  check(valid && json::validate(*valid, *schema), "the tuple validates through a local pointer");

  const std::string_view mistyped = R"({"values":[1]})";
  auto input = json::parse_strict(mistyped);
  auto mismatch = json::validate(*input, *schema);
  check(!mismatch && mismatch.error().pointer == "/values/0" &&
        mismatch.error().message == "expected string, found number" &&
        mistyped.substr(mismatch.error().range.begin, mismatch.error().range.end - mismatch.error().range.begin) == "1",
        "the type error identifies the exact value");

  const std::string_view unknown = R"({"values":["ab"],"extra":false})";
  input = json::parse_strict(unknown);
  mismatch = json::validate(*input, *schema);
  check(!mismatch && mismatch.error().pointer == "/extra" &&
        unknown.substr(mismatch.error().range.begin, mismatch.error().range.end - mismatch.error().range.begin) ==
            R"("extra")", "an unknown member identifies the property name");

  input = json::parse_strict(R"({"values":["90","ee"]})");
  mismatch = json::validate(*input, *schema);
  check(!mismatch && mismatch.error().pointer == "/values/1", "items rejects entries beyond the tuple");
  input = json::parse_strict(R"({"values":["aX"]})");
  mismatch = json::validate(*input, *schema);
  check(!mismatch && mismatch.error().pointer == "/values/0" &&
        mismatch.error().message.contains("matching"), "pattern is a search assertion");
  auto duplicates = json::parse_strict(R"({"values":[],"values":[]})");
  check(!duplicates && duplicates.error().message.contains("duplicate member"), "strict parsing rejects duplicate keys");

  const auto union_schema = json::parse_strict(R"({"oneOf":[{"type":"number"},{"type":"integer"}]})");
  input = json::parse_strict("12");
  mismatch = json::validate(*input, *union_schema);
  check(!mismatch && mismatch.error().message.contains("found 2"), "oneOf requires exactly one matching branch");
  const auto unsupported = json::parse_strict(R"({"unevaluatedItems":false})");
  mismatch = json::validate(*input, *unsupported);
  check(!mismatch && mismatch.error().invalid_schema && mismatch.error().message.contains("unevaluatedItems"),
        "unsupported assertions produce a schema error");
  return ycxx::unit::result("JSON Schema");
}
