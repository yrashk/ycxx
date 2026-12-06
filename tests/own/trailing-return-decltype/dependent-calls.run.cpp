// CHECKS: by-name adl-code-of lib-code member x-value pick
#include "../coverage-checks.h"
// #1884 [dcl.fct]/2, [dcl.type.decltype], [temp.deduct.general]/7, [temp.dep.candidate]
// A function template's trailing return type names a dependent call or operator. Each
// specialization reads it again with its arguments.
template <class, class> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;

long h(const char*);
long h(const char* s) { return s[0] == 'a' ? 2 : 3; }
template <class A>
auto by_name(A a) -> decltype(h(a)) { return h(a); }
static_assert(same<decltype(by_name("ab")), long>);

// Found only by argument-dependent lookup at the point of instantiation; the zero-argument
// declaration hides every other one from ordinary lookup (system_error.hpp's __code_of).
namespace adl {
void make() = delete;
template <class E>
constexpr auto code_of(E e) -> decltype(make(e)) { return make(e); }
}  // namespace adl

namespace lib {
enum class errc { bad = 7 };
struct code {
  int value;
  template <class E>
  code(E e, int) noexcept : value(::adl::code_of(e).value) {}
  constexpr code(int v) noexcept : value(v) {}
};
constexpr code make(errc e) noexcept { return code(int(e)); }
}  // namespace lib
static_assert(same<decltype(adl::code_of(lib::errc::bad)), lib::code>);

struct S {
  short m() const { return 4; }
};
template <class T>
auto member(const T& t) -> decltype(t.m()) { return t.m(); }
template <class T>
auto deref(T p) -> decltype(*p) { return *p; }
static_assert(same<decltype(member(S{})), short>);
static_assert(same<decltype(deref(static_cast<int*>(nullptr))), int&>);

// A substitution failure removes the candidate ([temp.deduct.general]/8).
struct A {};
struct B {};
int f(A);
long k(B);
template <class T>
auto pick(T t) -> decltype(f(t)) { return 1; }
template <class T>
auto pick(T t) -> decltype(k(t)) { return 2; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("by-name", (by_name("ab") != 2) ? true : false);
  checks.fail_if("adl-code-of", (adl::code_of(lib::errc::bad).value != 7) ? true : false);
  checks.fail_if("lib-code", (lib::code(lib::errc::bad, 0).value != 7) ? true : false);
  checks.fail_if("member", (member(S{}) != 4) ? true : false);
  int x = 5;
  deref(&x) = 6;
  checks.fail_if("x-value", (x != 6) ? true : false);
  checks.fail_if("pick", (pick(A{}) != 1 || pick(B{}) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
