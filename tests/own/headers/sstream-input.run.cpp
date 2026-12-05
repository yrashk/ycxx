// #2453: formatted input from a std::istringstream, through a derived stream and through a
// std::istream&, and output to a std::ostringstream and a std::stringstream. The streams'
// operator>> and operator<< are found as base members ([over.match.oper]/3.1).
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
  if (a != 12 || b != 34 || w != "word") return 1;
  std::ostringstream out;
  out << a << ' ' << w << ' ' << b;
  if (out.str() != "12 word 34") return 2;
  std::stringstream io;
  io << "7 8";
  int x = 0, y = 0;
  io >> x >> y;
  return x == 7 && y == 8 ? 0 : 3;
}
