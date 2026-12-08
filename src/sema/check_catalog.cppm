export module ycxx.sema.check_catalog;

import std;

export namespace ycxx::sema::query {

enum class CheckLevel : std::uint8_t { off, warning, error };

struct SourceCheck {
  std::string id;
  std::string message;
  std::string query;
  CheckLevel level = CheckLevel::off;
  bool operator==(const SourceCheck&) const = default;
};

struct CatalogError {
  std::size_t begin;
  std::size_t end;
  std::string pointer;
  std::string message;
};

std::expected<std::vector<SourceCheck>, CatalogError> parse_catalog(std::string_view text);

}  // namespace ycxx::sema::query
