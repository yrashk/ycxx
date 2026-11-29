// #310 [class.member.lookup]/6, [class.access.base], [expr.static.cast]/11, [class.derived.general]/1.
struct A { int a; int f(); };
struct NV : A {};
struct VB : virtual A { int f(); };
struct D : NV, VB {};
int both(D& d) {
  int r = d.a;      //! error
  return r + d.f(); //! error
}
struct P : private virtual A {};
struct E : P {};
int hidden(E& e) { A& r = e; return r.a; } //! error
VB* down(A* p) { return static_cast<VB*>(p); } //! error
struct X : virtual virtual A {}; //! error
