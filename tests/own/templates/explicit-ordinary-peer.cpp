#include "explicit-ordinary-peer.h"

template<int Number> int Holder<Number>::read() const { return Number; }
template class Holder<31>;
template int Holder<19>::read() const;

namespace Named {
template<class T> int read(T value) { return int(value) + 11; }
}
template int Named::read(int);

template<class T> T numbers[2] = {T(7), T(13)};
template int numbers<int>[2];
