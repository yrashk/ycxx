// #3215: `operator++(int)` is not a candidate for the prefix form ([over.inc]/1).
struct OnlyPostfix {
  OnlyPostfix operator++(int) { return *this; }
};
void f(OnlyPostfix x) { ++x; } //! error
