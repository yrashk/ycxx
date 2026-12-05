void log(int v);
struct A {
  int a;
  A(int v = 1) : a(v) { log(10 + v); }
  ~A() { log(20 + a); }
};
// Its constructor and destructor are the peer's.
struct B : virtual A {
  int b;
  B();
  ~B();
};
// The test's, as are `D`'s.
struct C : virtual A {
  int c;
  C();
  ~C();
};
struct D : B, C {
  int d;
  D();
  ~D();
};
// The peer's: it passes `D`'s base-object constructor and destructor its sub-VTT of `E`'s VTT.
struct E : D {
  int e;
  E();
  ~E();
};
E* make_e();
void destroy_e(E* e);
// Through the vbase offsets of each table the object's vptrs point to.
int peer_reads(D& d);
