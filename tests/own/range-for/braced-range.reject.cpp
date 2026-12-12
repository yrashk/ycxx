// #3717: the elements of a braced for-range-initializer each deduce U of
// std::initializer_list<U> and must agree; `{}` and a nested list deduce nothing
// ([stmt.ranged]/1, [dcl.type.auto.deduct]/2.1, [temp.deduct.call]/1).
#include <initializer_list>

void mixed() { for (int x : {1, 2.0}) (void)x; } //! error
void empty() { for (int x : {}) (void)x; } //! error
void nested() { for (auto x : {{1}, {2}}) (void)x; } //! error

int main() { return 0; }
