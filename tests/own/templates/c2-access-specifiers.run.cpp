// CHECKS: private-member-access protected-and-private-int protected-and-private-long
#include "../coverage-checks.h"
// ζ c2 (#88): a class template whose access-specifiers come before a constructor, a destructor
// and member functions; instantiating it checks each member against the earlier ones, which
// the access-specifiers are among ([class.access.spec], [class.mem.general]/5, [temp.inst]).
// EXIT: 0
template<class T>
class Counter {
public:
  Counter(T start) : n(start) {}
  ~Counter() {}
private:
  T n;
public:
  T get() const { return n; }
protected:
  T twice() const { return n + n; }
public:
  T both() const { return get() + twice(); }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Counter<int> c(4);
  checks.fail_if("private-member-access", (c.get() != 4) ? true : false);
  checks.fail_if("protected-and-private-int", (c.both() != 12) ? true : false);
  Counter<long> l(-1L);
  checks.fail_if("protected-and-private-long", (l.both() != -3L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
