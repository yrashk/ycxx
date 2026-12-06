// CHECKS: member concept-id scalar
#include "../coverage-checks.h"
// #2163: a function template's parameter whose type has a value-dependent template argument (a
// static member, a layout query, an operator, a concept-id) has the substituted type in the
// specialization's body ([temp.inst]), so the body can read its members and convert it.
// EXIT: 0
template <unsigned long N> struct R { int v; };
template <> struct R<4> { using type = int; int v; };
template <bool B> struct Flag { int v; };
template <class T> concept Small = sizeof(T) < 8;
struct I { static constexpr unsigned long n = 4; };

template <class V> int member(R<V::n>* r) { return r->v; }
template <class V> int layout(R<sizeof(V)>* r) { return r->v; }
template <class V> int sum(R<sizeof(V) + 0>* r) { return r->v; }
template <class V> int concept_id(Flag<Small<V>>* f) { return f->v; }
template <class V> V scalar(typename R<sizeof(V)>::type x) { return x + 1; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  R<4> r{2};
  Flag<true> f{3};
  checks.fail_if("member", (member<I>(&r) != 2 || layout<int>(&r) != 2 || sum<float>(&r) != 2) ? true : false);
  checks.fail_if("concept-id", (concept_id<int>(&f) != 3) ? true : false);
  const int final_status = scalar<int>(4) == 5 ? 0 : 3;
  checks.check("scalar", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
