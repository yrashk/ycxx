// #2453: formatted input from a std::istringstream, through a derived stream and through a
// std::istream&. basic_istream's operator>> is found as a base member ([over.match.oper]/3.1).
// XFAIL: ycxx constructors and destructors of classes with virtual bases are not emitted (#1780)
// EXIT: 0
#include <sstream>
#include <string>

int main() {
  std::istringstream in("12 34 word");
  int a = 0, b = 0;
  std::string w;
  in >> a;
  std::istream& r = in;
  r >> b >> w;
  return a == 12 && b == 34 && w == "word" ? 0 : 1;
}
