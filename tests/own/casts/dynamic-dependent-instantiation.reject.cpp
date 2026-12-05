// [expr.dynamic.cast]/1-2: a dependent dynamic_cast is checked when it is instantiated: a target
// that is not a pointer or reference to a class, and an operand that is not a pointer.
template <class T, class U> T cast(U u) {
  return dynamic_cast<T>(u); //! error
}
template <class T> T* pointer(int i) {
  return dynamic_cast<T*>(i); //! error
}
struct B { virtual ~B(); };
int* p = cast<int*>(static_cast<int*>(nullptr));
B* q = pointer<B>(0);
