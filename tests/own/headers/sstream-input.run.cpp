// CHECKS: a-value out-str x-value
#include "../coverage-checks.h"
// #2453: formatted input from a std::istringstream, through a derived stream and through a
// std::istream&, and output to a std::ostringstream and a std::stringstream. The streams'
// operator>> and operator<< are found as base members ([over.match.oper]/3.1).
// EXIT: 0
#include <sstream>
#include <string>

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  std::istringstream in("12 34 word");
  int a = 0, b = 0;
  std::string w;
  in >> a;
  std::istream& r = in;
  r >> b >> w;
  checks.fail_if("a-value", (a != 12 || b != 34 || w != "word") ? true : false);
  std::ostringstream out;
  out << a << ' ' << w << ' ' << b;
  checks.fail_if("out-str", (out.str() != "12 word 34") ? true : false);
  std::stringstream io;
  io << "7 8";
  int x = 0, y = 0;
  io >> x >> y;
  const int final_status = x == 7 && y == 8 ? 0 : 3;
  checks.check("x-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
