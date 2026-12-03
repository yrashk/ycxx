// #256: a const static data member initialized in its class template is defined outside it
// without an initializer, and has the class's value ([class.static.data]/4); a constexpr one may
// be redeclared there ([depr.static.constexpr]). Their addresses name one object.
// EXIT: 0
template <class T> struct X {
  static const int k = 5;
  static constexpr int z = 2;
};
template <class T> const int X<T>::k;
template <class T> constexpr int X<T>::z;
static_assert(X<int>::k == 5 && X<char>::z == 2);
const int* k_address() { return &X<int>::k; }
int main() { return *k_address() + *&X<char>::z == 7 && k_address() == &X<int>::k ? 0 : 1; }
