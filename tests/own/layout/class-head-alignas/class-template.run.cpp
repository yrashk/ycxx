// [dcl.align], [basic.align]: objects and arrays of class template specializations with a
// dependent class-head alignment (#303).
// EXIT: 0
template <class T> struct alignas(T) Slot { char c; };
template <class T, unsigned long N> struct Row { Slot<T> slots[N]; };
Slot<long> global;

int main() {
  Slot<long> local[3];
  Row<int, 2> row;
  local[1].c = 4;
  row.slots[1].c = 5;
  const auto address = reinterpret_cast<unsigned long>(&local[1]);
  const auto global_address = reinterpret_cast<unsigned long>(&global);
  if (address % 8 != 0 || global_address % 8 != 0) return 1;
  if (sizeof local != 24 || sizeof row != 8 || alignof(Row<int, 2>) != 4) return 2;
  return local[1].c + row.slots[1].c == 9 ? 0 : 3;
}
