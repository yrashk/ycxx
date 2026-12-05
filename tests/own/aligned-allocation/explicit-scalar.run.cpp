// [basic.stc.dynamic.allocation], [new.delete.single]. The explicit
// alignment arguments request storage and release it via the scalar overloads.
#include <new>

int main() {
  constexpr auto alignment = static_cast<std::align_val_t>(64);
  void* storage = ::operator new(64, alignment);
  const bool aligned = storage && reinterpret_cast<unsigned long>(storage) % 64 == 0;
  ::operator delete(storage, alignment);
  return aligned ? 0 : 1;
}
