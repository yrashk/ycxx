// #256: a used specialization's instantiated initializer is checked with the class's arguments
// ([temp.inst]/4).
template <class T> struct S { static int value; };
template <class T> int S<T>::value = T::missing;  //! error
int main() { return S<int>::value; }
