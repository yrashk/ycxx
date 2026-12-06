// STDOUT-CHECKS: filesystem-variant expected-value expected-reference multi-alternative type-dependent multi-index value-or-whole
// P2688R6 §2.1, §8 and the post "Pattern Matching for C++29": alternative patterns on optional,
// variant and expected, with type, constraint and named selectors.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx alternative patterns need expansion statements (#1924)
// STDOUT: file:a.txt directory:src
// STDOUT: port:80 error:bad port
// STDOUT: contents:text message:missing
// STDOUT: int:7 int:8 string:hi
// STDOUT: integral:3 floating:2.5 other
// STDOUT: index0:1 index1:2
// STDOUT: payload:4 payload:5 whole
#include <concepts>
#include <cstdio>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

struct File {
  std::string name;
};
struct Directory {
  std::string name;
};
using SearchResult = std::variant<File, Directory>;

void open(const SearchResult& result) {
  match (result) {
    case { const File& file } => std::printf("file:%s ", file.name.c_str());
    case { const Directory& directory } => std::printf("directory:%s", directory.name.c_str());
  }
}

std::expected<int, std::string> parse_port(std::string_view text) {
  if (text == "80") return 80;
  return std::unexpected(std::string("bad port"));
}

void connect(std::string_view text) {
  match (parse_port(text)) {
    case { int port } => std::printf("port:%d ", port);
    case { const std::string& message } => std::printf("error:%s", message.c_str());
  }
}

std::expected<std::string, std::string> read_file(bool ok) {
  if (ok) return std::string("text");
  return std::unexpected(std::string("missing"));
}

void read(bool ok) {
  auto result = read_file(ok);
  match (result) {
    case { .value: const auto& contents } => std::printf("contents:%s ", contents.c_str());
    //     ^^^^^^  named selector
    case { .error: const auto& message } => std::printf("message:%s", message.c_str());
  }
}

int main() {
  open(File{"a.txt"});
  open(Directory{"src"});
  std::printf("\n");
  connect("80");
  connect("x");
  std::printf("\n");
  read(true);
  read(false);
  std::printf("\n");

  // One declaration covers both `int` alternatives ([P2688R6] §8.2).
  using V = std::variant<int, int, std::string>;
  for (V v : {V(std::in_place_index<0>, 7), V(std::in_place_index<1>, 8), V(std::string("hi"))}) {
    match (v) {
      case { const int& integer } => std::printf("int:%d ", integer);
      case { const std::string& s } => std::printf("string:%s", s.c_str());
    }
  }
  std::printf("\n");

  using W = std::variant<int, double, std::string>;
  for (W w : {W(3), W(2.5), W(std::string("x"))}) {
    match (w) {
      case { std::integral: auto i } => std::printf("integral:%d ", i);
      case { double: auto d } => std::printf("floating:%.1f ", d);
      case { std::string: _ } => std::printf("other");
    }
  }
  std::printf("\n");

  std::variant<int, int> same(std::in_place_index<1>, 2);
  std::variant<int, int> first(std::in_place_index<0>, 1);
  for (auto& x : {first, same}) {
    match (x) {
      case { .index<0>: int i } => std::printf("index0:%d ", i);
      case { .index<1>: int i } => std::printf("index1:%d", i);
    }
  }
  std::printf("\n");

  // `auto&&` binds the whole subject; braces project its payload ([P2688R6] §8.1).
  std::variant<int, std::string> value = 4;
  match (value) {
    case { auto&& payload } if (std::holds_alternative<int>(value)) => std::printf("payload:%d ", *std::get_if<int>(&value) + 0 * static_cast<int>(sizeof(payload)));
    case _ => std::printf("none ");
  }
  std::optional<int> five = 5;
  match (five) {
    case { int roll } => std::printf("payload:%d ", roll);
    case {} => std::printf("empty");
  }
  match (value) {
    case auto&& whole => std::printf("whole%s\n", whole.index() == 0 ? "" : "?");
  }
}
