#include <cmath>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    CHECK(std::sqrt(16.0) == 4.0);
    CHECK(std::fabs(std::sin(0.0)) < 1e-12);
    CHECK(std::fabs(std::cos(0.0) - 1.0) < 1e-12);
    CHECK(std::pow(2.0, 10) == 1024.0);
    CHECK(std::floor(2.7) == 2.0 && std::ceil(2.1) == 3.0 && std::round(2.5) == 3.0);
    CHECK(std::abs(-3) == 3 && std::abs(-2.5) == 2.5);
    CHECK(std::isnan(std::nan("")) && std::isinf(HUGE_VAL));
    CHECK(std::fabs(std::hypot(3.0, 4.0) - 5.0) < 1e-12);
    CHECK(std::fmax(1.0, 2.0) == 2.0 && std::fmod(7.0, 3.0) == 1.0);
    CHECK(std::fabs(std::log(std::exp(1.5)) - 1.5) < 1e-12);
    CHECK(std::lerp(0.0, 10.0, 0.5) == 5.0);
    return 0;
}
