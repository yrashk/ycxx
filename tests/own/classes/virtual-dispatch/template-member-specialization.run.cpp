// CHECKS: r-f q-f q-g never
#include "../../coverage-checks.h"
// #1153 [temp.expl.spec], [temp.inst]: an explicit specialization of a virtual member takes its
// slot, and a body that nothing requires is not instantiated with the class.
// EXIT: 0

template <class T> struct S {
  virtual int f() { return 1; }
  virtual int g() { return T::missing(); }
};
template <> int S<int>::f() { return 7; }
template <> int S<int>::g();
template <> int S<int>::g() { return 8; }

struct D : S<int> {
  int g() override { return 9 + S<int>::g(); }
};

static_assert(sizeof(S<char>) == sizeof(void*));  // its g cannot be instantiated
S<char>* never = nullptr;

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S<int> s;
  S<int>& r = s;
  checks.fail_if("r-f", bool(r.f() != 7 || r.g() != 8));
  D d;
  S<int>& q = d;
  checks.check("q-f", bool(q.f() == 7));
  checks.check("q-g", bool(q.g() == 17));
  checks.check("never", bool(!never));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
