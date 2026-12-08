#include "explicit-ordinary-peer.h"

extern template class Holder<31>;
extern template int Holder<19>::read() const;
extern template int Named::read(int);
template<class T> extern T numbers[2];

int main() {
  if (Holder<31>{}.read() != 31) return 1;
  if (Holder<19>{}.read() != 19) return 2;
  if (Named::read(23) != 34) return 3;
  if (numbers<int>[0] != 7 || numbers<int>[1] != 13) return 4;
  return 0;
}
