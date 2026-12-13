#include <locale>
#include <sstream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::locale loc = std::locale::classic();
    CHECK(loc.name() == "C");
    CHECK(std::isalpha('x', loc) && !std::isdigit('x', loc) && std::isspace(' ', loc));
    CHECK(std::toupper('a', loc) == 'A' && std::tolower('Q', loc) == 'q');
    const auto& ct = std::use_facet<std::ctype<char>>(loc);
    std::string s = "MixEd";
    ct.tolower(s.data(), s.data() + s.size());
    CHECK(s == "mixed");
    CHECK(std::has_facet<std::numpunct<char>>(loc));
    CHECK(std::use_facet<std::numpunct<char>>(loc).decimal_point() == '.');
    std::ostringstream os;
    os.imbue(loc);
    os << 1234567;
    CHECK(os.str() == "1234567");
    std::locale global;
    CHECK(global == std::locale::classic());
    return 0;
}
