// The oracle's unit for across-units.run.cpp: its explicit instantiation definitions, and
// uses of the test unit's.
template <class T> int which(T) { return 2; }
template int which<int>(int);

template <class T> struct Box { int which(); };
template <class T> int Box<T>::which() { return 2; }
template int Box<int>::which();

template <class T> int made(T v);
extern template int made<int>(int);
template <class T> struct Made { int get(); };
extern template int Made<long>::get();

extern "C" int peer_check() {
  if (made(4) != 12) return 3;
  if (Made<long>{}.get() != 18) return 4;
  return 0;
}
