void log(int v);
struct A {
  int a;
  A(int v = 1) : a(v) { log(10 + v); }
  ~A() { log(20 + a); }
};
struct X {
  int x = 2;
  X() { log(50); }
  ~X() { log(60); }
};
// Its constructor and destructor are the test's: the complete-object ones construct and destroy
// `A`; the base-object ones take a VTT and leave `A` to the most derived class.
struct B : X, virtual A {
  int b;
  B();
  B(int k);
  B(const B& other);
  ~B();
};
// The peer's: a class that derives from `B` calls `B`'s base-object entries.
struct D : B {
  int d;
  D();
  D(int k);
  ~D();
};
D* make_d();
D* make_d(int k);
D* copy_d(const D& d);
void destroy_d(D* d);
B* make_b_in_peer();
int peer_reads(B& b);
void destroy_b(B* b);
