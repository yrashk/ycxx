// #1595: [expr.const], [temp.inst]/7:
// Reading an undefined variable template specialization in a constant expression is ill-formed
// (not usable in constant expressions, not an internal IR error).

template <class T>
extern const int w;
static_assert(w<int> == 8);  //! error

struct N {
  template <class T>
  static const int m;
};
static_assert(N::m<int> == 8);  //! error

template <class U>
struct S {
  template <class T>
  static const U m;
};
static_assert(S<char>::m<int> == 8);  //! error

template <class T>
extern const int w<T*>;
static_assert(w<int*> == 8);  //! error

template <class T>
extern int& r;
static_assert(&r<int> != nullptr);  //! error

// Non-bool partial specialization with dependent member type in short-circuited conjunction.
template <bool>
struct BoolResult {};
template <class T>
constexpr bool AlwaysFalse = false;
struct NotBool {};
template <class T>
struct BoxNotBool {
  using type = NotBool;
};
template <class T>
extern bool p_bad;
template <class T>
extern typename BoxNotBool<T>::type p_bad<T*>;
template <class T> using BadConjunction = BoolResult<AlwaysFalse<T> && p_bad<T>>; using BadUse = BadConjunction<int*>;  //! error
