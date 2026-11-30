// A using-enum-declarator names a non-dependent type ([enum.udecl]/1, #1816): neither a member
// of a dependent class nor an enumeration of the current instantiation.
template <class T> struct S {
  enum class M { a, b = 4 };
  using enum M; //! error
};
template <class T> struct R {
  using enum T::E; //! error
};
