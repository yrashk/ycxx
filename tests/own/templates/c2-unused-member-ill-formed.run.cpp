// CHECKS: a-twice p-get-n l-v
#include "../coverage-checks.h"
// ζ c2 (#88): instantiating a class template specialization instantiates the declarations of its
// member functions but not their definitions; a definition is instantiated only when the member
// is used. So members whose bodies are ill-formed for this argument (in the class, outside it,
// static) are harmless as long as they are never called ([temp.inst]/3, [temp.inst]/5,
// [temp.res]).
// EXIT: 0
struct Plain {
  int n;
};

template<class T>
struct Box {
  T v;
  int get_n() const { return v.n; }
  int length() const { return v.size(); }
  static int zero() { return T::zero_value; }
  int twice() const;
};

template<class T>
int Box<T>::twice() const { return v + v; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Box<int> a{4};
  checks.fail_if("a-twice", (a.twice() != 8) ? true : false);
  Box<Plain> p{{3}};
  checks.fail_if("p-get-n", (p.get_n() != 3) ? true : false);
  Box<long> l{-1L};
  checks.fail_if("l-v", (l.v != -1L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
