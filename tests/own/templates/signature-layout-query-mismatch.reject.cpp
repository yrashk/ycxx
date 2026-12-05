// A `sizeof(V)` argument in a signature is substituted with `V` deduced. `deduced`'s second
// parameter is a non-deduced context ([temp.deduct.type]/5.3): `V` is `int`, and `rep_impl<8>`
// does not convert to `rep_impl<4>`.
#include <cstddef>
template <std::size_t N>
struct rep_impl {};
template <class V>
int deduced(V, rep_impl<sizeof(V)>) { return 0; }
int a = deduced(1, rep_impl<8>());  //! error
