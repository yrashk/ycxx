#include <sstream>
#include <string>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::ostringstream os;
    os << "x=" << 10 << ", y=" << 2.5;
    CHECK(os.str() == "x=10, y=2.5");
    std::istringstream is("3 4 5");
    int a, b, c;
    is >> a >> b >> c;
    CHECK(a + b + c == 12);
    std::istringstream lines("one\ntwo\nthree");
    std::vector<std::string> v;
    for (std::string l; std::getline(lines, l);) v.push_back(l);
    CHECK(v.size() == 3 && v[1] == "two");
    std::stringstream ss;
    ss << 255;
    int n = 0;
    ss >> n;
    CHECK(n == 255);
    std::istringstream csv("a,b,,c");
    int fields = 0;
    for (std::string f; std::getline(csv, f, ',');) ++fields;
    CHECK(fields == 4);
    std::ostringstream big;
    for (int i = 0; i < 1000; ++i) big << i;
    CHECK(big.str().size() == 2890);
    return 0;
}
