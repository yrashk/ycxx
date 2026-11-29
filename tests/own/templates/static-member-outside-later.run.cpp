// #256: a use before the definition outside the class instantiates it at the end of the
// translation unit ([temp.point]/7); an explicit specialization replaces it for its arguments
// ([temp.expl.spec]).
// EXIT: 0
template <class T> struct Counter {
  static int count;
  static void bump() { ++count; }
};
int twice() {
  Counter<int>::bump();
  Counter<int>::bump();
  return Counter<int>::count;
}
template <class T> int Counter<T>::count = 40;
template <> int Counter<char>::count = 1;
int main() {
  Counter<char>::bump();
  return twice() == 42 && Counter<char>::count == 2 ? 0 : 1;
}
