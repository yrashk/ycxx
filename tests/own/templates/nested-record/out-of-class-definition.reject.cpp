// #1187: an out-of-class definition of a member class of a class template defines a member the
// class template declares ([class.pre]/3, [temp.mem.class]), once ([basic.def.odr]); a deleted
// assignment of the member class stays deleted in each specialization ([dcl.fct.def.delete]).
template <class T> struct O {
  struct S;
  struct D;
};
template <class T> struct O<T>::Missing { int x; }; //! error
template <class T> struct O<T>::S { int x; };
template <class T> struct O<T>::S { int y; }; //! error
template <class T> struct O<T>::D {
  int x;
  D& operator=(const D&) = delete;
};
int main() {
  O<int>::D a{1}, b{2};
  a = b; //! error
  return 0;
}
