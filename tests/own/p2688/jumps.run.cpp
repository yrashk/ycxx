// STDOUT-CHECKS: loop-branches search-result
// P2688R6 §5.3, §13.2.1: statement handlers can break, continue and return, also when the case
// projects an alternative.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx alternative patterns need expansion statements (#1924)
// STDOUT: 1 skip 3 stop
// STDOUT: found:7
#include <cstdio>
#include <variant>

int find(const std::variant<int, const char*>* items, int n) {
  for (int i = 0; i < n; ++i) {
    match (items[i]) {
      case { int v } if (v > 5) => return v;
      case _ => continue;
    }
  }
  return -1;
}

int main() {
  std::variant<int, const char*> items[] = {1, "skip", 3, "stop", 9};
  for (const auto& item : items) {
    match (item) {
      case { int v } => std::printf("%d ", v);
      case { const char* s } => {
        std::printf("%s", s);
        if (s[1] == 't') break;
        std::printf(" ");
        continue;
      }
    }
  }
  std::printf("\n");
  std::variant<int, const char*> more[] = {1, "x", 7};
  std::printf("found:%d\n", find(more, 3));
}
