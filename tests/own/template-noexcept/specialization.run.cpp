// CHECKS: noexcept-bare noexcept-value noexcept-sized noexcept-param noexcept-wi noexcept-w
// CHECKS: noexcept-wi-2 noexcept-outer pointer first noexcept-invoke noexcept-adl noexcept-mi
#include "../coverage-checks.h"
// #828: a function template specialization, and a member of a class template specialization,
// has the exception specification its declaration gives, with a dependent condition evaluated
// with the specialization's arguments when it is needed ([except.spec]/13, [temp.inst]). The
// unary `noexcept` operator reads it ([expr.unary.noexcept]). Each check agrees with Clang and GCC.
// EXIT: 0
template<class T> void bare(T) noexcept {}
template<class T> void plain(T) {}
template<bool B> void value() noexcept(B) {}
template<class T> void sized() noexcept(sizeof(T) == 1) {}
template<class T> void param(T t) noexcept(noexcept(t + 1)) {}
template<class T> struct W {
  void f() noexcept(sizeof(T) > 1) {}
  static void g() noexcept(sizeof(T) == 1) {}
  void h() noexcept {}
  void k() {}
};
// A non-dependent noexcept on a pointer's function type in a template (#819).
int nothrow_fn() noexcept { return 0; }
template<class T> int pointer() {
  int (*p)() noexcept = nothrow_fn;
  return noexcept(p()) ? 1 : 0;
}
// One specialization, whether called or its address taken ([temp.inst]): one static local.
namespace {
template<class T> int counted(T) noexcept { static int n; return ++n; }
}
// A function parameter pack in the condition, as an invoker's ([temp.variadic]).
int nothrow_call(int, long) noexcept { return 0; }
int may_throw_call() { return 0; }
template<class F, class... A> void invoke(F&& f, A&&... a) noexcept(noexcept(static_cast<F&&>(f)(static_cast<A&&>(a)...))) {}
// Argument-dependent lookup at the point of instantiation, as `swap`'s ([temp.dep.candidate]).
template<class T> void adl(T& t) noexcept(noexcept(lookup(t))) {}
namespace user {
struct Good {};
void lookup(Good&) noexcept {}
struct Bad {};
void lookup(Bad&) {}
}
// A member's condition naming another member's, directly and through `this`.
template<class T> struct M {
  void b() noexcept(sizeof(T) == 4) {}
  static void c() noexcept(sizeof(T) == 4) {}
  void a() noexcept(noexcept(this->b())) {}
  void d() noexcept(noexcept(c())) {}
};
// A condition naming another specialization's.
template<class T> void outer() noexcept(noexcept(sized<T>())) {}

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  checks.fail_if("noexcept-bare", (!noexcept(bare(1)) || noexcept(plain(1))) ? true : false);
  checks.fail_if("noexcept-value", (!noexcept(value<true>()) || noexcept(value<false>())) ? true : false);
  checks.fail_if("noexcept-sized", (!noexcept(sized<char>()) || noexcept(sized<int>())) ? true : false);
  checks.fail_if("noexcept-param", (!noexcept(param(1))) ? true : false);
  W<int> wi;
  W<char> wc;
  checks.fail_if("noexcept-wi", (!noexcept(wi.f()) || noexcept(wc.f())) ? true : false);
  checks.fail_if("noexcept-w", (!noexcept(W<char>::g()) || noexcept(W<int>::g())) ? true : false);
  checks.fail_if("noexcept-wi-2", (!noexcept(wi.h()) || noexcept(wi.k())) ? true : false);
  checks.fail_if("noexcept-outer", (!noexcept(outer<char>()) || noexcept(outer<int>())) ? true : false);
  checks.fail_if("pointer", (pointer<int>() != 1) ? true : false);
  int first = counted(1);
  int (*count)(int) = counted;
  checks.fail_if("first", (first != 1 || count(1) != 2) ? true : false);
  checks.fail_if("noexcept-invoke", (!noexcept(invoke(nothrow_call, 1, 2L)) || noexcept(invoke(may_throw_call))) ? true : false);
  user::Good good;
  user::Bad bad;
  checks.fail_if("noexcept-adl", (!noexcept(adl(good)) || noexcept(adl(bad))) ? true : false);
  M<int> mi;
  M<char> mc;
  checks.fail_if("noexcept-mi", (!noexcept(mi.a()) || noexcept(mc.a()) || !noexcept(mi.d()) || noexcept(mc.d())) ? true : false);
  // The pointer to a non-throwing specialization is a pointer to noexcept function.
  void (*p)() noexcept = sized<char>;
  void (*q)() noexcept = value<true>;
  p();
  q();
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
