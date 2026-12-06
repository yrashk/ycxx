// CHECKS: conly-visible via-using-visible outer-outer outer-inner-outer
#include "../coverage-checks.h"
// Correspondence requires the same target scope ([basic.link], #455).
namespace COnly {
extern "C" int visible(int x) { return x + 2; }
}
namespace ViaUsing {
using namespace COnly;
int visible(int x) { return x + 3; }
}
namespace Outer {
extern "C" int outer(int x) { return x + 4; }
namespace Inner {
int outer(int x) { return x + 5; }
}
}
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.check("conly-visible", bool(COnly::visible(40) == 42));
  checks.check("via-using-visible", bool(ViaUsing::visible(40) == 43));
  checks.check("outer-outer", bool(Outer::outer(40) == 44));
  checks.check("outer-inner-outer", bool(Outer::Inner::outer(40) == 45));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
