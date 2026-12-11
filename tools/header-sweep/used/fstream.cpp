#include <fstream>
#include <string>
#include <cstdio>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    const char* name = "ycxx-header-sweep-fstream.txt";
    {
        std::ofstream out(name);
        CHECK(out.is_open());
        out << "alpha " << 42 << '\n' << "beta 7\n";
    }
    std::ifstream in(name);
    CHECK(in.good());
    std::string word;
    int n = 0, total = 0;
    while (in >> word >> n) total += n;
    CHECK(total == 49 && word == "beta");
    in.close();
    std::fstream io(name, std::ios::in | std::ios::out | std::ios::app);
    io << "gamma 1\n";
    io.seekg(0);
    std::string line;
    int lines = 0;
    while (std::getline(io, line)) ++lines;
    CHECK(lines == 3);
    io.close();
    std::remove(name);
    return 0;
}
