#include <iosfwd>
#include <sstream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
// A header that only needs the declarations, as an API header would.
void write_greeting(std::ostream& os, const std::string& who);
int read_number(std::istream& is);
void write_greeting(std::ostream& os, const std::string& who) { os << "hi " << who; }
int read_number(std::istream& is) { int n = 0; is >> n; return n; }
int main() {
    std::ostringstream os;
    write_greeting(os, "bob");
    CHECK(os.str() == "hi bob");
    std::istringstream is("123");
    CHECK(read_number(is) == 123);
    std::streamsize n = 5;
    std::streampos p = 0;
    CHECK(n == 5 && p == std::streampos(0));
    return 0;
}
