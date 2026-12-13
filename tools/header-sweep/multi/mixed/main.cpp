#include "shared.hpp"
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    auto t = tokens("one two  three a-much-longer-token-than-the-small-buffer");
    CHECK(t.size() == 4 && t[1] == "two" && t[3].size() == 41);
    CHECK(largest(t) == "two" && weight(t[0]) == 6);
    std::vector<int> v{3, 9, 4};
    CHECK(checked_index(v, 1) == 9 + 4 + 9);
    try {
        checked_index(v, 5);
        return 100;
    } catch (const std::out_of_range& e) {
        CHECK(std::string(e.what()) == "bad index");
    }
    return 0;
}
