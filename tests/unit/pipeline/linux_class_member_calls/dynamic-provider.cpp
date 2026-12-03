#include "dynamic.hpp"

Dynamic make_dynamic(unsigned long n) noexcept { return Dynamic(View{"d", n}); }
long take_dynamic(Dynamic d) noexcept { return d.get() * 10; }
long take_holds_dynamic(HoldsDynamic h) noexcept { return h.d.get() * 100 + h.k; }
