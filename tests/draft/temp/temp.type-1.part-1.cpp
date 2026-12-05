#include <type_traits>
template<class E, int size> class buffer { /* ... */ };
buffer<char,2*512> x;
buffer<char,1024> y;

static_assert(std::is_same_v<decltype(x), decltype(y)>);
