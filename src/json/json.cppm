// JSON values, parsing, rendering and a reflection codec shared by compiler clients.
export module ycxx.json;

import std;

export namespace ycxx::json {

struct ByteRange {
  std::size_t begin = 0;
  std::size_t end = 0;
};
struct ParseError {
  ByteRange range;
  std::string message;
};

struct Json;
using Object = std::vector<std::pair<std::string, Json>>;  // in insertion order
using Array = std::vector<Json>;

struct Json {
  std::variant<std::nullptr_t, bool, double, std::string, Array, Object> v{nullptr};
  ByteRange source{};
  ByteRange property{};

  Json() = default;
  Json(std::nullptr_t) {}
  Json(bool b) : v(b) {}
  Json(double d) : v(d) {}
  template <std::integral I>
    requires (!std::same_as<I, bool>)
  Json(I i) : v(static_cast<double>(i)) {}
  Json(std::string s) : v(std::move(s)) {}
  Json(const char* s) : v(std::string(s)) {}
  Json(Array a) : v(std::move(a)) {}
  Json(Object o) : v(std::move(o)) {}

  bool is_null() const { return std::holds_alternative<std::nullptr_t>(v); }
  const std::string* string() const { return std::get_if<std::string>(&v); }
  const double* number() const { return std::get_if<double>(&v); }
  const bool* boolean() const { return std::get_if<bool>(&v); }
  const Array* array() const { return std::get_if<Array>(&v); }
  const Object* object() const { return std::get_if<Object>(&v); }
  // A member of an object, or null.
  const Json* operator[](std::string_view key) const {
    if (const Object* o = object()) {
      for (const auto& [k, val] : *o) {
        if (k == key) return &val;
      }
    }
    return nullptr;
  }
};

std::expected<Json, std::string> parse(std::string_view text);
std::expected<Json, ParseError> parse_strict(std::string_view text);
std::string dump(const Json& j);
// Sort object properties recursively, keeping array order.
void canonicalize(Json& j);

// The codec.
template <class T>
Json to_json(const T& v);
template <class T>
std::expected<T, std::string> from_json(const Json& j);

}  // namespace ycxx::json

namespace ycxx::json {

// For the codec's templates, which importers instantiate: not TU-local.
namespace codec {
template <class T>
constexpr bool is_optional = false;
template <class T>
constexpr bool is_optional<std::optional<T>> = true;
template <class T>
constexpr bool is_vector = false;
template <class T>
constexpr bool is_vector<std::vector<T>> = true;

template <class T>
consteval auto fields() {
  return std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
}
}  // namespace codec

template <class T>
Json to_json(const T& v) {
  if constexpr (std::is_same_v<T, Json>) {
    return v;
  } else if constexpr (std::is_same_v<T, bool> || std::is_same_v<T, std::string>) {
    return Json(v);
  } else if constexpr (std::is_integral_v<T> || std::is_floating_point_v<T>) {
    return Json(static_cast<double>(v));
  } else if constexpr (codec::is_optional<T>) {
    return v ? to_json(*v) : Json(nullptr);
  } else if constexpr (codec::is_vector<T>) {
    Array a;
    for (const auto& x : v) a.push_back(to_json(x));
    return Json(std::move(a));
  } else {
    static_assert(std::is_aggregate_v<T>, "an LSP message is an aggregate");
    Object o;
    template for (constexpr auto m : codec::fields<T>()) {
      const auto& member = v.[:m:];
      if constexpr (codec::is_optional<std::remove_cvref_t<decltype(member)>>) {
        if (!member) continue;
      }
      o.emplace_back(std::string(std::meta::identifier_of(m)), to_json(member));
    }
    return Json(std::move(o));
  }
}

template <class T>
std::expected<T, std::string> from_json(const Json& j) {
  if constexpr (std::is_same_v<T, Json>) {
    return j;
  } else if constexpr (std::is_same_v<T, bool>) {
    if (const bool* b = j.boolean()) return *b;
    return std::unexpected("expected a boolean");
  } else if constexpr (std::is_same_v<T, std::string>) {
    if (const std::string* s = j.string()) return *s;
    return std::unexpected("expected a string");
  } else if constexpr (std::is_integral_v<T>) {
    const double* d = j.number();
    // The bounds are exact doubles: `max()` would round up to 2^digits, which does not fit.
    if (!d || *d != std::floor(*d) || *d < static_cast<double>(std::numeric_limits<T>::min()) ||
        *d >= std::ldexp(1.0, std::numeric_limits<T>::digits)) {
      return std::unexpected("expected an integer in range");
    }
    return static_cast<T>(*d);
  } else if constexpr (codec::is_optional<T>) {
    if (j.is_null()) return T{};
    auto inner = from_json<typename T::value_type>(j);
    if (!inner) return std::unexpected(inner.error());
    return T(std::move(*inner));
  } else if constexpr (codec::is_vector<T>) {
    const Array* a = j.array();
    if (!a) return std::unexpected("expected an array");
    T out;
    for (const Json& x : *a) {
      auto e = from_json<typename T::value_type>(x);
      if (!e) return std::unexpected(e.error());
      out.push_back(std::move(*e));
    }
    return out;
  } else {
    static_assert(std::is_aggregate_v<T>, "an LSP message is an aggregate");
    if (!j.object()) return std::unexpected("expected an object");
    T out{};
    std::string error;
    template for (constexpr auto m : codec::fields<T>()) {
      using M = std::remove_cvref_t<decltype(out.[:m:])>;
      if (error.empty()) {
        const Json* field = j[std::meta::identifier_of(m)];
        if (!field) {
          if constexpr (!codec::is_optional<M>) error = std::format("missing member {}", std::meta::identifier_of(m));
        } else if (auto e = from_json<M>(*field)) {
          out.[:m:] = std::move(*e);
        } else {
          error = std::format("{}: {}", std::meta::identifier_of(m), e.error());
        }
      }
    }
    if (!error.empty()) return std::unexpected(error);
    return out;
  }
}

}  // namespace ycxx::json
