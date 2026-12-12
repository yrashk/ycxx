#include <format>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct Point { int x, y; };
template <> struct std::formatter<Point> : std::formatter<std::string> {
    auto format(const Point& p, std::format_context& ctx) const {
        return std::formatter<std::string>::format(std::format("({}, {})", p.x, p.y), ctx);
    }
};
int main() {
    CHECK(std::format("{} + {} = {}", 2, 3, 5) == "2 + 3 = 5");
    CHECK(std::format("{:>6}|{:<4}|", "ab", 7) == "    ab|7   |");
    CHECK(std::format("{:08.3f}", 3.14159) == "0003.142");
    CHECK(std::format("{:x} {:#b} {:o}", 255, 5, 8) == "ff 0b101 10");
    CHECK(std::format("{1}{0}", "a", "b") == "ba");
    CHECK(std::format("{}", Point{1, 2}) == "(1, 2)");
    std::string out;
    std::format_to(std::back_inserter(out), "{}-{}", "x", true);
    CHECK(out == "x-true");
    CHECK(std::formatted_size("{:5}", 1) == 5);
    CHECK(std::format("{}", std::vector{1, 2, 3}) == "[1, 2, 3]");
    return 0;
}
