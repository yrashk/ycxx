#include <valarray>
#include <cmath>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::valarray<double> a{1.0, 2.0, 3.0, 4.0};
    std::valarray<double> b(2.0, 4);
    std::valarray<double> c = a * b + 1.0;
    CHECK(c[0] == 3.0 && c[3] == 9.0);
    CHECK(c.sum() == 24.0 && c.max() == 9.0 && c.min() == 3.0);
    std::valarray<double> r = std::sqrt(a * a);
    CHECK(r[2] == 3.0);
    std::valarray<double> evens = a[std::slice(1, 2, 2)];
    CHECK(evens.size() == 2 && evens[1] == 4.0);
    std::valarray<bool> mask = a > 2.0;
    std::valarray<double> big = a[mask];
    CHECK(big.size() == 2);
    a[a > 2.0] = 0.0;
    CHECK(a.sum() == 3.0);
    auto shifted = a.shift(1);
    CHECK(shifted[0] == 2.0);
    return 0;
}
