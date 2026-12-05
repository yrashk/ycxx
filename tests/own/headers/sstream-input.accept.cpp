// #2453: `in >> a` on a std::istringstream finds basic_istream's operator>> as a base member
// ([over.match.oper]/3.1). sstream-input.run.cpp runs it once #1780 emits the stream's
// constructors.
#include <sstream>
#include <string>

int read(std::istringstream& in, std::string& w) {
  int a = 0;
  in >> a >> w;
  return a;
}
