// #256: a definition outside the class is instantiated only for a specialization that uses the
// member, so an initializer ill-formed for other arguments is no error ([temp.inst]/4).
template <class T> struct S {
  static int value;
  static int fine;
};
template <class T> int S<T>::value = T::missing;
template <class T> int S<T>::fine = 1;
struct Has { static constexpr int missing = 3; };
int main() { return S<int>::fine + S<Has>::value - 4; }
