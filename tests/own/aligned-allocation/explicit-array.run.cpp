// [basic.stc.dynamic.allocation], [new.delete.array]. The aligned array
// allocation and deallocation overloads can be called directly.
#include <new>

int main() {
  constexpr auto alignment = static_cast<std::align_val_t>(128);
  void* storage = ::operator new[](256, alignment);
  const bool aligned = storage && reinterpret_cast<unsigned long>(storage) % 128 == 0;
  ::operator delete[](storage, alignment);
  return aligned ? 0 : 1;
}
