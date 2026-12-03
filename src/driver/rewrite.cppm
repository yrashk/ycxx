// `ycxx rewrite`: lowers the proposals `-fproposal=` names out of source files, leaving C++26
// that any C++26 compiler accepts with ycxx's support headers on its include path
// (docs/design/p2688-match.md). The interface follows clang-format: the result goes to standard
// output, or back into the files with `-i`; `--diff` shows the change and `--check` only reports
// whether there is one.
export module ycxx.driver.rewrite;

import std;
import ycxx.ast.target;
import ycxx.pp;
import ycxx.proposals;

namespace ycxx::driver {
namespace {

void rewrite_usage(std::ostream& out) {
  std::print(out, R"usage(usage: ycxx rewrite -fproposal=<list> [options] [file...]

Rewrites sources that use proposals implemented by ycxx into C++26. The rewritten code includes
a support header; build it with `-I "$(ycxx rewrite --print-support-dir)"`, or use
--support=inline to make each file self-contained.

options:
  -fproposal=<list>   the proposals to lower, comma-separated ({})
  -i, --in-place      rewrite the files in place
  -o <file>           write the result to <file> (one input)
  --diff              print a unified diff of the changes instead of the result
  --check             print nothing; exit 1 if any file would change
  --no-original       leave out the original text of each rewritten construct (by default it is
                      kept in a comment before the rewritten code, which --restore reads)
  --restore           undo a rewrite: put each construct's original text back (no -fproposal=
                      needed)
  --keep-lines        keep each original line on its line, with #line directives where the
                      rewritten code needs more lines (for diagnostics and debuggers)
  --support=include   add `#include <{}>` to each changed file (default)
  --support=inline    paste the support header into each changed file instead
  --print-support-dir print the directory that holds the support headers, and exit
  -h, --help          print this help

Without files, standard input is read and the result written to standard output. A construct
that cannot be rewritten is reported as file:line:column: error: ... and left as it was.
Exit status: 0 on success, 1 on an error or (with --check) a change, 2 on a usage error.
)usage",
             [] {
               std::string names;
               for (auto n : proposals::proposal_names()) names += (names.empty() ? "" : ", ") + std::string(n);
               return names;
             }(),
             proposals::p2688_support_header);
}

std::optional<std::string> read_file(const std::string& path) {
  if (path == "-") return std::string(std::istreambuf_iterator<char>(std::cin), {});
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::string(std::istreambuf_iterator<char>(in), {});
}

bool write_file(const std::string& path, std::string_view text) {
  const std::filesystem::path target(path);
  const std::filesystem::path temp = target.parent_path() / (target.filename().generic_string<char>() + ".ycxx-rewrite.tmp");
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << text;
    if (!out) return false;
  }
  std::error_code ec;
  // Keep the original file's permissions.
  const auto perms = std::filesystem::status(target, ec).permissions();
  if (!ec) std::filesystem::permissions(temp, perms, ec);
  std::filesystem::rename(temp, target, ec);
  if (ec) std::filesystem::remove(temp, ec);
  return !ec;
}

// The directory that holds `ycxx/proposals/p2688.hpp` among ycxx's system include directories.
std::optional<std::string> support_dir() {
  for (const ast::Target* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin})
    for (const std::string& dir : pp::system_dirs(*target, {}, false)) {
      std::error_code ec;
      if (std::filesystem::is_regular_file(std::filesystem::path(dir) / proposals::p2688_support_header, ec)) return dir;
    }
  return std::nullopt;
}

std::vector<std::string_view> split_lines(std::string_view text) {
  std::vector<std::string_view> lines;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t nl = text.find('\n', at);
    if (nl == std::string_view::npos) nl = text.size() - 1;
    lines.push_back(text.substr(at, nl - at + 1));
    at = nl + 1;
  }
  return lines;
}

// A unified diff of two texts (Myers' O(ND) algorithm), with three lines of context.
std::string unified_diff(std::string_view name, std::string_view a_text, std::string_view b_text) {
  const auto a = split_lines(a_text);
  const auto b = split_lines(b_text);
  const int n = static_cast<int>(a.size());
  const int m = static_cast<int>(b.size());
  const int max = n + m;
  std::vector<std::vector<int>> trace;
  std::vector<int> v(2 * static_cast<std::size_t>(max) + 2, 0);
  const int off = max + 1;
  int found = -1;
  for (int d = 0; d <= max && found < 0; ++d) {
    trace.push_back(v);
    for (int k = -d; k <= d; k += 2) {
      int x = (k == -d || (k != d && v[k - 1 + off] < v[k + 1 + off])) ? v[k + 1 + off] : v[k - 1 + off] + 1;
      int y = x - k;
      while (x < n && y < m && a[x] == b[y]) ++x, ++y;
      v[k + off] = x;
      if (x >= n && y >= m) {
        found = d;
        break;
      }
    }
  }
  // Backtrack into an edit script: ' ' keep, '-' delete, '+' insert.
  struct Edit {
    char op;
    int ai;
    int bi;
  };
  std::vector<Edit> edits;
  int x = n, y = m;
  for (int d = found; d > 0; --d) {
    const auto& pv = trace[d];
    const int k = x - y;
    const int pk = (k == -d || (k != d && pv[k - 1 + off] < pv[k + 1 + off])) ? k + 1 : k - 1;
    const int px = pv[pk + off];
    const int py = px - pk;
    while (x > px && y > py) edits.push_back({' ', --x, --y});
    if (x == px) edits.push_back({'+', x, --y});
    else edits.push_back({'-', --x, y});
  }
  while (x > 0 && y > 0) edits.push_back({' ', --x, --y});
  std::ranges::reverse(edits);
  std::string out = std::format("--- {0}\n+++ {0}\n", name);
  const std::size_t context = 3;
  std::size_t i = 0;
  while (i < edits.size()) {
    if (edits[i].op == ' ') {
      ++i;
      continue;
    }
    std::size_t start = i >= context ? i - context : 0;
    std::size_t end = i;
    // Extend the hunk while changes are within twice the context of each other.
    for (std::size_t j = i; j < edits.size(); ++j) {
      if (edits[j].op != ' ') end = j + 1;
      else if (j - end >= 2 * context) break;
    }
    const std::size_t stop = std::min(edits.size(), end + context);
    int a_count = 0, b_count = 0;
    for (std::size_t j = start; j < stop; ++j) {
      if (edits[j].op != '+') ++a_count;
      if (edits[j].op != '-') ++b_count;
    }
    out += std::format("@@ -{},{} +{},{} @@\n", edits[start].ai + (a_count ? 1 : 0), a_count, edits[start].bi + (b_count ? 1 : 0),
                       b_count);
    for (std::size_t j = start; j < stop; ++j) {
      const std::string_view line = edits[j].op == '+' ? b[edits[j].bi] : a[edits[j].ai];
      out += edits[j].op;
      out += line;
      if (!line.ends_with('\n')) out += "\n\\ No newline at end of file\n";
    }
    i = stop;
  }
  return out;
}

}  // namespace

export int run_rewrite(std::span<const std::string_view> args) {
  proposals::Set set;
  bool in_place = false, diff = false, check = false, inline_support = false, keep_lines = false, restore = false,
       keep_original = true;
  std::optional<std::string> output;
  std::vector<std::string> files;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view a = args[i];
    if (a == "-h" || a == "--help") {
      rewrite_usage(std::cout);
      return 0;
    }
    if (a == "--print-support-dir") {
      if (auto dir = support_dir()) {
        std::println("{}", *dir);
        return 0;
      }
      std::println(std::cerr, "ycxx rewrite: cannot find the support headers");
      return 1;
    }
    if (a.starts_with("-fproposal=")) {
      auto parsed = proposals::parse_list(a.substr(11), set);
      if (!parsed) {
        std::println(std::cerr, "ycxx rewrite: {}", parsed.error());
        return 2;
      }
      set = *parsed;
    } else if (a == "-i" || a == "--in-place") in_place = true;
    else if (a == "--diff") diff = true;
    else if (a == "--keep-lines") keep_lines = true;
    else if (a == "--restore") restore = true;
    else if (a == "--no-original") keep_original = false;
    else if (a == "--check") check = true;
    else if (a == "--support=include") inline_support = false;
    else if (a == "--support=inline") inline_support = true;
    else if (a == "-o") {
      if (i + 1 == args.size()) {
        std::println(std::cerr, "ycxx rewrite: '-o' requires a file name");
        return 2;
      }
      output = std::string(args[++i]);
    } else if (a != "-" && a.starts_with("-")) {
      std::println(std::cerr, "ycxx rewrite: unknown option '{}'", a);
      rewrite_usage(std::cerr);
      return 2;
    } else files.emplace_back(a);
  }
  if (set.empty() && !restore) {
    std::println(std::cerr, "ycxx rewrite: name the proposals to lower with -fproposal=<list>");
    return 2;
  }
  if (files.empty()) files.emplace_back("-");
  if (int modes = in_place + diff + check + output.has_value(); modes > 1) {
    std::println(std::cerr, "ycxx rewrite: -i, -o, --diff and --check are exclusive");
    return 2;
  }
  if (output && files.size() != 1) {
    std::println(std::cerr, "ycxx rewrite: -o takes one input file");
    return 2;
  }
  if (files.size() > 1 && !(in_place || diff || check)) {
    std::println(std::cerr, "ycxx rewrite: with several files, use -i, --diff or --check");
    return 2;
  }
  if (in_place && std::ranges::contains(files, std::string("-"))) {
    std::println(std::cerr, "ycxx rewrite: -i cannot rewrite standard input");
    return 2;
  }
  std::string support_text;
  if (inline_support) {
    const auto dir = support_dir();
    const auto text = dir ? read_file((std::filesystem::path(*dir) / proposals::p2688_support_header).generic_string<char>()) : std::nullopt;
    if (!text) {
      std::println(std::cerr, "ycxx rewrite: cannot find the support header for --support=inline");
      return 1;
    }
    support_text = *text;
  }
  int status = 0;
  for (const std::string& file : files) {
    const auto text = read_file(file);
    if (!text) {
      std::println(std::cerr, "ycxx rewrite: cannot read '{}'", file);
      status = 1;
      continue;
    }
    proposals::Options options = proposals::options_for(proposals::mode::source);
    options.keep_lines = keep_lines;
    options.keep_original = keep_original && !keep_lines;
    if (keep_lines && file != "-") options.path = file;
    auto result = restore ? proposals::restore(*text) : proposals::rewrite(*text, set, options);
    const std::string shown = file == "-" ? "<stdin>" : file;
    for (const auto& d : result.diagnostics) {
      std::println(std::cerr, "{}:{}:{}: error: {}", shown, d.line, d.column, d.message);
      status = 1;
    }
    if (inline_support && result.changed && !restore) {
      const std::string include = std::format("#include <{}>", proposals::p2688_support_header);
      if (const std::size_t at = result.text.find(include); at != std::string::npos) {
        const std::size_t end = result.text.find('\n', at);
        result.text.replace(at, end == std::string::npos ? std::string::npos : end - at,
                            std::format("// Support code for the rewritten pattern matching (ycxx rewrite).\n{}", support_text));
      }
    }
    if (check) {
      if (result.changed) {
        std::println(std::cerr, "{}: would be rewritten", shown);
        status = 1;
      }
    } else if (diff) {
      if (result.changed) std::cout << unified_diff(shown, *text, result.text);
    } else if (in_place) {
      if (result.changed && !write_file(file, result.text)) {
        std::println(std::cerr, "ycxx rewrite: cannot write '{}'", file);
        status = 1;
      }
    } else if (output) {
      if (!write_file(*output, result.text)) {
        std::println(std::cerr, "ycxx rewrite: cannot write '{}'", *output);
        status = 1;
      }
    } else {
      std::cout << result.text;
    }
  }
  return status;
}

}  // namespace ycxx::driver
