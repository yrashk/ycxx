// #310 [class.base.init]/7, [class.mi]: the most derived class constructs its virtual base once.
// EXIT: 0
struct A { int a = 1; virtual ~A() {} };
struct B : virtual A { int b = 2; };
struct C : virtual A { int c = 3; };
struct D : B, C { D() { a = 4; } };
int main() {
  D d;
  A& r = d;
  C& c = d;
  return r.a + c.a + d.b + d.c - 13;
}
