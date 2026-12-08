module ycxx.json.schema;

import std;
import ycxx.json;

namespace ycxx::json {
namespace {

using Result = std::expected<void, SchemaError>;

std::string child(std::string_view pointer, std::string_view name) {
  std::string out(pointer);
  out += '/';
  for (char c : name) {
    if (c == '~') out += "~0";
    else if (c == '/') out += "~1";
    else out += c;
  }
  return out;
}

bool equal(const Json& l, const Json& r) {
  if (l.v.index() != r.v.index()) return false;
  if (const auto* a = l.object()) {
    return a->size() == r.object()->size() && std::ranges::all_of(*a, [&](const auto& field) {
      const auto* value = r[field.first];
      return value && equal(field.second, *value);
    });
  }
  if (const auto* a = l.array()) return std::ranges::equal(*a, *r.array(), equal);
  if (const auto* b = l.boolean()) return *b == *r.boolean();
  if (const auto* n = l.number()) return *n == *r.number();
  if (const auto* s = l.string()) return *s == *r.string();
  return true;
}

struct Decimal {
  std::uint64_t digits = 0;
  int exponent = 0;
};

Decimal decimal(double value) {
  std::array<char, 32> buffer;
  const auto rendered = std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::abs(value),
                                      std::chars_format::scientific);
  const std::string_view text(buffer.data(), rendered.ptr);
  const auto exp = text.find_first_of("eE");
  Decimal out;
  bool fractional = false;
  for (const char c : text.substr(0, exp)) {
    if (c == '.') fractional = true;
    else {
      out.digits = out.digits * 10 + static_cast<unsigned>(c - '0');
      if (fractional) --out.exponent;
    }
  }
  if (exp != text.npos) {
    auto exponent = text.substr(exp + 1);
    if (exponent.starts_with('+')) exponent.remove_prefix(1);
    int shift = 0;
    std::from_chars(exponent.data(), exponent.data() + exponent.size(), shift);
    out.exponent += shift;
  }
  return out;
}

bool multiple_of(double value, double divisor) {
  if (value == 0) return true;
  auto dividend = decimal(value);
  auto unit = decimal(divisor);
  int scale = dividend.exponent - unit.exponent;
  // Cancel any decimal zeros before evaluating the integer remainder.
  while (scale < 0 && dividend.digits % 10 == 0) {
    dividend.digits /= 10;
    ++scale;
  }
  if (scale < 0) return false;
  auto remainder = dividend.digits % unit.digits;
  for (int i = 0; i < scale && remainder; ++i) remainder = (remainder * 10) % unit.digits;
  return remainder == 0;
}

constexpr std::array<std::string_view, 7> types{"null", "boolean", "object", "array", "number", "integer", "string"};

bool is_type(const Json& value, std::string_view kind) {
  if (kind == "null") return value.is_null();
  if (kind == "boolean") return value.boolean();
  if (kind == "object") return value.object();
  if (kind == "array") return value.array();
  if (kind == "string") return value.string();
  if (kind == "number") return value.number();
  const auto* n = value.number();
  return n && std::isfinite(*n) && std::floor(*n) == *n;
}

std::string type_of(const Json& value) {
  for (auto kind : types)
    if (is_type(value, kind)) return std::string(kind);
  std::unreachable();
}

const Json* local_ref(const Json& root, std::string_view ref) {
  if (!ref.starts_with('#')) return nullptr;
  ref.remove_prefix(1);
  std::string decoded;
  for (std::size_t i = 0; i < ref.size(); ++i) {
    if (ref[i] != '%') {
      decoded += ref[i];
      continue;
    }
    if (ref.size() - i < 3) return nullptr;
    unsigned octet = 0;
    const auto parsed = std::from_chars(ref.data() + i + 1, ref.data() + i + 3, octet, 16);
    if (parsed.ec != std::errc{} || parsed.ptr != ref.data() + i + 3) return nullptr;
    decoded += static_cast<char>(octet);
    i += 2;
  }
  ref = decoded;
  const Json* schema = &root;
  while (!ref.empty() && schema) {
    if (ref.front() != '/') return nullptr;
    ref.remove_prefix(1);
    const auto slash = ref.find('/');
    const auto escaped = ref.substr(0, slash);
    std::string name;
    for (std::size_t i = 0; i < escaped.size(); ++i) {
      if (escaped[i] != '~') name += escaped[i];
      else if (++i == escaped.size() || (escaped[i] != '0' && escaped[i] != '1')) return nullptr;
      else name += escaped[i] == '0' ? '~' : '/';
    }
    if (const auto* list = schema->array()) {
      std::size_t index = 0;
      const auto result = std::from_chars(name.data(), name.data() + name.size(), index);
      schema = result.ec == std::errc{} && result.ptr == name.data() + name.size() && index < list->size() &&
               (name.size() == 1 || name.front() != '0') ? &(*list)[index] : nullptr;
    } else {
      schema = (*schema)[name];
    }
    if (slash == ref.npos) break;
    ref.remove_prefix(slash);
  }
  return schema;
}

class Validator {
 public:
  explicit Validator(const Json& schema) : root_(schema) {}

  Result apply(const Json& value, const Json& schema, std::string_view pointer = {}, unsigned depth = 0) {
    const auto invalid = [&](std::string message) { return fail(value.source, pointer, std::move(message), true); };
    const auto reject = [&](std::string message) { return fail(value.source, pointer, std::move(message)); };
    if (depth > 256) return invalid("schema evaluation exceeded its nesting limit");
    if (const auto* b = schema.boolean()) return *b ? Result{} : reject("this value is forbidden");
    if (!schema.object()) return invalid("a schema must be an object or boolean");

    constexpr std::string_view keywords[]{
        "$schema", "$ref", "$defs", "$comment", "title", "description", "examples", "default",
        "type", "const", "enum", "properties", "required", "additionalProperties", "propertyNames",
        "patternProperties", "dependentRequired", "dependentSchemas",
        "items", "prefixItems", "minItems", "maxItems", "uniqueItems", "contains", "minContains", "maxContains",
        "minimum", "maximum", "exclusiveMinimum", "exclusiveMaximum", "multipleOf",
        "minLength", "maxLength", "pattern", "minProperties", "maxProperties",
        "allOf", "anyOf", "oneOf", "not", "if", "then", "else"};
    for (const auto& [name, parameter] : *schema.object()) {
      (void)parameter;
      if (!std::ranges::contains(keywords, name)) return invalid(std::format("unsupported schema keyword '{}'", name));
    }
    if (const auto* dialect = schema["$schema"]; dialect &&
        (!dialect->string() || *dialect->string() != "https://json-schema.org/draft/2020-12/schema"))
      return invalid("expected the JSON Schema Draft 2020-12 dialect");
    if (const auto* ref = schema["$ref"]) {
      const auto* other = ref->string() ? local_ref(root_, *ref->string()) : nullptr;
      if (!other) return invalid("expected a resolvable local $ref");
      if (auto ok = apply(value, *other, pointer, depth + 1); !ok) return ok;
    }
    if (const auto* type = schema["type"]) {
      const auto valid_type = [](const Json& item) {
        const auto* name = item.string();
        return name && std::ranges::contains(types, *name);
      };
      if (const auto* names = type->array()) {
        if (names->empty() || !std::ranges::all_of(*names, valid_type))
          return invalid("type must list valid JSON type names");
        if (!std::ranges::any_of(*names, [&](const Json& item) { return is_type(value, *item.string()); }))
          return reject(std::format("expected one of {}, found {}", dump(*type), type_of(value)));
      } else {
        if (!valid_type(*type)) return invalid("expected a supported JSON type name");
        if (!is_type(value, *type->string()))
          return reject(std::format("expected {}, found {}", *type->string(), type_of(value)));
      }
    }
    if (const auto* constant = schema["const"]; constant && !equal(value, *constant))
      return reject(std::format("expected {}", dump(*constant)));
    if (const auto* choices = schema["enum"]) {
      if (!choices->array()) return invalid("enum must be an array");
      if (!std::ranges::any_of(*choices->array(), [&](const Json& option) { return equal(option, value); })) {
        if (choices->array()->size() <= 8) return reject(std::format("expected one of {}", dump(*choices)));
        return reject(std::format("value {} is outside the allowed list", dump(value)));
      }
    }
    for (auto keyword : {"allOf", "anyOf", "oneOf"}) {
      const auto* alternatives = schema[keyword];
      if (!alternatives) continue;
      const auto* entries = alternatives->array();
      if (!entries || entries->empty()) return invalid(std::format("{} must be a nonempty array", keyword));
      const std::string_view mode = keyword;
      std::size_t matches = 0;
      for (const auto& subschema : *entries) {
        auto ok = apply(value, subschema, pointer, depth + 1);
        if (!ok && (ok.error().invalid_schema || mode == "allOf")) return ok;
        if (ok) ++matches;
      }
      if (mode == "oneOf" && matches != 1)
        return reject(std::format("expected exactly one matching alternative, found {}", matches));
      if (mode == "anyOf" && matches == 0) return reject("expected at least one matching alternative");
    }
    if (const auto* exclusion = schema["not"]) {
      auto match = apply(value, *exclusion, pointer, depth + 1);
      if (!match && match.error().invalid_schema) return match;
      if (match) return reject("this value matches an excluded schema");
    }
    if (const auto* condition = schema["if"]) {
      const auto verdict = apply(value, *condition, pointer, depth + 1);
      if (!verdict && verdict.error().invalid_schema) return verdict;
      if (const auto* branch = schema[verdict ? "then" : "else"])
        if (auto ok = apply(value, *branch, pointer, depth + 1); !ok) return ok;
    }
    if (value.object()) return object(value, schema, pointer, depth);
    if (value.array()) return array(value, schema, pointer, depth);
    if (const auto* text = value.string()) {
      // Strict JSON supplies UTF-8. Count code points for length constraints.
      const auto length = std::ranges::count_if(*text, [](unsigned char c) { return (c & 0xc0) != 0x80; });
      if (auto ok = bounds(value, schema, pointer, length, "minLength", "maxLength", "characters", true); !ok)
        return ok;
      if (const auto* pattern = schema["pattern"]) {
        if (!pattern->string()) return invalid("pattern must be a string");
        const auto matched = pattern_matches(*text, *pattern->string());
        if (!matched) return invalid(std::format("invalid ECMAScript regular expression '{}'", *pattern->string()));
        if (!*matched) return reject(std::format("expected a string matching '{}'", *pattern->string()));
      }
    } else if (const auto* number = value.number()) {
      if (auto ok = bounds(value, schema, pointer, *number, "minimum", "maximum", "as a value", false); !ok)
        return ok;
      for (std::string_view keyword : {"exclusiveMinimum", "exclusiveMaximum"}) {
        const auto* limit = schema[keyword];
        if (!limit) continue;
        if (!limit->number()) return invalid(std::format("{} must be a number", keyword));
        const bool lower = keyword == "exclusiveMinimum";
        if (lower ? *number <= *limit->number() : *number >= *limit->number())
          return reject(std::format("expected a number {} than {}", lower ? "greater" : "less", *limit->number()));
      }
      if (const auto* divisor = schema["multipleOf"]) {
        if (!divisor->number() || !std::isfinite(*divisor->number()) || *divisor->number() <= 0)
          return invalid("multipleOf must be a positive finite number");
        if (!std::isfinite(*number)) return reject("expected a finite number");
        if (!multiple_of(*number, *divisor->number()))
          return reject(std::format("expected a multiple of {}", *divisor->number()));
      }
    }
    return {};
  }

 private:
  std::optional<bool> pattern_matches(const std::string& text, const std::string& pattern) {
    try {
      const auto [it, fresh] = patterns_.try_emplace(pattern, pattern);
      (void)fresh;
      return std::regex_search(text, it->second);
    } catch (const std::regex_error&) {
      return std::nullopt;
    }
  }

  static Result fail(ByteRange range, std::string_view pointer, std::string message, bool schema = false) {
    return std::unexpected(SchemaError{schema, std::string(pointer), range, std::move(message)});
  }

  static Result bounds(const Json& value, const Json& schema, std::string_view pointer, double count,
                       std::string_view min, std::string_view max, std::string_view unit, bool length) {
    for (auto keyword : {min, max}) {
      const auto* limit = schema[keyword];
      if (!limit) continue;
      const auto* n = limit->number();
      if (!n || (length && (*n < 0 || std::floor(*n) != *n)))
        return fail(value.source, pointer, std::format("invalid {} constraint", keyword), true);
      if (keyword == min ? count < *n : count > *n)
        return fail(value.source, pointer,
                    std::format("expected {} {} {}", keyword == min ? "at least" : "at most", *n, unit));
    }
    return {};
  }

  Result object(const Json& value, const Json& schema, std::string_view pointer, unsigned depth) {
    if (auto ok = bounds(value, schema, pointer, value.object()->size(),
                         "minProperties", "maxProperties", "members", true); !ok)
      return ok;
    if (const auto* required = schema["required"]) {
      if (!required->array()) return fail(value.source, pointer, "required must be an array", true);
      for (const auto& entry : *required->array()) {
        if (!entry.string()) return fail(value.source, pointer, "required expects member names", true);
        if (!value[*entry.string()]) return fail(value.source, pointer,
                                                std::format("missing required member '{}'", *entry.string()));
      }
    }
    const auto* dependent_required = schema["dependentRequired"];
    if (dependent_required && !dependent_required->object())
      return fail(value.source, pointer, "dependentRequired must be an object", true);
    if (dependent_required)
      for (const auto& [trigger, names] : *dependent_required->object()) {
        if (!value[trigger]) continue;
        if (!names.array()) return fail(value.source, pointer, "dependentRequired expects arrays of member names", true);
        for (const auto& name : *names.array()) {
          if (!name.string()) return fail(value.source, pointer, "dependentRequired expects member names", true);
          if (!value[*name.string()])
            return fail(value.source, pointer, std::format("member '{}' requires member '{}'", trigger, *name.string()));
        }
      }
    const auto* dependent_schemas = schema["dependentSchemas"];
    if (dependent_schemas && !dependent_schemas->object())
      return fail(value.source, pointer, "dependentSchemas must be an object", true);
    if (dependent_schemas)
      for (const auto& [trigger, rule] : *dependent_schemas->object())
        if (value[trigger])
          if (auto ok = apply(value, rule, pointer, depth + 1); !ok) return ok;

    const auto* properties = schema["properties"];
    const auto* patterns = schema["patternProperties"];
    if (properties && !properties->object()) return fail(value.source, pointer, "properties must be an object", true);
    if (patterns && !patterns->object()) return fail(value.source, pointer, "patternProperties must be an object", true);
    const auto* property_names = schema["propertyNames"];
    const auto* additional = schema["additionalProperties"];
    for (const auto& [name, item] : *value.object()) {
      const auto path = child(pointer, name);
      if (property_names) {
        Json key(name);
        key.source = item.property;
        if (auto ok = apply(key, *property_names, path, depth + 1); !ok) return ok;
      }
      const auto* rule = properties ? (*properties)[name] : nullptr;
      bool matched = rule != nullptr;
      if (rule)
        if (auto ok = apply(item, *rule, path, depth + 1); !ok) return ok;
      if (patterns)
        for (const auto& [pattern, pattern_rule] : *patterns->object()) {
          const auto hit = pattern_matches(name, pattern);
          if (!hit) return fail(item.property, path, std::format("invalid ECMAScript regular expression '{}'", pattern), true);
          if (!*hit) continue;
          matched = true;
          if (auto ok = apply(item, pattern_rule, path, depth + 1); !ok) return ok;
        }
      if (!matched && additional) {
        if (additional->boolean() && !*additional->boolean())
          return fail(item.property, path, std::format("unknown member '{}'", name));
        if (auto ok = apply(item, *additional, path, depth + 1); !ok) return ok;
      }
    }
    return {};
  }

  Result array(const Json& value, const Json& schema, std::string_view pointer, unsigned depth) {
    const auto& list = *value.array();
    if (auto ok = bounds(value, schema, pointer, list.size(), "minItems", "maxItems", "items", true); !ok) return ok;
    const auto* prefix = schema["prefixItems"];
    if (prefix && !prefix->array()) return fail(value.source, pointer, "prefixItems must be an array", true);
    const auto* unique = schema["uniqueItems"];
    if (unique && !unique->boolean()) return fail(value.source, pointer, "uniqueItems must be a boolean", true);
    const auto* contains = schema["contains"];
    std::size_t matches = 0;
    for (std::size_t i = 0; i < list.size(); ++i) {
      const auto path = child(pointer, std::to_string(i));
      const auto* item = prefix && i < prefix->array()->size() ? &(*prefix->array())[i] : schema["items"];
      if (item)
        if (auto ok = apply(list[i], *item, path, depth + 1); !ok) return ok;
      if (contains) {
        auto match = apply(list[i], *contains, path, depth + 1);
        if (!match && match.error().invalid_schema) return match;
        if (match) ++matches;
      }
      if (unique && *unique->boolean())
        for (std::size_t j = 0; j < i; ++j)
          if (equal(list[i], list[j])) return fail(list[i].source, path, std::format("duplicates item {}", j));
    }
    if (contains) {
      if (!schema["minContains"] && matches == 0)
        return fail(value.source, pointer, "expected at least one item matching contains");
      return bounds(value, schema, pointer, matches, "minContains", "maxContains", "items matching contains", true);
    }
    return {};
  }

  const Json& root_;
  std::map<std::string, std::regex> patterns_;
};

}  // namespace

std::expected<void, SchemaError> validate(const Json& instance, const Json& schema) {
  return Validator(schema).apply(instance, schema);
}

}  // namespace ycxx::json
