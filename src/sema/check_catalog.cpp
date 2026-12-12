module ycxx.sema.check_catalog;

import std;
import ycxx.json;
import ycxx.json.schema;
import ycxx.sema.query;

namespace ycxx::sema::query {
namespace {

const json::Json& source_catalog_schema() {
  static const auto schema = [] {
    auto value = *json::parse_strict(R"({
      "$schema": "https://json-schema.org/draft/2020-12/schema",
      "type": "object",
      "required": ["schemaVersion", "catalog", "rules"],
      "additionalProperties": false,
      "properties": {
        "$schema": {"type": "string"},
        "schemaVersion": {"const": 1},
        "catalog": {"type": "string", "pattern": "^[a-z][a-z0-9-]*$"},
        "rules": {
          "type": "array",
          "minItems": 1,
          "items": {
            "type": "object",
            "required": ["id", "title", "check"],
            "additionalProperties": false,
            "properties": {
              "id": {"type": "string", "pattern": "^[a-z0-9][a-z0-9.-]*$"},
              "title": {"type": "string", "minLength": 1},
              "message": {"type": "string", "minLength": 1},
              "coverageNote": {"type": "string", "minLength": 1},
              "check": {
                "type": "object",
                "required": ["kind"],
                "additionalProperties": false,
                "properties": {
                  "kind": {"enum": ["match", "unavailable"]},
                  "query": {"$ref": "#/$defs/query"},
                  "reason": {"enum": ["manual-review", "unsupported"]}
                },
                "if": {"properties": {"kind": {"const": "match"}}},
                "then": {"required": ["query"], "not": {"required": ["reason"]}},
                "else": {"required": ["reason"], "not": {"required": ["query"]}}
              }
            },
            "if": {"properties": {"check": {"properties": {"kind": {"const": "match"}}}}},
            "then": {"required": ["message"]},
            "else": {"required": ["coverageNote"]}
          }
        }
      }
    })");
    std::get<json::Object>(value.v).emplace_back("$defs", *sema::query::Query::schema()["$defs"]);
    return value;
  }();
  return schema;
}

}  // namespace

std::expected<std::vector<CatalogEntry>, CatalogError> parse_catalog(std::string_view text) {
  const auto catalog = json::parse_strict(text);
  if (!catalog) {
    const auto& error = catalog.error();
    return std::unexpected(CatalogError{error.range.begin, error.range.end, {}, error.message});
  }
  if (const auto valid = json::validate(*catalog, source_catalog_schema()); !valid) {
    const auto& error = valid.error();
    return std::unexpected(CatalogError{error.range.begin, error.range.end, error.pointer, error.message});
  }
  std::vector<CatalogEntry> entries;
  for (const auto& rule : *(*catalog)["rules"]->array()) {
    auto id = std::format("{}/{}", *(*catalog)["catalog"]->string(), *rule["id"]->string());
    const auto& check = *rule["check"];
    const auto* query = check["query"];
    const auto* message = rule["message"];
    CatalogEntry entry{{std::move(id), message ? *message->string() : std::string{},
                        query ? json::dump(*query) : std::string{}}};
    if (const auto* reason = check["reason"]) {
      const auto availability = *reason->string() == "manual-review" ? UnavailableCheckReason::manual_review
                                                                       : UnavailableCheckReason::unsupported;
      entry.unavailable = UnavailableCheck{availability, reason->source.begin, reason->source.end};
    }
    entries.push_back(std::move(entry));
  }
  return entries;
}

}  // namespace ycxx::sema::query
