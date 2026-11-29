// The peer of static-member-outside-abi.run.cpp: the same templates and uses of the
// specializations the test also instantiates. Both units' definitions are weak; the linker
// resolves both units' uses to one object.
template <class T> struct X { static int n; };
template <class T> int X<T>::n = 5;
struct id { int n = 7; };
template <class C, class O> struct NP { static id i; };
template <class C, class O> id NP<C, O>::i;
template <class C> struct S { template <class T> static int m; };
template <class C> template <class T> int S<C>::m = sizeof(T) + sizeof(C);
void peer_bump() {
  ++X<int>::n;
  ++NP<char, int>::i.n;
  ++S<int>::m<char>;
}
int peer_sum() { return X<int>::n + NP<char, int>::i.n + S<int>::m<char>; }
