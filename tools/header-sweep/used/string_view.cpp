#include <string_view>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
using namespace std::string_view_literals;
int count_words(std::string_view s) {
    int n = 0;
    while (!s.empty()) {
        auto p = s.find_first_not_of(' ');
        if (p == std::string_view::npos) break;
        s.remove_prefix(p);
        ++n;
        auto e = s.find(' ');
        s.remove_prefix(e == std::string_view::npos ? s.size() : e);
    }
    return n;
}
int main() {
    std::string_view sv = "hello world";
    CHECK(sv.size() == 11 && sv.substr(6) == "world" && sv.front() == 'h');
    CHECK(sv.starts_with("hell") && sv.ends_with("ld"sv) && sv.contains('w'));
    CHECK(count_words("  a bb  ccc ") == 3);
    std::string owned{sv.substr(0, 5)};
    CHECK(owned == "hello" && std::string_view(owned) == sv.substr(0, 5));
    CHECK(sv.find('o') == 4 && sv.rfind('o') == 7 && sv.compare("hello") > 0);
    return 0;
}
