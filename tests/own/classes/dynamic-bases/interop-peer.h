// Shared by interop.run.cpp (ycxx) and interop-peer.cpp (Clang).
extern int trace;
struct E { int e = 10; };
struct A { virtual int a(); virtual ~A(); int x = 3; };
struct B { virtual int b(); virtual ~B(); int y = 4; };
struct C : A, B { int b() override; virtual int c(); ~C() override; int z = 5; };  // key C::b, here
struct D : E, B { int b() override; int d = 6; };       // key D::b, in the peer; E after B's vptr
struct F : E, protected C { int a() override; int own(); A* as_a() { return this; } };   // a nonpublic base
struct G : D, C { int b() override; };                  // key in the peer; nested secondaries
struct Y { virtual int y(); virtual ~Y(); int yv = 1; };
struct Z { virtual int z(); virtual ~Z(); int zv = 2; };
struct X : Y, Z { virtual void key(); int z() override; };   // key in the peer, X::z defined here
