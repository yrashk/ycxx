#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::string s = "Hello";
    s += ", ";
    s.append("world");
    s.push_back('!');
    CHECK(s == "Hello, world!" && s.size() == 13);
    CHECK(s.find("world") == 7 && s.find('z') == std::string::npos);
    CHECK(s.substr(0, 5) == "Hello" && s.starts_with("Hell") && s.ends_with('!'));
    s.replace(0, 5, "Bye");
    CHECK(s == "Bye, world!");
    s.insert(3, "!!");
    s.erase(3, 2);
    CHECK(s.rfind('o') == 6 && s.contains("world"));
    CHECK(std::to_string(42) + "x" == "42x" && std::stoi("-17") == -17 && std::stod("1.5") == 1.5);
    std::string big(1000, 'a');
    big.resize(10);
    CHECK(big.size() == 10 && big.capacity() >= 10);
    CHECK(std::string("abc") < std::string("abd"));
    using namespace std::string_literals;
    auto lit = "lit"s;
    CHECK(lit.length() == 3 && lit[1] == 'i');
    std::string up = "MiXed";
    for (auto& ch : up) ch = static_cast<char>(ch | 0x20);
    CHECK(up == "mixed");
    return 0;
}
