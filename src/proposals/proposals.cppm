// Proposals ycxx implements ahead of their adoption into the working draft, each enabled by
// `-fproposal=<name>` (docs/design/p2688-match.md). An implemented proposal is a source-to-source
// lowering into C++26 plus a support header. The compiler applies the lowering to each file's text
// before preprocessing; `ycxx rewrite` writes it back as source code.
export module ycxx.proposals;

import std;

export namespace ycxx::proposals {

// The proposals, by their paper numbers and revisions. The command-line names are the
// enumerators' identifiers.
enum class proposal : std::uint8_t {
  // P2688R6, "Pattern Matching with `match` and `case`" (2026-09-22): match selections,
  // single-pattern tests and pattern conditions.
  p2688r6,
};

std::optional<proposal> proposal_named(std::string_view name);
std::string_view name_of(proposal p);
// Every proposal's name, in order.
std::vector<std::string_view> proposal_names();

// A set of proposals.
struct Set {
  std::uint32_t bits = 0;
  constexpr bool has(proposal p) const { return (bits >> std::to_underlying(p)) & 1u; }
  constexpr void add(proposal p) { bits |= 1u << std::to_underlying(p); }
  constexpr bool empty() const { return bits == 0; }
  constexpr bool operator==(const Set&) const = default;
};

// Adds the comma-separated proposals of `-fproposal=<list>` to `into`.
std::expected<Set, std::string> parse_list(std::string_view list, Set into);
// The value of `-fproposal=` that selects `s`, or empty.
std::string to_list(Set s);

// How rewritten text is used: `compile` feeds the compiler, `source` is code for people to
// keep. `options_for` gives each mode's defaults.
enum class mode : std::uint8_t { compile, source };

struct Options {
  mode how = mode::compile;
  // Keep every original line on its line: a lowering that needs more lines is followed by a
  // `#line` directive, and a construct that cannot be lowered gets an `#error` on its line.
  bool keep_lines = true;
  // `#line` directives name this file; empty: they name no file.
  std::string path;
  // A failed static check says why in its `static_assert` message, which needs C++26's
  // user-generated messages ([dcl.pre]/12).
  bool check_messages = false;
  // Insert `#include <ycxx/proposals/p2688.hpp>` into a file that needed the support header.
  bool include_support = true;
  // Keep each rewritten construct's original text in a comment before its lowering, between
  // markers that `restore` reads: `/*<p2688r6>original</p2688r6>*/ lowered /*</p2688r6>*/`.
  bool keep_original = false;
};

constexpr Options options_for(mode how) {
  Options o;
  o.how = how;
  o.keep_lines = how == mode::compile;
  o.check_messages = how == mode::source;
  o.keep_original = how == mode::source;
  return o;
}

struct Diagnostic {
  std::uint32_t offset = 0;  // a byte offset into the original text
  std::uint32_t line = 0;    // 1-based
  std::uint32_t column = 0;  // 1-based, in bytes
  std::string message;
};

struct Result {
  std::string text;
  bool changed = false;
  std::vector<Diagnostic> diagnostics;
};

// The support header the lowering of P2688R6 includes, as `#include <...>` names it.
inline constexpr std::string_view p2688_support_header = "ycxx/proposals/p2688.hpp";

// Rewrites `text` with the lowering of every proposal in `proposals`. Text that uses none of
// them comes back unchanged.
Result rewrite(std::string_view text, Set proposals, const Options& options = {});

// The P2688R6 lowering by itself.
Result rewrite_p2688(std::string_view text, const Options& options);

// Undoes a `source` rewrite that kept the originals: each marked construct becomes its original
// text again, and the support include and `alternative_traits` spellings return to what they
// were. Text without markers comes back unchanged.
Result restore(std::string_view text);

}  // namespace ycxx::proposals
