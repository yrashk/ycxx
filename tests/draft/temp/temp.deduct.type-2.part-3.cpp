#include <type_traits>

template<class T>
struct A {
  using B = T;
};

template<class T>
T select(typename A<T>::B, A<T>);

static_assert(std::is_same_v<decltype(select(4L, A<int>{})), int>);
static_assert(std::is_same_v<decltype(select(4, A<long>{})), long>);
