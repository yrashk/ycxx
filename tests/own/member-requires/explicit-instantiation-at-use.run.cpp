// #2178: an explicit instantiation definition instantiates only the members whose clauses are
// satisfied ([temp.explicit]/10); checking them substitutes nothing of the unsatisfied `g`'s body.
// EXIT: 0
template <class T> struct Size;
template <class T> constexpr int size_v = Size<T>::value;
template <class T> concept Small = sizeof(T) < 8;
template <class T> concept Big = sizeof(T) >= 8;
template <class U> struct A {
  int f() requires Small<U> { return 2; }
  int g() requires Big<U> { return size_v<U>; }
  int f() requires Big<U> { return 5; }
};
template struct A<int>;
int main() {
  A<int> a;
  A<long> b;
  return a.f() + b.f() == 7 ? 0 : 1;
}
