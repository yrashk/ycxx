// [temp.deduct.call]/1: each element of a braced list deduces P' of std::initializer_list<P'>
// on its own, so the elements must agree; `{}` and nested lists deduce nothing, and any other
// parameter is a non-deduced context (#329, #231).
#include <initializer_list>

template <class T> int count(std::initializer_list<T> l) { return int(l.size()); }
template <class T> int one(T) { return 1; }

int conflicting = count({1, 2.0}); //! error
int empty = count({}); //! error
int nested = count({{1}, {2}}); //! error
int undeduced = one({1}); //! error
int not_viable = one<int>({1, 2}); //! error

int main() { return 0; }
