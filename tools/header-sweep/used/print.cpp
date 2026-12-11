#include <print>
#include <string>
#include <cstdio>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::print("hello {}\n", "world");
    std::println("{} + {} = {}", 1, 2, 3);
    std::println(stderr, "to stderr {:>4}", 7);
    std::string name = "ycxx";
    std::print(stdout, "{:*^10}\n", name);
    std::println();
    CHECK(std::fflush(stdout) == 0);
    return 0;
}
