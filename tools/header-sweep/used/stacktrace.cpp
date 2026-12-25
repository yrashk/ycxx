#include <stacktrace>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
[[gnu::noinline]] std::stacktrace capture() { return std::stacktrace::current(); }
int main() {
    auto st = capture();
    CHECK(!st.empty() && st.size() >= 2);
    CHECK(st[0] != std::stacktrace_entry{});
    std::string text = std::to_string(st);
    CHECK(!text.empty());
    auto copy = st;
    CHECK(copy == st);
    return 0;
}
