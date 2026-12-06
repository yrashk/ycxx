// CHECKS: block-using-declaration enclosing-namespace using-directive same-spelled-identifier
#include "../coverage-checks.h"
// [lex.ext], [basic.lookup.unqual]: ordinary lookup includes a block using-declaration, a
// using-directive, and the enclosing namespace. An identifier can share the suffix's spelling.
// EXIT: 0
namespace A { constexpr int operator""_k(unsigned long long) { return 7; } }
namespace B { constexpr int operator""_k(unsigned long long) { return 11; } }
constexpr int u() {
  using A::operator""_k;
  return 2_k;
}
namespace B { constexpr int v() { return 2_k; } }
int main() {
  using namespace A;
  int _k = 0;
  ycxx_test::Checks<4> checks;
  checks.check("block-using-declaration", u() == 7);
  checks.check("enclosing-namespace", B::v() == 11);
  checks.check("using-directive", 2_k == 7);
  checks.check("same-spelled-identifier", _k == 0);
  checks.report();
  return checks.passed() ? 0 : 1;
}
