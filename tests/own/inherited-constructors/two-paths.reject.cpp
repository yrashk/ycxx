// #308: the same base constructor inherited along two paths gives two candidates, and neither is
// better ([class.inhctor.init]/3, example 3; [over.match.best]).
struct A {
  A(int);
};
struct B : A {
  using A::A;
};
struct C1 : B {
  using B::B;
};
struct C2 : B {
  using B::B;
};
struct D1 : C1, C2 {
  using C1::C1;
  using C2::C2;
};
D1 d1(0); //! error
