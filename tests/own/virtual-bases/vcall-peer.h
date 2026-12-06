// Polymorphic virtual bases split between the test and its Clang or GCC peer (#1780).
void log(int v);
// The peer's.
struct X { int xv = 1; virtual int x(); virtual ~X(); };
struct Y { int yv = 2; virtual int y(); virtual int z(); virtual ~Y(); };
struct V : X, Y {
  int v = 3;
  V();
  virtual ~V();
  virtual int vf();
};
struct A {
  int a = 4;
  virtual int f();
  virtual ~A();
};
// The test's: its table group, VTT and thunks, and its base-object constructor and destructor,
// which install the vptrs of `V`'s non-primary base `Y` through the VTT.
struct W : virtual A, virtual V {
  int w = 5;
  W();
  ~W() override;
  int f() override;
  int y() override;
};
// The peer's again: its construction table for `W` names the test's thunks, and its
// constructor and destructor call the test's base-object ones with a sub-VTT.
struct Z : W {
  int zz = 6;
  Z();
  ~Z() override;
  int x() override;
  int z() override;
};
W* peer_make_w();
Z* peer_make_z();
void peer_destroy(V* v);
int peer_calls(A& a, V& v, Y& y);
