// #308: [over.match.best.general]/2.7 prefers a constructor of the class to one it inherits when
// the parameters for the arguments have the same types: `D d;` is D's implicit default
// constructor, not `A(int = 4)`. A derived constructor template with the same template-head and
// parameters hides the base's ([namespace.udecl]/11).
struct A {
  int v;
  A(int x = 4) : v(x) {}
};
struct D : A {
  using A::A;
};
struct B : A {
  using A::A;
  B() : A(9) {}
};

struct P {
  int v;
  template <class T> P(T, int) : v(1) {}
};
struct Q : P {
  using P::P;
  template <class T> Q(T, int) : P(0, 0) { v = 2; }
};

int main() {
  D d;
  B b;
  Q q(1.0, 2);
  return d.v == 4 && b.v == 9 && q.v == 2 ? 0 : 1;
}
