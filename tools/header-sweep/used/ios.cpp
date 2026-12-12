#include <ios>
#include <sstream>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::stringstream ss;
    ss << std::boolalpha << true << ' ' << std::noboolalpha << false;
    CHECK(ss.str() == "true 0");
    ss.str("");
    ss << std::hex << std::showbase << std::uppercase << 255;
    CHECK(ss.str() == "0XFF");
    std::stringstream in("abc");
    int x = 0;
    in >> x;
    CHECK(in.fail() && !in.bad());
    in.clear();
    CHECK(in.good());
    std::ios_base::fmtflags old = ss.flags();
    ss.setf(std::ios::scientific, std::ios::floatfield);
    CHECK((ss.flags() & std::ios::scientific) != 0);
    ss.flags(old);
    ss.exceptions(std::ios::failbit);
    try { ss.setstate(std::ios::failbit); return 100; } catch (const std::ios_base::failure&) {}
    return 0;
}
