// #256: a static data member of a class template defined outside the class is instantiated for
// each specialization that uses it ([temp.static], [temp.inst]/4), with the class's arguments
// bound in its initializer.
// EXIT: 0
template <class T> struct X {
  static int n;
  static const int c;
};
template <class T> int X<T>::n = 5;
template <class T> const int X<T>::c = sizeof(T);
struct id { int n = 7; };
template <class C, class O> struct NP { static id i; };
template <class C, class O> id NP<C, O>::i;
int main() {
  X<int>::n += 1;
  if (X<int>::n != 6 || X<long>::n != 5 || X<char>::c != 1 || X<long>::c != 8) return 1;
  NP<char, int>::i.n += 1;
  return NP<char, int>::i.n == 8 && NP<int, char>::i.n == 7 ? 0 : 2;
}
