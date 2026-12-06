// #308: the inheriting constructor calls the base constructor chosen where it is used, and access
// to it is checked there ([class.inhctor.init]/1, [namespace.udecl]/19): `main`, a friend of A,
// can use A's private constructor through D.
struct A {
  int v;

private:
  A(int x) : v(x) {}
  friend int main();
};
struct D : A {
  using A::A;
};

int main() {
  D d(3);
  return d.v == 3 ? 0 : 1;
}
