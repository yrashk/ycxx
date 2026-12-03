// #1794 [class.derived.general]/1: a class template's base-specifier-list has several bases, each
// laid out, found by lookup and converted to, one of them dependent. Unqualified names of the
// bases' members are #1793's; a polymorphic base beside another is in
// template-multiple-bases-polymorphic.accept.cpp.
// EXIT: 0
struct A { int a = 1; };
struct B { int b = 2; };
template <class T> class C : public A, public B {
public:
  int f() { return this->a + this->b; }
};
template <class T> struct D : T, B { int d = 4; int g() { return this->a + this->b + d; } };
int main() {
  C<int> c;
  D<A> d;
  B& b = d;
  A* a = &c;
  return c.f() == 3 && d.g() == 7 && b.b == 2 && a->a == 1 ? 0 : 1;
}
