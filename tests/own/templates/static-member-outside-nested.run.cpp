// #256: the static data members of a class template in a namespace and of a partial
// specialization, defined outside their classes ([temp.static], [temp.spec.partial.member]).
// A member class's (`Outer<T>::Inner::k`) waits on #1187.
// EXIT: 0
namespace ns {
template <class T> struct Outer { static int k; };
template <class T> int Outer<T>::k = int(sizeof(T)) * 3;
}
template <class T> struct P { static int which; };
template <class T> int P<T>::which = 1;
template <class T> struct P<T*> { static int which; };
template <class T> int P<T*>::which = 2;
int main() {
  return ns::Outer<short>::k == 6 && P<int>::which == 1 && P<int*>::which == 2 ? 0 : 1;
}
