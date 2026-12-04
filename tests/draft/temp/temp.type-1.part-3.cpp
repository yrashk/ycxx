#include <type_traits>
template<class T> struct X { };
template<class> struct Y { };
template<class T> using Z = Y<T>;
X<Y<int> > y;
X<Z<int> > z;

static_assert(std::is_same_v<decltype(y), decltype(z)>);
