// [expr.new]/30: a selected deallocator for failed initialization must be non-deleted.
// XFAIL: gcc GCC 16.2 accepts an allocation with a deleted usual cleanup deallocator (#2719).
struct Object {
  Object();
  static void operator delete(void*) = delete;
};

Object* make() {
  return new Object; //! error
}
