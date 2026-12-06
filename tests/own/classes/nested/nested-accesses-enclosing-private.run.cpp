// CHECKS: i-peek i-priv
#include "../../coverage-checks.h"
// #306 [class.access.nest]/1: a nested class is a member and has the same access rights as any other member.
class O {
    int secret = 41;
    static int ssecret;
    class Priv { public: int z = 1; };
    friend class Other;
public:
    class I {
    public:
        int peek(const O& o) const { return o.secret + ssecret; }
        int priv() const { Priv p; return p.z; }
    };
};
int O::ssecret = 1;
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { O o; O::I i; checks.check("i-peek", bool(i.peek(o) == 42));
  checks.check("i-priv", bool(i.priv() == 1));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
