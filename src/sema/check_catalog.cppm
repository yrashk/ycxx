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

enum class UnavailableCheckReason : std::uint8_t { manual_review, unsupported };

struct UnavailableCheck {
  UnavailableCheckReason reason;
  std::size_t begin;
  std::size_t end;
};

struct CatalogEntry {
  SourceCheck check;
  std::optional<UnavailableCheck> unavailable = std::nullopt;
};

struct CatalogError {
  std::size_t begin;
  std::size_t end;
  std::string pointer;
  std::string message;
};

std::expected<std::vector<CatalogEntry>, CatalogError> parse_catalog(std::string_view text);

}  // namespace ycxx::sema::query
