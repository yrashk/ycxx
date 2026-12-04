// The implicit move constructor ([class.copy.ctor]/8, /14, #244): declared when the class has no
// user-declared copy or move constructor, copy or move assignment or destructor, it moves each
// base and member with that subobject's own move constructor; an lvalue still selects the copy.
struct D {
  int v = 0;
  D() {}
  D(D&& o) : v(o.v + 100) {}
  D(const D& o) : v(o.v) {}
};
struct MoveOnly {
  int v = 0;
  MoveOnly() {}
  MoveOnly(MoveOnly&& o) : v(o.v + 100) {}
};
template <class T> T&& move(T& t) { return static_cast<T&&>(t); }

struct Member { D d; };
struct Base : D { int k = 7; };
struct Elements { D d[2]; };
struct Nested { Member m; int k = 0; };
struct MoveOnlyBase : MoveOnly {};
template <class T> struct Box { T t; };
// A copy assignment suppresses the implicit move: an rvalue copies.
struct Assigns { D d; Assigns() {} Assigns& operator=(const Assigns&) { return *this; } };

Member make() {
  Member m;
  return m;  // [class.copy.elision]/3: the local is moved from, unless elided
}

int main() {
  Member a;
  if (Member b(move(a)); b.d.v != 100) return 1;
  if (Member c(a); c.d.v != 0) return 2;  // the copy
  Base e;
  if (Base f(move(e)); f.v != 100 || f.k != 7) return 3;
  Elements g;
  if (Elements h(move(g)); h.d[0].v != 100 || h.d[1].v != 100) return 4;
  Nested i;
  if (Nested j(move(i)); j.m.d.v != 100) return 5;
  MoveOnlyBase k;
  if (MoveOnlyBase l(move(k)); l.v != 100) return 6;
  Box<D> m;
  if (Box<D> n(move(m)); n.t.v != 100) return 7;
  Box<MoveOnly> o;
  if (Box<MoveOnly> p(move(o)); p.t.v != 100) return 8;
  struct Local { D d; } q;
  if (Local r(move(q)); r.d.v != 100) return 9;
  Assigns s;
  if (Assigns t(move(s)); t.d.v != 0) return 10;
  if (Member u = make(); u.d.v != 0 && u.d.v != 100) return 11;
  return 0;
}
