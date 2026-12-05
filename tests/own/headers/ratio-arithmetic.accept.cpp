// [ratio.arithmetic], [ratio.comparison]: <ratio> compiles alone and its arithmetic and
// comparisons are constants (libycxx computes them with a class-valued template parameter).
#include <ratio>

using Product = std::ratio_multiply<std::ratio<24>, std::ratio<3600>>;
using Quotient = std::ratio_divide<std::ratio<1, 2>, std::ratio<1, 4>>;
using Sum = std::ratio_add<std::ratio<1, 2>, std::ratio<1, 3>>;
using Difference = std::ratio_subtract<std::ratio<1, 2>, std::ratio<1, 3>>;

static_assert(Product::num == 86400 && Product::den == 1);
static_assert(Quotient::num == 2 && Quotient::den == 1);
static_assert(Sum::num == 5 && Sum::den == 6);
static_assert(Difference::num == 1 && Difference::den == 6);
static_assert(std::ratio_less<std::ratio<1, 3>, std::ratio<1, 2>>::value);
static_assert(std::ratio_equal<std::ratio<2, 4>, std::ratio<1, 2>>::value);
static_assert(std::milli::num == 1 && std::milli::den == 1000);
