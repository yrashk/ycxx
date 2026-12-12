// [expr.prim.id.qual], [class.free]: class allocation functions have qualified names.
#include <cstdlib>

using Size = decltype(sizeof(0));
Size allocated;
int released;

namespace alloc {
struct Base {
  static void* operator new(Size n) {
    allocated = n;
    return std::malloc(n);
  }
  static void operator delete(void* p) {
    released = p ? 1 : -1;
    std::free(p);
  }
  static void* operator new[](Size n) {
    allocated = n;
    return std::malloc(n);
  }
  static void operator delete[](void* p) {
    released = p ? 2 : -1;
    std::free(p);
  }
};

struct Derived : Base {
  int value = 11;
  static void* operator new(Size n) { return Base::operator new(n); }
  static void operator delete(void* p) { Base::operator delete(p); }
};
}

int main() {
  auto* object = new alloc::Derived;
  if (object->value != 11 || allocated != sizeof(alloc::Derived)) return 1;
  delete object;
  if (released != 1) return 2;
  alloc::Base::operator delete[](alloc::Base::operator new[](7));
  return allocated == 7 && released == 2 ? 0 : 3;
}
