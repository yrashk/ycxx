#include <charconv>
#include <cstring>
#include <system_error>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    char buf[32];
    auto r = std::to_chars(buf, buf + sizeof buf, 12345);
    CHECK(r.ec == std::errc{} && std::string_view(buf, r.ptr) == "12345");
    r = std::to_chars(buf, buf + sizeof buf, 255, 16);
    CHECK(std::string_view(buf, r.ptr) == "ff");
    int v = 0;
    const char* s = "-987xyz";
    auto p = std::from_chars(s, s + std::strlen(s), v);
    CHECK(p.ec == std::errc{} && v == -987 && *p.ptr == 'x');
    double d = 0;
    const char* ds = "3.25";
    auto q = std::from_chars(ds, ds + 4, d);
    CHECK(q.ec == std::errc{} && d == 3.25);
    r = std::to_chars(buf, buf + sizeof buf, 0.5);
    CHECK(std::string_view(buf, r.ptr) == "0.5");
    auto bad = std::from_chars(s + 4, s + 7, v);
    CHECK(bad.ec == std::errc::invalid_argument);
    return 0;
}
