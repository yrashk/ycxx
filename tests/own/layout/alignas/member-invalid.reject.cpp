// [dcl.align]/2: an alignment that is not a power of two, found when a member class of a class
// template is instantiated, and [temp.variadic]/5: a pack expansion whose pattern names no
// pack (#303).
template <int N> struct Outer {
  struct alignas(N) Unit { char value; }; //! error
};
Outer<3>::Unit unit;

template <class T> struct NoPack {
  alignas(int...) char value; //! error
};
