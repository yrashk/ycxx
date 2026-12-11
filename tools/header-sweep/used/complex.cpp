#include <complex>
#include <cmath>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
using namespace std::complex_literals;
int main() {
    std::complex<double> z{3.0, 4.0};
    CHECK(std::abs(z) == 5.0);
    CHECK(z.real() == 3.0 && z.imag() == 4.0);
    auto w = z * std::conj(z);
    CHECK(w.real() == 25.0 && w.imag() == 0.0);
    auto i = 1.0i;
    CHECK(std::abs(i * i + 1.0) < 1e-12);
    auto e = std::exp(std::complex<double>{0.0, M_PI});
    CHECK(std::abs(e.real() + 1.0) < 1e-12);
    auto s = std::sqrt(std::complex<double>{-4.0, 0.0});
    CHECK(std::abs(s.imag() - 2.0) < 1e-12);
    CHECK(std::norm(z) == 25.0);
    return 0;
}
