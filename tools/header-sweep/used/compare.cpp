#include <compare>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Version {
    int major, minor;
    auto operator<=>(const Version&) const = default;
};
int main() {
    Version a{1, 2}, b{1, 3};
    CHECK(a < b && b > a && a != b && a == Version{1, 2});
    CHECK((a <=> b) == std::strong_ordering::less);
    CHECK(std::is_lt(a <=> b) && std::is_gteq(b <=> a));
    auto c = 1.0 <=> 2.0;
    CHECK(c == std::partial_ordering::less);
    CHECK(std::compare_three_way{}(3, 3) == 0);
    std::weak_ordering w = std::strong_ordering::greater;
    CHECK(w > 0);
    return 0;
}
