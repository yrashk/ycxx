// CHECKS: shift a-result-2 a-result-1 b-result c-value d e-2 e-1 f-value g-value h-value out-6
// CHECKS: out-2 out-5 out-1 q-value u-2 u-1 k-v-2 k-v-1
#include "../coverage-checks.h"
// [over.match.oper]/3, [over.match.best.general]: the member candidates of the left operand's class
// and the non-member candidates of a binary operator are ranked as one set (#1851). A viable
// member does not win over a better non-member, and members that are ambiguous among themselves
// do not make the call ambiguous when a non-member beats them all.
// EXIT: 0

// A better non-member over a viable member.
struct A { int operator<<(long) { return 1; } };
int operator<<(A&, int) { return 2; }

// Members ambiguous among themselves; an exact non-member.
struct B { int operator<<(bool) { return 1; } int operator<<(const void*) { return 1; } };
int operator<<(B&, const char*) { return 2; }

// A better member over a viable non-member.
struct C { int operator+(int) { return 1; } };
int operator+(C&, long) { return 2; }

// A non-member function template with an exact match over a converting member.
struct D { int operator<<(long) { return 1; } };
template <class T> int operator<<(D&, T) { return 2; }

// Equal conversions: the non-template non-member over a member template.
struct E { template <class T> int operator-(T) { return 1; } };
int operator-(E&, int) { return 2; }

// A const object: the non-const member is not viable.
struct F { bool operator==(int) { return false; } };
bool operator==(const F&, int) { return true; }

// A member of a base class needs a derived-to-base conversion of the object.
struct G0 { int operator*(int) { return 1; } };
struct G : G0 {};
int operator*(G&, int) { return 2; }

// Found by argument-dependent lookup.
namespace n {
struct H { int operator%(double) { return 1; } };
int operator%(H&, int) { return 2; }
}  // namespace n

// A stream-like class template: arithmetic and pointer members, character and string
// non-member templates.
namespace s {
template <class Ch> struct Out {
  int operator<<(bool) { return 1; }
  int operator<<(int) { return 2; }
  int operator<<(const void*) { return 3; }
  int operator<<(const volatile void*) { return 4; }
};
template <class Ch> int operator<<(Out<Ch>&, Ch) { return 5; }
template <class Ch> int operator<<(Out<Ch>&, const Ch*) { return 6; }
}  // namespace s

// Compound assignment.
struct K { K& operator+=(long) { v = 1; return *this; } int v = 0; };
K& operator+=(K& k, int) { k.v = 2; return k; }

// Partial ordering of a member template with a non-member one: the member has a new first
// parameter for its object ([temp.func.order]/3).
struct P {};
template <class T> struct Q { template <class R> int operator*(R&) { return 1; } };
template <class T, class R> int operator*(T&, R&) { return 2; }
template <class T> struct U { template <class R> int operator/(R) { return 1; } };
template <class R> int operator/(U<P>&, R*) { return 2; }

// In a function template, resolved when it is instantiated.
template <class T> int shift(T& t) { return t << 1; }

using Coverage = ycxx_test::Checks<20>;

static int exercise(Coverage& checks) {
  A a;
  checks.fail_if("shift", (shift(a) != 2) ? true : false);
  checks.fail_if("a-result-2", ((a << 1) != 2) ? true : false);
  checks.fail_if("a-result-1", ((a << 1L) != 1) ? true : false);
  B b;
  checks.fail_if("b-result", ((b << "x") != 2) ? true : false);
  C c;
  checks.fail_if("c-value", (c + 1 != 1) ? true : false);
  D d;
  checks.fail_if("d", ((d << 1) != 2) ? true : false);
  E e;
  checks.fail_if("e-2", (e - 1 != 2) ? true : false);
  checks.fail_if("e-1", (e - 1.0 != 1) ? true : false);
  const F f{};
  checks.fail_if("f-value", (!(f == 1)) ? true : false);
  G g;
  checks.fail_if("g-value", (g * 1 != 2) ? true : false);
  n::H h;
  checks.fail_if("h-value", (h % 1 != 2) ? true : false);
  s::Out<char> out;
  checks.fail_if("out-6", ((out << "hello ") != 6) ? true : false);
  checks.fail_if("out-2", ((out << 42) != 2) ? true : false);
  checks.fail_if("out-5", ((out << 'x') != 5) ? true : false);
  // `out << &i` needs the qualification tie-breaker between the pointer members (#1852).
  checks.fail_if("out-1", ((out << true) != 1) ? true : false);
  P pa;
  Q<P> q;
  checks.fail_if("q-value", (q * pa != 1) ? true : false);
  U<P> u;
  checks.fail_if("u-2", (u / &pa != 2) ? true : false);
  checks.fail_if("u-1", (u / 1 != 1) ? true : false);
  K k;
  k += 1;
  checks.fail_if("k-v-2", (k.v != 2) ? true : false);
  k += 1L;
  checks.fail_if("k-v-1", (k.v != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
