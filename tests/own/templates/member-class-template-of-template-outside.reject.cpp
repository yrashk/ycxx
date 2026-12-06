// #340: a member class template of a class template, defined outside it after both heads
// ([temp.mem]/1, [temp.mem.class]), must be declared in the class with the same template-head
// ([temp.over.link]/6), is defined once ([basic.def.odr]/1), gives its default arguments once
// ([temp.param]/12), keeps the access of its declaration ([class.access]/6), and is named through
// the current instantiation ([temp.dep.type]/1).
template <int P> struct A {
  template <class T> struct M;
  template <class T> struct D {};
  template <class T = int> struct F;
};
template <int P> template <class T> struct A<P>::Nope {}; //! error
// GCC 16.2 accepts the mismatched head until a use (compatibility: member-class-template-head).
template <int P> template <int N> struct A<P>::M {}; //! error[ycxx]  //! error[clang]
template <int P> template <class T> struct A<P>::D {}; //! error
template <int P> template <class T> struct A<P + 1>::M {}; //! error
template <int P> template <class T = int> struct A<P>::F {}; //! error
template <int P> template <class T> template <class U> struct A<P>::M {}; //! error

template <int P> class B {
  template <class T> struct M;
};
template <int P> template <class T> struct B<P>::M { T t; };
B<1>::M<int> hidden; //! error
