// CHECKS: x0 dd-x a-value f-value c-value wx
#include "../coverage-checks.h"
// #285. Data members of a class template specialization, and data members that are all in one
// base class ([dcl.struct.bind]/6): through an empty derived class, under an empty base, two
// levels down, in a class template base, by copy and by reference.
// EXIT: 0
template <class A, class B> struct P { A a; B b; };
struct Empty {};
struct B { int x; long y; };
struct D : B {};
struct DD : D {};
struct E : Empty { int a; int b; };
template <class T> struct TB { T first; T second; };
struct TD : TB<short> {};
template <class T> struct TT : TB<T> {};
struct WithStatic : B { static int counter; };
int WithStatic::counter = 9;

template <class T> int sum(const P<T, T>& p) {
  auto [u, v] = p;
  return int(u + v);
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  P<int, long> p{1, 2};
  auto [x0, y0] = p;
  auto& [rx, ry] = p;
  rx = 5;
  checks.fail_if("x0", (x0 + int(y0) != 3 || p.a != 5 || sum(P<char, char>{3, 4}) != 7) ? true : false);

  DD dd{};
  dd.x = 1;
  dd.y = 2;
  auto& [x, y] = dd;
  x = 10;
  checks.fail_if("dd-x", (dd.x != 10 || y != 2) ? true : false);
  E e{{}, 3, 4};
  auto [a, b] = e;
  checks.fail_if("a-value", (a + b != 7) ? true : false);
  TD td{};
  td.first = 5;
  td.second = 6;
  const auto& [f, s] = td;
  checks.fail_if("f-value", (f + s != 11) ? true : false);
  TT<char> tt{};
  tt.first = 7;
  auto [c, d] = tt;
  checks.fail_if("c-value", (c + d != 7) ? true : false);
  WithStatic w{};
  w.x = 1;
  auto [wx, wy] = w;
  const int final_status = wx + int(wy) + WithStatic::counter == 10 ? 0 : 6;
  checks.check("wx", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
