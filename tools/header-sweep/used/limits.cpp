#include <limits>
#include <cstdint>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    CHECK(std::numeric_limits<int>::max() == 2147483647);
    CHECK(std::numeric_limits<int>::min() == -2147483647 - 1);
    CHECK(std::numeric_limits<std::uint8_t>::max() == 255);
    CHECK(std::numeric_limits<unsigned>::is_signed == false);
    CHECK(std::numeric_limits<double>::epsilon() > 0 && std::numeric_limits<double>::epsilon() < 1e-10);
    CHECK(std::numeric_limits<double>::has_infinity);
    double inf = std::numeric_limits<double>::infinity();
    CHECK(inf > std::numeric_limits<double>::max());
    double nan = std::numeric_limits<double>::quiet_NaN();
    CHECK(nan != nan);
    CHECK(std::numeric_limits<float>::digits == 24 && std::numeric_limits<long long>::digits == 63);
    CHECK(std::numeric_limits<double>::lowest() < 0);
    return 0;
}
