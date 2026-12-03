// The post "Pattern Matching for C++29" (LLDB response): an optional of a variant of an
// enumeration and a string, matched with nested alternative patterns and a null handler.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx alternative patterns need expansion statements (#1924)
// STDOUT: [] [cancelled] [notStopped] [hello]
#include <cstdio>
#include <optional>
#include <string>
#include <variant>
#include <vector>

enum ResponseMessage { eResponseMessageCancelled, eResponseMessageNotStopped };
using String = std::string;

struct Response {
  std::optional<std::variant<ResponseMessage, String>> message;
};

std::vector<std::string> to_json(const Response& R) {
  std::vector<std::string> Result;
  match (R.message) {
    case {} => ;
    case { { eResponseMessageCancelled } } => Result.push_back("cancelled");
    case { { eResponseMessageNotStopped } } => Result.push_back("notStopped");
    case { { const String &message } } => Result.push_back(message);
  }
  return Result;
}

int main() {
  Response rs[] = {{std::nullopt}, {eResponseMessageCancelled}, {eResponseMessageNotStopped}, {String("hello")}};
  bool first = true;
  for (const Response& r : rs) {
    std::printf("%s[", first ? "" : " ");
    first = false;
    for (const auto& s : to_json(r)) std::printf("%s", s.c_str());
    std::printf("]");
  }
  std::printf("\n");
}
