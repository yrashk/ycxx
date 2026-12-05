// #340: a member class template defined outside its class ([temp.mem]/1, [class.pre]/3) must
// be declared there with the same template-head ([temp.over.link]/6), defined once
// ([basic.def.odr]/1), and keeps the access of its declaration ([class.access]/6).
struct A {
  template <class T> struct M;
  template <class T> struct D {};
};
template <class T> struct A::Nope {}; //! error
// GCC 16.2 accepts the mismatched head until a use (compatibility: member-class-template-head).
template <int N> struct A::M {}; //! error[ycxx]  //! error[clang]
template <class T> struct A::D {}; //! error

class P {
  template <class T> struct M;
};
template <class T> struct P::M { T t; };
P::M<int> hidden; //! error

struct B {
  template <class T = int> struct M;
};
// GCC 16.2 accepts the repeated default (compatibility: member-class-template-default-repeated).
template <class T = int> struct B::M {}; //! error[ycxx]  //! error[clang]

namespace other {
template <class T> struct ::A::M {}; //! error
}
