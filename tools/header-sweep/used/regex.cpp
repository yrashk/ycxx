#include <regex>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::regex date(R"((\d{4})-(\d{2})-(\d{2}))");
    std::smatch m;
    std::string s = "due 2024-03-15 ok";
    CHECK(std::regex_search(s, m, date));
    CHECK(m.size() == 4 && m[1] == "2024" && m[3] == "15");
    CHECK(std::regex_match("abc123", std::regex("[a-z]+[0-9]+")));
    CHECK(!std::regex_match("abc", std::regex("[0-9]+")));
    std::string r = std::regex_replace(std::string("a1b22c333"), std::regex("[0-9]+"), "#");
    CHECK(r == "a#b#c#");
    std::string words = "one two  three";
    std::regex ws("\\s+");
    int count = 0;
    for (std::sregex_token_iterator it(words.begin(), words.end(), ws, -1), end; it != end; ++it) ++count;
    CHECK(count == 3);
    std::regex icase("HELLO", std::regex::icase);
    CHECK(std::regex_search("say hello", icase));
    try { std::regex bad("(unclosed"); return 100; } catch (const std::regex_error&) {}
    return 0;
}
