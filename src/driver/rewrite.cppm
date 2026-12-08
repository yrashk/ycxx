// `ycxx rewrite`: lowers the proposals `-fproposal=` names out of source files, leaving C++26
// that any C++26 compiler accepts with ycxx's support headers on its include path
// (docs/design/p2688-match.md). The interface follows clang-format: the result goes to standard
// output, or back into the files with `-i`; `--diff` shows the change and `--check` only reports
// whether there is one.
module;
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
export module ycxx.driver.rewrite;

import std;
import ycxx.ast.target;
import ycxx.compile;
import ycxx.diagnostics;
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

void show_rewrite_error(const diagnostics::Message& message) {
  std::string rendered;
  diagnostics::render_diagnostic(rendered, message, "ycxx rewrite", true, false, compile::diagnostic_terminal());
  std::cerr << rendered;
}

std::string quoted_argument(std::string_view text) {
  return diagnostics::display_diagnostic_text(std::format("{:?}", text));
}

std::string io_cause(const std::error_code& error) {
  return diagnostics::display_diagnostic_text(error.message());
}

std::error_code stream_error() {
  const int saved = errno;
  return saved ? std::error_code(saved, std::generic_category()) : std::make_error_code(std::errc::io_error);
}

std::expected<std::string, std::error_code> read_stream(std::FILE* input) {
  std::array<char, 64 * 1024> buffer;
  std::string text;
  for (;;) {
    errno = 0;
    const auto count = std::fread(buffer.data(), 1, buffer.size(), input);
    if (std::ferror(input)) return std::unexpected(stream_error());
    if (count == 0) return text;
    text.append(buffer.data(), count);
  }
}

std::expected<std::string, std::error_code> read_file(const std::string& path) {
  if (path == "-") return read_stream(stdin);
  std::error_code ec;
  if (std::filesystem::is_directory(path, ec))
    return std::unexpected(std::make_error_code(std::errc::is_a_directory));
  errno = 0;
  const auto close = [](std::FILE* file) { std::fclose(file); };
  const std::unique_ptr<std::FILE, decltype(close)> in(std::fopen(path.c_str(), "rb"), close);
  if (!in) return std::unexpected(stream_error());
  return read_stream(in.get());
}

struct WriteFailure {
  std::filesystem::path path;
  std::error_code error;
  bool staging;
};

std::expected<void, WriteFailure> write_file(const std::string& path, std::string_view text) {
  const std::filesystem::path target(path);
  std::error_code metadata;
  if (std::filesystem::is_directory(std::filesystem::symlink_status(target, metadata)))
    return std::unexpected(WriteFailure{target, std::make_error_code(std::errc::is_a_directory), false});

  // Private staging keeps ordinary creation permissions and never opens another writer's file.
  auto directory = (target.parent_path() / ".ycxx-rewrite-XXXXXX").native();
  if (!::mkdtemp(directory.data()))
    return std::unexpected(WriteFailure{directory, stream_error(), true});
  const std::filesystem::path temp = std::filesystem::path(directory) / "source";
  errno = 0;
  std::ofstream out(temp, std::ios::binary);
  if (out) out << text;
  std::error_code error = out ? std::error_code{} : stream_error();
  if (out.is_open()) {
    errno = 0;
    out.close();
    if (!out && !error) error = stream_error();
  }
  if (!error) {
    // Keep the original file's permissions.
    const auto perms = std::filesystem::status(target, metadata).permissions();
    if (!metadata) std::filesystem::permissions(temp, perms, error);
  }
  const bool ready = !error;
  if (ready) std::filesystem::rename(temp, target, error);
  std::error_code ignored;
  if (error) std::filesystem::remove(temp, ignored);
  std::filesystem::remove(directory, ignored);
  if (!error) return {};
  return std::unexpected(WriteFailure{ready ? target : temp, error, !ready});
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
  const auto fail = [](std::string_view code, std::string text, int status, std::string help = {}) {
    show_rewrite_error({.offset = std::nullopt, .text = std::move(text), .where = "ycxx rewrite",
                        .code = std::string(code), .help = std::move(help)});
    return status;
  };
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
      return fail("driver.rewrite_support", "cannot find the proposal support headers", 1,
                  "use a YCXX installation that includes ycxx/proposals/p2688.hpp");
    }
    if (a.starts_with("-fproposal=")) {
      auto parsed = proposals::parse_list(a.substr(11), set);
      if (!parsed)
        return fail("driver.rewrite_proposal", diagnostics::display_diagnostic_text(parsed.error()), 2,
                    "run 'ycxx rewrite --help' for the supported proposal names");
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
      if (i + 1 == args.size())
        return fail("driver.rewrite_output_option", "'-o' requires an output file name", 2,
                    "pass an output path after '-o'");
      output = std::string(args[++i]);
    } else if (a != "-" && a.starts_with("-")) {
      fail("driver.rewrite_unknown_option", "unknown option " + quoted_argument(a), 2);
      rewrite_usage(std::cerr);
      return 2;
    } else files.emplace_back(a);
  }
  if (set.empty() && !restore)
    return fail("driver.rewrite_proposal", "no proposal was selected to rewrite", 2,
                "select a proposal with '-fproposal=p2688r6'");
  if (files.empty()) files.emplace_back("-");
  if (int modes = in_place + diff + check + output.has_value(); modes > 1)
    return fail("driver.rewrite_output_mode", "'-i', '-o', '--diff' and '--check' cannot be combined", 2,
                "choose one output mode");
  if (output && files.size() != 1)
    return fail("driver.rewrite_output_inputs", "'-o' takes one input file", 2,
                "pass one input or run a separate rewrite for each output");
  if (files.size() > 1 && !(in_place || diff || check))
    return fail("driver.rewrite_multiple_inputs", "several input files require a file-by-file output mode", 2,
                "use '-i', '--diff' or '--check'");
  if (in_place && std::ranges::contains(files, std::string("-")))
    return fail("driver.rewrite_stdin", "'-i' cannot rewrite standard input", 2,
                "omit '-i' or pass the name of a file to edit");
  std::string support_text;
  if (inline_support) {
    const auto dir = support_dir();
    if (!dir)
      return fail("driver.rewrite_support", "cannot find the header required by '--support=inline'", 1,
                  "use a YCXX installation that includes ycxx/proposals/p2688.hpp");
    const auto path = (std::filesystem::path(*dir) / proposals::p2688_support_header).generic_string<char>();
    auto text = read_file(path);
    if (!text)
      return fail("driver.rewrite_support_read",
                  std::format("cannot read proposal support header {}: {}", quoted_argument(path), io_cause(text.error())),
                  1, "check that the header is readable or choose '--support=include'");
    support_text = std::move(*text);
  }
  int status = 0;
  for (const std::string& file : files) {
    const auto text = read_file(file);
    const std::string shown = file == "-" ? "<stdin>" : file;
    if (!text) {
      const auto help = text.error() == std::errc::is_a_directory ? "pass the path of a source file in this directory"
                                                               : "check the input path and whether it is readable";
      status = fail("driver.rewrite_source_read",
                    std::format("cannot read source {}: {}", quoted_argument(shown), io_cause(text.error())), 1, help);
      continue;
    }
    proposals::Options options = proposals::options_for(proposals::mode::source);
    options.keep_lines = keep_lines;
    options.keep_original = keep_original && !keep_lines;
    if (keep_lines && file != "-") options.path = file;
    auto result = restore ? proposals::restore(*text) : proposals::rewrite(*text, set, options);
    if (!result.diagnostics.empty()) {
      diagnostics::DiagnosticFile source(shown, *text, true);
      for (const auto& d : result.diagnostics) {
        const auto at = source.at(d.offset);
        show_rewrite_error({.offset = d.offset, .text = diagnostics::display_diagnostic_text(d.message),
                            .where = std::format("{}:{}:{}", diagnostics::display_diagnostic_text(shown), at.line, at.column),
                            .source = source.range(d.offset, d.offset, false),
                            .code = "driver.rewrite_proposal_source",
                            .documentation_url = "https://wg21.link/p2688r6"});
      }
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
        std::println(std::cerr, "{}: would be rewritten", diagnostics::display_diagnostic_text(shown));
        status = 1;
      }
    } else if (diff) {
      if (result.changed) std::cout << unified_diff(shown, *text, result.text);
    } else if (in_place || output) {
      if (output || result.changed) {
        const auto& destination = output ? *output : file;
        if (const auto written = write_file(destination, result.text); !written) {
          const auto& failure = written.error();
          const auto path = failure.path.generic_string<char>();
          diagnostics::Message message{.offset = std::nullopt,
              .text = std::format("cannot write rewritten source {}: {}", quoted_argument(destination),
                                  io_cause(failure.error)),
              .where = "ycxx rewrite",
              .code = "driver.rewrite_output_write",
              .help = "check that the output directory exists and that you can write there"};
          if (failure.staging) message.notes.push_back({"while preparing the temporary output at " + quoted_argument(path)});
          std::error_code ignored;
          if (std::filesystem::is_directory(std::filesystem::symlink_status(failure.path, ignored)))
            message.help = failure.staging ? "move the directory blocking the temporary file, then retry the rewrite"
                                           : "choose an output file path, or write to a file inside this directory";
          show_rewrite_error(message);
          status = 1;
        }
      }
    } else {
      std::cout << result.text;
    }
  }
  return status;
}

}  // namespace ycxx::driver
