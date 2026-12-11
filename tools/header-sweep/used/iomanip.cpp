#include <iomanip>
#include <sstream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::ostringstream os;
    os << std::setw(5) << 42 << '|' << std::left << std::setw(4) << 7 << '|';
    CHECK(os.str() == "   42|7   |");
    os.str("");
    os << std::fixed << std::setprecision(2) << 3.14159;
    CHECK(os.str() == "3.14");
    os.str("");
    os << std::hex << std::setfill('0') << std::right << std::setw(4) << 255;
    CHECK(os.str() == "00ff");
    os.str("");
    os << std::quoted("say \"hi\"");
    CHECK(os.str() == "\"say \\\"hi\\\"\"");
    std::istringstream is("\"two words\" rest");
    std::string s;
    is >> std::quoted(s);
    CHECK(s == "two words");
    std::istringstream hs("1f");
    int v = 0;
    hs >> std::hex >> v;
    CHECK(v == 31);
    return 0;
}
