#include <istream>
#include <sstream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::istringstream in("12 3.5 word\nsecond line\nx");
    int i = 0; double d = 0; std::string w;
    in >> i >> d >> w;
    CHECK(i == 12 && d == 3.5 && w == "word");
    in.ignore(1);
    std::string line;
    std::getline(in, line);
    CHECK(line == "second line");
    CHECK(in.peek() == 'x' && in.get() == 'x');
    CHECK(in.get() == std::char_traits<char>::eof() && in.eof());
    std::istringstream r("abcdef");
    char buf[4] = {};
    r.read(buf, 3);
    CHECK(r.gcount() == 3 && buf[2] == 'c');
    r.unget();
    CHECK(r.get() == 'c');
    return 0;
}
