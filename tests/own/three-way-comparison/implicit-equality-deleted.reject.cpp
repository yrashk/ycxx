// [class.compare.default]/5: a defaulted `<=>` declares an `==` even when it is itself deleted;
// [class.eq], [class.compare.default]/2: with a reference member that `==` is deleted too, and
// selecting it is ill-formed ([dcl.fct.def.delete]).
#include "inputs/compare.hpp"

struct R {
    int& r;
    auto operator<=>(const R&) const = default;
};

bool f(const R& a, const R& b) {
    return a == b;  //! error
}
