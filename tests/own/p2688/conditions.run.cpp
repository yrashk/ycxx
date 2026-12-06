// STDOUT-CHECKS: alternative-predicates open-result chained-conditions while-binding for-binding
// P2688R6 §5.5 and the post "Pattern Matching for C++29": single-pattern tests and pattern
// conditions in if, while and for, with && chains and else.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx alternative patterns need expansion statements (#1924)
// STDOUT: is_file:1 is_dir:0 pair:1
// STDOUT: open:src no
// STDOUT: chain:1,2,ok else
// STDOUT: while:3 2 1
// STDOUT: for:0 1 3
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <variant>

struct File {
  std::string name;
};
struct Directory {
  std::string name;
};
using SearchResult = std::variant<File, Directory>;

std::optional<int> next(int& n) {
  if (n == 0) return std::nullopt;
  return n--;
}

int main() {
  SearchResult result = File{"a"};
  bool is_file = match(result, case { const File& });
  bool is_dir = match(result, case { const Directory& });
  std::pair<int, int> p{1, 2};
  std::printf("is_file:%d is_dir:%d pair:%d\n", is_file, is_dir, match(p, case [1, _] or [_, 1]));

  for (SearchResult r : {SearchResult(Directory{"src"}), SearchResult(File{"b"})}) {
    if (case { const Directory& directory } = r) {
      std::printf("open:%s ", directory.name.c_str());
    } else {
      std::printf("no\n");
    }
  }

  bool ready = true;
  std::optional<std::string> second = std::string("ok");
  for (auto first : {std::pair{1, 2}, std::pair{2, 1}}) {
    if (ready && case [int x, int y] = first && x < y && case { std::string text } = second && !text.empty()) {
      std::printf("chain:%d,%d,%s ", x, y, text.c_str());
    } else {
      std::printf("else\n");
    }
  }

  int n = 3;
  std::printf("while:");
  while (case { int v } = next(n)) {
    std::printf("%d%s", v, v > 1 ? " " : "\n");
  }

  std::printf("for:");
  int values[] = {0, 1, 2, 3};
  for (int i = 0; case int v = values[i]; ++i) {
    if (v == 2) continue;
    std::printf("%d%s", v, v == 3 ? "\n" : " ");
    if (v == 3) break;
  }
}
