#include <ostream>
#include <sstream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
struct P { int x, y; };
std::ostream& operator<<(std::ostream& os, const P& p) { return os << '(' << p.x << ',' << p.y << ')'; }
int main() {
    std::ostringstream os;
    os << 1 << ' ' << -2L << ' ' << 3u << ' ' << 4.5 << ' ' << 'c' << ' ' << "str" << ' ' << std::string("s2");
    CHECK(os.str() == "1 -2 3 4.5 c str s2");
    os.str("");
    os << P{1, 2} << std::endl;
    CHECK(os.str() == "(1,2)\n");
    os.str("");
    os.put('a').write("bcd", 2);
    CHECK(os.str() == "abc");
    os << std::ends;
    CHECK(os.str().size() == 4);
    os.str("");
    const void* np = nullptr;
    os << true << nullptr;
    CHECK(os.str() == "1nullptr");
    (void)np;
    return 0;
}
