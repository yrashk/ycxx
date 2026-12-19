namespace operators {
struct Number { int value; };
int operator+(Number a, Number b) { return a.value + b.value; }
bool operator==(Number a, Number b) { return a.value == b.value; }
}

using Size = decltype(sizeof(0));
void* operator new(Size, int* slot) noexcept { return slot; }
void* operator new[](Size, int* slot) noexcept { return slot; }
void operator delete(void*, int*) noexcept {}
void operator delete[](void*, int*) noexcept {}

namespace api {
using operators::operator+, operators::operator==;
using ::operator new, ::operator new[], ::operator delete, ::operator delete[];
}

int main() {
  operators::Number first{18}, second{24};
  if (api::operator+(first, second) != 42 || api::operator==(first, second)) return 1;
  int slot;
  void* scalar = api::operator new(sizeof(slot), &slot);
  void* array = api::operator new[](sizeof(slot), &slot);
  api::operator delete(scalar, &slot);
  api::operator delete[](array, &slot);
  return scalar != &slot || array != &slot;
}
