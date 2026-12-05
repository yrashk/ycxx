// [temp.local]/5: qualification by a namespace names the template.
namespace N {
template<class T> struct X {
  X* injected;
  N::X<T>* explicit_specialization;
  N::X* missing_arguments;  //! error
};
}

namespace M {
template<class T> struct Y {
  constexpr Y(T) {}
};
}
M::Y deduced(1);
