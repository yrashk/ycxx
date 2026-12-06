// CHECKS: p-0 s q-0
#include "../coverage-checks.h"
// #1783: a static constexpr data member of array type with a braced initializer, in a class
// template, a nested class and a class with a base; an omitted bound comes from the
// initializer ([dcl.array]/8, [class.static.data]/4, [dcl.init.aggr]). In a class template the
// bound may depend on a pack; each specialization reads the list with its arguments bound
// ([temp.variadic]/5), as libycxx's `tuple_cat` plan does.
struct P { int a, b; };
template <class... Ts> struct S {
  static constexpr unsigned long z[] = {sizeof(Ts)..., 0};
  static constexpr unsigned long n = sizeof(z) / sizeof(z[0]);
  static constexpr int fixed[] = {1, 2, 3};
  static constexpr char name[] = "abc";
  static constexpr P ps[] = {1, 2, 3, 4};  // brace elision ([dcl.init.aggr]/16)
  static constexpr int direct[]{7, 8};
  static constexpr int sum = [] {
    int s = 0;
    for (unsigned long i = 0; i < sizeof...(Ts); ++i) s += int(z[i]);
    return s;
  }();
  static unsigned long count() { return sizeof(z) / sizeof(z[0]); }
  unsigned long get(unsigned long i) const { return z[i]; }
};
template <class T> struct Q { static constexpr T e[] = {T{1}, T{2}}; };
template <class C> struct K { static constexpr C arr[4] = {1, 2}; };
struct N { struct I { static constexpr int a[] = {1, 2, 3}; }; };
struct B {};
struct D : B { static constexpr int a[] = {4, 5}; };
struct Str { static constexpr char s4[4] = "xyz"; static constexpr char s[] = "hello"; };
static_assert(sizeof(S<int, char, double>::z) == 4 * sizeof(unsigned long));
static_assert(S<int, char, double>::z[2] == sizeof(double) && S<int, char, double>::z[3] == 0);
static_assert(S<>::n == 1 && S<char, char>::n == 3);
static_assert(sizeof(S<int>::fixed) == 3 * sizeof(int) && S<int>::fixed[2] == 3);
static_assert(sizeof(S<int>::name) == 4 && S<int>::name[1] == 'b');
static_assert(sizeof(S<int>::ps) == 2 * sizeof(P) && S<int>::ps[1].b == 4);
static_assert(sizeof(S<int>::direct) == 2 * sizeof(int) && S<int>::direct[1] == 8);
static_assert(S<int, short>::sum == int(sizeof(int) + sizeof(short)));
static_assert(sizeof(Q<P>::e) == 2 * sizeof(P) && Q<long>::e[1] == 2);
static_assert(K<int>::arr[1] == 2 && K<int>::arr[3] == 0);
static_assert(N::I::a[2] == 3 && sizeof(D::a) == 2 * sizeof(int));
static_assert(Str::s4[2] == 'z' && sizeof(Str::s) == 6 && Str::s[4] == 'o');
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const unsigned long* p = S<int, char>::z;  // an odr-use: the member is defined
  checks.fail_if("p-0", (p[0] != sizeof(int) || p[1] != 1 || p[2] != 0) ? true : false);
  checks.fail_if("s", (S<int, char>::count() != 3 || S<>::count() != 1 || S<char, int>{}.get(1) != sizeof(int)) ? true : false);
  const int* q = K<int>::arr;
  const int final_status = q[0] == 1 && q[2] == 0 && S<int>::name[2] == 'c' ? 0 : 3;
  checks.check("q-0", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
