module ycxx.json;

import std;
import ycxx.lex;

namespace ycxx::json {

namespace {

class Parser {
public:
  Parser(std::string_view s, bool strict) : s_(s), strict_(strict) {}

  std::expected<Json, ParseError> document() {
    for (std::size_t offset = 0; offset < s_.size();) {
      const auto decoded = lex::unicode::decode_utf8(s_.substr(offset));
      if (!decoded) return std::unexpected(ParseError{{offset, offset + 1}, "invalid UTF-8 byte"});
      offset += decoded->length;
    }
    auto v = value(0);
    if (!v) return v;
    ws();
    if (i_ != s_.size()) return std::unexpected(err("trailing characters"));
    return v;
  }

private:
  ParseError err(std::string_view what) const {
    return {{i_, std::min(i_ + 1, s_.size())}, std::string(what)};
  }
  void ws() {
    while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
  }
  bool eat(std::string_view word) {
    if (s_.substr(i_, word.size()) != word) return false;
    i_ += word.size();
    return true;
  }

  std::expected<Json, ParseError> value(int depth) {
    if (depth > 128) return std::unexpected(err("nested too deeply"));
    ws();
    const auto begin = i_;
    auto parsed = token(depth);
    if (parsed && strict_) parsed->source = {begin, i_};
    return parsed;
  }

  std::expected<Json, ParseError> token(int depth) {
    if (i_ >= s_.size()) return std::unexpected(err("unexpected end"));
    const char c = s_[i_];
    if (c == '{') return object(depth);
    if (c == '[') return array(depth);
    if (c == '"') {
      auto s = string();
      if (!s) return std::unexpected(s.error());
      return Json(std::move(*s));
    }
    if (eat("true")) return Json(true);
    if (eat("false")) return Json(false);
    if (eat("null")) return Json(nullptr);
    if (c != '-' && !(c >= '0' && c <= '9'))
      return std::unexpected(err("expected a JSON value"));
    return number();
  }

  std::expected<Json, ParseError> number() {
    const std::size_t start = i_;
    if (i_ < s_.size() && s_[i_] == '-') ++i_;
    while (i_ < s_.size() && ((s_[i_] >= '0' && s_[i_] <= '9') || s_[i_] == '.' || s_[i_] == 'e' ||
                              s_[i_] == 'E' || s_[i_] == '+' || s_[i_] == '-')) {
      ++i_;
    }
    if (!valid_number(s_.substr(start, i_ - start)))
      return std::unexpected(ParseError{{start, std::max(start + 1, i_)}, "invalid JSON number"});
    double d = 0;
    const auto r = std::from_chars(s_.data() + start, s_.data() + i_, d);
    if (i_ == start || r.ec != std::errc{} || r.ptr != s_.data() + i_) return std::unexpected(err("bad number"));
    return Json(d);
  }

  static bool valid_number(std::string_view s) {
    const auto digits = [&](std::size_t& i) {
      const auto start = i;
      while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
      return i != start;
    };
    std::size_t i = s.starts_with('-') ? 1 : 0;
    if (i < s.size() && s[i] == '0') ++i;
    else if (!digits(i)) return false;
    if (i < s.size() && s[i] == '.') {
      ++i;
      if (!digits(i)) return false;
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
      ++i;
      if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
      if (!digits(i)) return false;
    }
    return i == s.size();
  }

  std::optional<std::uint32_t> hex4() {
    if (i_ + 4 > s_.size()) return std::nullopt;
    std::uint32_t v = 0;
    const auto r = std::from_chars(s_.data() + i_, s_.data() + i_ + 4, v, 16);
    if (r.ec != std::errc{} || r.ptr != s_.data() + i_ + 4) return std::nullopt;
    i_ += 4;
    return v;
  }

  std::expected<std::string, ParseError> string() {
    ++i_;  // "
    std::string out;
    while (i_ < s_.size()) {
      const char c = s_[i_++];
      if (c == '"') return out;
      if (static_cast<unsigned char>(c) < 0x20) return std::unexpected(err("control character in a string"));
      if (c != '\\') {
        out += c;
        continue;
      }
      if (i_ >= s_.size()) break;
      const char e = s_[i_++];
      switch (e) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          auto cp = hex4();
          if (!cp) return std::unexpected(err("bad \\u escape"));
          if (*cp >= 0xd800 && *cp < 0xdc00) {  // a surrogate pair
            if (!eat("\\u")) return std::unexpected(err("lone surrogate"));
            auto lo = hex4();
            if (!lo || *lo < 0xdc00 || *lo >= 0xe000) return std::unexpected(err("bad surrogate pair"));
            *cp = 0x10000 + ((*cp - 0xd800) << 10) + (*lo - 0xdc00);
          }
          if (*cp >= 0xdc00 && *cp < 0xe000) return std::unexpected(err("lone surrogate"));
          lex::unicode::append_utf8(out, *cp);
          break;
        }
        default: return std::unexpected(err("bad escape"));
      }
    }
    return std::unexpected(err("unterminated string"));
  }

  std::expected<Json, ParseError> array(int depth) {
    ++i_;  // [
    Array out;
    ws();
    if (i_ < s_.size() && s_[i_] == ']') {
      ++i_;
      return Json(std::move(out));
    }
    while (true) {
      auto v = value(depth + 1);
      if (!v) return v;
      out.push_back(std::move(*v));
      ws();
      if (i_ < s_.size() && s_[i_] == ',') {
        ++i_;
        continue;
      }
      if (i_ < s_.size() && s_[i_] == ']') {
        ++i_;
        return Json(std::move(out));
      }
      return std::unexpected(err("expected , or ]"));
    }
  }

  std::expected<Json, ParseError> object(int depth) {
    ++i_;  // {
    Object out;
    std::set<std::string> names;
    ws();
    if (i_ < s_.size() && s_[i_] == '}') {
      ++i_;
      return Json(std::move(out));
    }
    while (true) {
      ws();
      if (i_ >= s_.size() || s_[i_] != '"') return std::unexpected(err("expected a member name"));
      const auto key_begin = i_;
      auto k = string();
      if (!k) return std::unexpected(k.error());
      const ByteRange property{key_begin, i_};
      if (strict_ && !names.insert(*k).second)
        return std::unexpected(ParseError{property, std::format("duplicate member name '{}'", *k)});
      ws();
      if (i_ >= s_.size() || s_[i_] != ':') return std::unexpected(err("expected :"));
      ++i_;
      auto v = value(depth + 1);
      if (!v) return v;
      if (strict_) v->property = property;
      out.emplace_back(std::move(*k), std::move(*v));
      ws();
      if (i_ < s_.size() && s_[i_] == ',') {
        ++i_;
        continue;
      }
      if (i_ < s_.size() && s_[i_] == '}') {
        ++i_;
        return Json(std::move(out));
      }
      return std::unexpected(err("expected , or }"));
    }
  }

  std::string_view s_;
  std::size_t i_ = 0;
  bool strict_;
};

void dump_string(std::string& out, std::string_view s) {
  out += '"';
  for (const char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (static_cast<unsigned char>(c) < 0x20) out += std::format("\\u{:04x}", static_cast<unsigned>(static_cast<unsigned char>(c)));
        else out += c;
    }
  }
  out += '"';
}

void dump_into(std::string& out, const Json& j) {
  std::visit(
      [&](const auto& x) {
        using X = std::remove_cvref_t<decltype(x)>;
        if constexpr (std::is_same_v<X, std::nullptr_t>) {
          out += "null";
        } else if constexpr (std::is_same_v<X, bool>) {
          out += x ? "true" : "false";
        } else if constexpr (std::is_same_v<X, double>) {
          if (x == std::floor(x) && std::abs(x) < 1e15) out += std::format("{}", static_cast<std::int64_t>(x));
          else out += std::format("{}", x);
        } else if constexpr (std::is_same_v<X, std::string>) {
          dump_string(out, x);
        } else if constexpr (std::is_same_v<X, Array>) {
          out += '[';
          for (std::size_t i = 0; i < x.size(); ++i) {
            if (i) out += ',';
            dump_into(out, x[i]);
          }
          out += ']';
        } else {
          out += '{';
          for (std::size_t i = 0; i < x.size(); ++i) {
            if (i) out += ',';
            dump_string(out, x[i].first);
            out += ':';
            dump_into(out, x[i].second);
          }
          out += '}';
        }
      },
      j.v);
}

}  // namespace

std::expected<Json, std::string> parse(std::string_view text) {
  auto parsed = Parser(text, false).document();
  if (!parsed) return std::unexpected(std::format("JSON: {} at offset {}", parsed.error().message, parsed.error().range.begin));
  return std::move(*parsed);
}

std::expected<Json, ParseError> parse_strict(std::string_view text) { return Parser(text, true).document(); }

void canonicalize(Json& j) {
  if (auto* object = std::get_if<Object>(&j.v)) {
    std::ranges::sort(*object, {}, &Object::value_type::first);
    for (auto& [key, value] : *object) canonicalize(value);
  } else if (auto* array = std::get_if<Array>(&j.v)) {
    for (auto& value : *array) canonicalize(value);
  }
}

std::string dump(const Json& j) {
  std::string out;
  dump_into(out, j);
  return out;
}

}  // namespace ycxx::json
