// CHECKS: p-twice q-twice t-twice sv-twice s-size sc-empty counter l-empty
#include "../coverage-checks.h"
// #1280: the class-name is declared at the end of the class-head-name ([basic.scope.pdecl]/7),
// so the base-clause names the class being defined, an incomplete class there
// ([class.derived.general]/2). Its base is instantiated with that incomplete argument
// ([temp.inst]/2), and the base's member bodies that convert `*this` to it are instantiated
// later, once it is complete.
template <class D> struct Base {
  int twice() { return static_cast<D&>(*this).v * 2; }
  D& self() { return static_cast<D&>(*this); }
};

struct Plain : Base<Plain> { int v = 21; };
namespace n { struct InNamespace : Base<InNamespace> { int v = 1; }; }
struct Outer { struct Member : Base<Member> { int v = 3; }; };
template <class I> struct Tmpl : Base<Tmpl<I>> { int v = 5; };
template <class I> struct PublicTmpl : public Base<PublicTmpl<I>> { int v = 7; };
struct Other { int o = 1; };
template <class I> struct Several : Other, Base<Several<I>> { int v = 4; };

// The shape of std::ranges::subrange: a defaulted non-type parameter, and a base reading the
// derived class through a const reference.
template <class D> struct ViewInterface {
  bool empty() const { return self().begin() == self().end(); }
  long size() const { return self().end() - self().begin(); }
  const D& self() const { return static_cast<const D&>(*this); }
};
enum class Kind { sized, unsized };
template <class I, class S = I, Kind K = Kind::sized>
class Subrange : public ViewInterface<Subrange<I, S, K>> {
  I b_, e_;
public:
  Subrange(I b, S e) : b_(b), e_(e) {}
  I begin() const { return b_; }
  S end() const { return e_; }
};

template <class T> struct Spec;
template <class T> struct Spec<T*> : ViewInterface<Spec<T*>> {
  T* begin() const { return nullptr; }
  T* end() const { return nullptr; }
};
template <> struct Spec<int> : ViewInterface<Spec<int>> {
  int* begin() const { return nullptr; }
  int* end() const { return nullptr; }
};

// One static member per derived class.
template <class D> struct Counter { static int n; Counter() { ++n; } };
template <class D> int Counter<D>::n = 0;
struct A : Counter<A> {};
struct B : Counter<B> {};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Plain p; n::InNamespace q; Outer::Member m; Tmpl<int> t; PublicTmpl<long> u;
  checks.fail_if("p-twice", (p.twice() != 42 || &p.self() != &p) ? true : false);
  checks.fail_if("q-twice", (q.twice() != 2 || m.twice() != 6) ? true : false);
  checks.fail_if("t-twice", (t.twice() != 10 || u.twice() != 14) ? true : false);
  Several<int> sv;
  checks.fail_if("sv-twice", (sv.twice() != 8 || sv.o != 1) ? true : false);
  int a[4] = {1, 2, 3, 4};
  Subrange<int*> s(a, a + 4);
  checks.fail_if("s-size", (s.size() != 4 || s.empty()) ? true : false);
  Spec<char*> sc; Spec<int> si;
  checks.fail_if("sc-empty", (!sc.empty() || !si.empty()) ? true : false);
  A a1, a2; B b1;
  checks.fail_if("counter", (Counter<A>::n != 2 || Counter<B>::n != 1) ? true : false);
  struct Local : ViewInterface<Local> {
    int* begin() const { return nullptr; }
    int* end() const { return nullptr; }
  };
  Local l;
  checks.fail_if("l-empty", (!l.empty()) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
