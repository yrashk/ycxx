// #2647: a call of a static member function of the current instantiation in a member's
// declaration is a template argument, which must be a converted constant expression
// ([temp.arg.nontype]/1, [expr.const]): calling a function that is not constexpr is an error.
// GCC 16.2 reports it at the template's definition, Clang 23 in the specialization that declares
// the member ([temp.inst]/3, [temp.res.general]/6).
template <class T, int N> struct arr { T v[N]; };
template <class E> struct M {
  static int rank() { return E::r; }
  int f(const arr<int, rank()>& a) const; //! error
};
struct E2 { static constexpr int r = 2; };
M<E2> m;
