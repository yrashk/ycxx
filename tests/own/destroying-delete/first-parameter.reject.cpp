// [basic.stc.dynamic.deallocation]/2: a destroying operator delete of class C takes a C* first.
#include <new>

struct Other {};

struct Wrong {
  static void operator delete(int*, std::destroying_delete_t); //! error
};
struct OtherClass {
  void operator delete(Other*, std::destroying_delete_t); //! error
};
struct Right {
  void operator delete(Right*, std::destroying_delete_t);
};
