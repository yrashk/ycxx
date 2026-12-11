#include <streambuf>
#include <ostream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
// A counting streambuf, as a logging or checksum sink would be written.
class CountingBuf : public std::streambuf {
public:
    std::string seen;
protected:
    int_type overflow(int_type ch) override {
        if (ch != traits_type::eof()) seen.push_back(static_cast<char>(ch));
        return ch;
    }
};
class ArrayBuf : public std::streambuf {
public:
    explicit ArrayBuf(char* b, std::size_t n) { setg(b, b, b + n); }
};
int main() {
    CountingBuf buf;
    std::ostream os(&buf);
    os << "abc" << 12;
    CHECK(buf.seen == "abc12");
    char data[] = "xyz";
    ArrayBuf in(data, 3);
    CHECK(in.sgetc() == 'x' && in.sbumpc() == 'x' && in.sgetc() == 'y');
    CHECK(in.in_avail() == 2);
    return 0;
}
