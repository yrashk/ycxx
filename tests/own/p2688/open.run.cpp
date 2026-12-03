// P2688R6 §8.4, §9.2: the open protocol on std::any.
// FLAGS: -fproposal=p2688r6
// XFAIL: ycxx alternative patterns need expansion statements (#1924)
// STDOUT: empty int:3 text:hi unknown
#include <any>
#include <cstdio>
#include <string>

void show(const std::any& value) {
  match (value) {
    case {} => std::printf("empty ");
    case { int: auto& integer } => std::printf("int:%d ", integer);
    case { const std::string& text } => std::printf("text:%s ", text.c_str());
    case _ => std::printf("unknown\n");
  }
}

int main() {
  show(std::any());
  show(std::any(3));
  show(std::any(std::string("hi")));
  show(std::any(2.5));
}
