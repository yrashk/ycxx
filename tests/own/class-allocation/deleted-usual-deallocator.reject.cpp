// [expr.delete]/10: the preferred unsized usual deallocator participates even if deleted.
using Size = decltype(sizeof(0));

struct Object {
  static void operator delete(void*) = delete;
  static void operator delete(void*, Size);
};

void destroy(Object* object) {
  delete object; //! error
}

// [class.dtor]/16 makes the same selection for a virtual destructor.
struct VirtualObject {
  virtual ~VirtualObject() {} //! error
  static void operator delete(void*) = delete;
  static void operator delete(void*, Size);
};
