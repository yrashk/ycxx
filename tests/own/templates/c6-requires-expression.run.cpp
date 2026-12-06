// CHECKS: count-5 count-negative-1 requires-result
#include "../coverage-checks.h"
// ζ c6 (#88): a requires-expression's simple, type, compound and nested requirements; a compound
// requirement's return-type-requirement checks decltype((E)) against its type-constraint
// ([expr.prim.req]).
// EXIT: 0
template<class T, class U> concept Same = __is_same(T, U);
template<class T> concept HasType = requires { typename T::type; };
template<class T> concept Sized = requires(const T& t) {
  { t.size() } -> Same<int>;
  requires __is_class(T);
};
template<class T> concept Addable = requires(T a, T b) { a + b; };
struct A { using type = int; int n; int size() const { return n; } };
struct B { long size() const { return 0; } };
struct C { char size() const { return 0; } };
static_assert(HasType<A> && !HasType<int> && Sized<A> && !Sized<B> && !Sized<C> && !Sized<int>);
static_assert(Addable<int> && Addable<int*> == false && !Addable<A>);
template<class T> int count(const T& t) requires Sized<T> { return t.size(); }
template<class T> int count(const T&) { return -1; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  A a{5};
  B b;
  checks.check("count-5", bool(count(a) == 5));
  checks.check("count-negative-1", bool(count(b) == -1));
  checks.check("requires-result", bool(requires { a.n; }));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
