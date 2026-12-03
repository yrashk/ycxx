// #310 [class.member.lookup], [class.mi]/4, [conv.ptr]/3: a virtual base reached through several
// paths is one subobject, so its members and the conversion to it are not ambiguous; a member
// found in a class hides the same name in that class's virtual bases (dominance), and access
// is that of the most accessible path ([class.paths]).
struct A { int a; int f() { return 1; } static int s; };
struct B : virtual A {};
struct C : virtual A {};
struct D : B, C {};
int one(D& d) {
  A& r = d;
  A* p = &d;
  return d.a + d.f() + r.a + p->a + D::s;
}
struct E : virtual A { int f() { return 2; } int a; };
struct F : B, E {};
int dominated(F& x) { return x.f() + x.a; }
struct P : private virtual A {};
struct Q : P, C {};
int accessible(Q& q) { A& r = q; return r.a + q.a; }
// The most derived class names an indirect virtual base in its mem-initializers ([class.base.init]/2).
struct I { int i; I(int x) : i(x) {} };
struct J : virtual I { J() : I(1) {} };
struct K : virtual I { K() : I(2) {} };
struct L : J, K { L() : I(3), J(), K() {} };
template <class T> struct TJ : virtual T { TJ() : T(4) {} };
struct M : TJ<I> { M() : I(5) {} };
// A pure virtual function of a virtual base, overridden on one path ([class.abstract]).
struct G { virtual int g() = 0; };
struct H : virtual G { int g() override { return 3; } };
struct N : H, virtual G {};
static_assert(__is_abstract(G) && !__is_abstract(H) && !__is_abstract(N) && __is_polymorphic(N));
// An override through two polymorphic bases ([class.virtual]/2).
struct R { virtual ~R() {} };
struct S : virtual R { ~S() override {} };
struct T : virtual R { ~T() override {} };
struct U : S, T { ~U() override {} };
