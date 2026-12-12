#include <iostream>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::cout << "hello " << 42 << ' ' << 2.5 << std::endl;
    std::cerr << "to stderr\n";
    std::clog << "log line" << '\n';
    std::string s = "value";
    std::cout << s << '\n' << std::flush;
    CHECK(std::cout.good() && std::cerr.good());
    std::ios::sync_with_stdio(false);
    std::cout << "unsynced\n";
    std::cout.flush();
    CHECK(std::cout.good());
    return 0;
}
