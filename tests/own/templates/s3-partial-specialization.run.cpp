// CHECKS: a-get b-null-null
#include "../coverage-checks.h"
// ζ s3 (#88): partial specializations of a class template (for pointers, pointers to const, and
// arrays with the bound deduced) and of a variable template (for references, and for two equal
// arguments): the most specialized one that matches is used, and the primary template otherwise
// ([temp.spec.partial], [temp.spec.partial.match], [temp.spec.partial.order]).
// EXIT: 0
template<class T>
struct Kind {
  int get() const { return 0; }
};
template<class T>
struct Kind<T*> {
  int get() const { return 1; }
  T* null() const { return nullptr; }
};
template<class T>
struct Kind<const T*> {
  int get() const { return 2; }
};
template<class T, int N>
struct Kind<T[N]> {
  int get() const { return N; }
};

template<class T> constexpr bool is_lref = false;
template<class T> constexpr bool is_lref<T&> = true;
template<class T, class U> constexpr int same = 0;
template<class T> constexpr int same<T, T> = 1;
static_assert(is_lref<int&> && !is_lref<int>);
static_assert(same<int, int> == 1 && same<int, long> == 0);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Kind<int> a;
  Kind<int*> b;
  Kind<const char*> c;
  Kind<int[7]> d;
  checks.fail_if("a-get", (a.get() != 0 || b.get() != 1 || c.get() != 2 || d.get() != 7) ? true : false);
  checks.fail_if("b-null-null", (b.null() != nullptr) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
