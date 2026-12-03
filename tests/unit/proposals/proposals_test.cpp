// ycxx.proposals: `-fproposal=` lists, and properties of the P2688R6 rewriter that the language
// tests in tests/own/p2688 do not show: text without constructs is untouched, compile mode keeps
// every line, errors are reported in each mode, and `restore` undoes a source rewrite.
import std;
import ycxx.proposals;
import ycxx.unit;

using namespace ycxx::proposals;
using ycxx::unit::check;

namespace {

std::size_t lines(std::string_view s) { return static_cast<std::size_t>(std::ranges::count(s, '\n')); }

// The line on which `needle` appears, from 1.
std::size_t line_of(std::string_view s, std::string_view needle) {
  const auto at = s.find(needle);
  return at == std::string_view::npos ? 0 : lines(s.substr(0, at)) + 1;
}

constexpr std::string_view sample = R"(// a header comment
#include <utility>

enum class Coin { Penny, Nickel };

int cents(Coin coin) {
  int n = 0;
  match (coin) {
    case Coin::Penny or
         Coin::Nickel => n = 1;
  }
  if (case int v = n && v > 0) n = v;
  return match (n) {
    case 1 => marker_one;
    case int other => other;
  };
}
)";

}  // namespace

int main() {
  // Proposal lists.
  {
    auto set = parse_list("p2688r6", {});
    check(set && set->has(proposal::p2688r6), "p2688r6 is known");
    check(parse_list("P2688R6,p2688r6", {}).has_value(), "names ignore case and may repeat");
    check(!parse_list("p9999r0", {}), "an unknown proposal is an error");
    check(!parse_list("", {}), "an empty list is an error");
    check(to_list(*set) == "p2688r6", "to_list names the set");
    check(std::ranges::contains(proposal_names(), std::string_view("p2688r6")), "proposal_names lists p2688r6");
  }
  Set p2688;
  p2688.add(proposal::p2688r6);

  // Text without constructs is left alone, in every mode.
  {
    constexpr std::string_view plain = "int match(int);\nint f() { return match(3); }\nstruct S { int case_; };\n";
    for (mode how : {mode::compile, mode::source}) {
      const Result r = rewrite(plain, p2688, options_for(how));
      check(!r.changed && r.text == plain && r.diagnostics.empty(), "a call to a function named match is not a match");
    }
    check(!rewrite(sample, Set{}).changed, "no proposals, no rewriting");
  }

  // Compile mode keeps every line where it was.
  {
    Options options = options_for(mode::compile);
    const Result r = rewrite(sample, p2688, options);
    check(r.changed && r.diagnostics.empty(), "the sample is rewritten");
    check(lines(r.text) == lines(sample), "compile mode keeps the number of lines");
    check(line_of(r.text, "marker_one") == line_of(sample, "marker_one"), "a handler stays on its line");
    check(line_of(r.text, "return match") == 0 && line_of(r.text, "case int v") == 0, "no construct is left");
    check(line_of(r.text, "#include <ycxx/proposals/p2688.hpp>") == 1, "the include takes over a comment line");
  }

  // Source mode keeps the original in a comment, and restore undoes the rewrite exactly.
  {
    const Result r = rewrite(sample, p2688, options_for(mode::source));
    check(r.changed && r.text.contains("/*<p2688r6>match (coin) {"), "the original is kept before its lowering");
    check(r.text.contains("#include <utility>\n#include <ycxx/proposals/p2688.hpp>"), "the include follows the includes");
    const Result back = restore(r.text);
    check(back.changed && back.text == sample, "restore gives back the original text");
    check(!restore(sample).changed, "restoring text that was not rewritten changes nothing");
    Options bare = options_for(mode::source);
    bare.keep_original = false;
    check(!rewrite(sample, p2688, bare).text.contains("<p2688r6>"), "--no-original leaves the originals out");
  }

  // A construct that cannot be parsed is reported, and kept as written.
  {
    constexpr std::string_view bad = "// x\nvoid f(int x) {\n  match (x) {\n    case 1 ;\n  }\n}\n";
    const Result source = rewrite(bad, p2688, options_for(mode::source));
    check(source.diagnostics.size() == 1 && source.diagnostics[0].line == 4, "source mode reports the error's line");
    const Result compile = rewrite(bad, p2688, options_for(mode::compile));
    check(compile.text.contains("#error P2688R6:") && compile.text.contains("#line 4"), "compile mode emits #error on the line");
  }
  return ycxx::unit::result("proposals");
}
