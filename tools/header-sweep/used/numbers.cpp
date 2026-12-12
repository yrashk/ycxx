#include <numbers>
#include <cmath>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    CHECK(std::fabs(std::numbers::pi - 3.141592653589793) < 1e-15);
    CHECK(std::fabs(std::numbers::e - 2.718281828459045) < 1e-15);
    CHECK(std::fabs(std::numbers::sqrt2 * std::numbers::sqrt2 - 2.0) < 1e-14);
    CHECK(std::fabs(std::numbers::phi - (1 + std::sqrt(5.0)) / 2) < 1e-15);
    float pf = std::numbers::pi_v<float>;
    CHECK(pf > 3.14f && pf < 3.15f);
    double area = std::numbers::pi * 2.0 * 2.0;
    CHECK(std::fabs(area - 12.566370614359172) < 1e-12);
    CHECK(std::fabs(std::numbers::ln2 - std::log(2.0)) < 1e-15);
    return 0;
}
