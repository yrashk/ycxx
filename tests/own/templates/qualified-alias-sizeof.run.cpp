// `sizeof` and `alignof` of a namespace's alias template-id whose target is a dependent member
// type: the operand is a type-id ([expr.sizeof], [dcl.ambig.res]/2, [temp.alias], #1815).
namespace n {
template <class T> struct R { using type = T; };
template <class T> using R_t = typename R<T>::type;
namespace m {
template <class T> using Ptr = typename R<T*>::type;
}
}
template <class O> unsigned long f() { return 2 * sizeof(n::R_t<O>); }
template <class O> unsigned long g() { return sizeof(::n::m::Ptr<O>) + alignof(n::R_t<O>); }
template <class O> constexpr unsigned long h = sizeof(n::R_t<O>[3]);

int main() {
  if (f<int>() != 8) return 1;
  if (g<int>() != sizeof(int*) + alignof(int)) return 2;
  if (h<short> != 6) return 3;
  return 0;
}
