// Local JSON Schema validation for configuration documents using Draft 2020-12.
export module ycxx.json.schema;

import std;
import ycxx.json;

export namespace ycxx::json {

struct SchemaError {
  bool invalid_schema;
  std::string pointer;  // RFC 6901 pointer into the instance, empty at its root
  ByteRange range;
  std::string message;
};

// Validates the structural assertion keywords documented in docs/EMBEDDING.md.
// An unsupported assertion encountered during validation produces an invalid_schema error.
std::expected<void, SchemaError> validate(const Json& instance, const Json& schema);

}  // namespace ycxx::json
