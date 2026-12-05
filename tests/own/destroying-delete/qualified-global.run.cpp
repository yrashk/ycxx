// [expr.delete]. Global qualification bypasses class deallocation lookup,
// even when the class's destroying deallocation function is inaccessible.
// XFAIL: ycxx does not support class destroying deallocation (#293).
#include <new>

int destructions;

struct Element {
  ~Element() { ++destructions; }

private:
  static void operator delete(Element*, std::destroying_delete_t) noexcept;
};

int main() {
  auto* element = ::new Element;
  ::delete element;
  return destructions != 1;
}
