// #2178: the mappings of a member's clause are substituted only where the member is used, and
// then in order ([temp.inst]/17, [temp.constr.op]/3): `f`'s `Sized<U>` after a satisfied
// disjunct and the unused `g`'s clause never instantiate `size_v<int>`, whose `Size<int>` is
// incomplete.
// EXIT: 0
template <class T> struct Size;
template <class T> constexpr int size_v = Size<T>::value;
template <int N> struct Seq {};
template <class T, class S> concept Fits = sizeof(S) > 0;
template <class T> concept Sized = Fits<int, Seq<size_v<T>>>;
template <class T> concept Small = sizeof(T) < 8;
template <class U> struct A {
  int f() requires Small<U> || Sized<U> { return 2; }
  int g() requires Sized<U> { return 3; }
  int h() { return 1; }
};
int main() {
  A<int> a;
  return a.h() + a.f() == 3 ? 0 : 1;
}
