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

int main() {
  Plain p; n::InNamespace q; Outer::Member m; Tmpl<int> t; PublicTmpl<long> u;
  if (p.twice() != 42 || &p.self() != &p) return 1;
  if (q.twice() != 2 || m.twice() != 6) return 2;
  if (t.twice() != 10 || u.twice() != 14) return 3;
  Several<int> sv;
  if (sv.twice() != 8 || sv.o != 1) return 8;
  int a[4] = {1, 2, 3, 4};
  Subrange<int*> s(a, a + 4);
  if (s.size() != 4 || s.empty()) return 4;
  Spec<char*> sc; Spec<int> si;
  if (!sc.empty() || !si.empty()) return 5;
  A a1, a2; B b1;
  if (Counter<A>::n != 2 || Counter<B>::n != 1) return 6;
  struct Local : ViewInterface<Local> {
    int* begin() const { return nullptr; }
    int* end() const { return nullptr; }
  };
  Local l;
  if (!l.empty()) return 7;
  return 0;
}
