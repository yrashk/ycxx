// A class whose direct nonvirtual base is also one of its virtual bases (#2511), split between
// the test and its Clang or GCC peer.
void log(int v);
struct A {
  int a;
  A(int v = 0);  // numbered by construction when `v` is 0
  A(const A& o);
  A& operator=(const A& o);
  ~A();
};
struct B : virtual A {
  int b = 2;
  B();
  int va();  // the virtual `A`'s value
};
struct D : A, B {  // two `A`s: the direct one and `B`'s virtual one
  int d = 4;
  D();
};
struct E : D {  // the peer's: it calls `D`'s base-object constructor and destructor
  int e = 5;
  E();
  ~E();
};
struct C : virtual A {
  int c = 6;
};
struct F : C, A, B {  // `A` direct, and virtual through `C` and `B`
  int f = 7;
};
// The peer's: `D`'s implicit copy and assignment, as the peer compiler emits them.
int peer_copy(const D& d);
int peer_assign(D& to, const D& from);
int peer_make();
