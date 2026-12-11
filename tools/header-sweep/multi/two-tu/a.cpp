#include "shared.hpp"
std::map<std::string, int> count_words(const std::vector<std::string>& words) {
    std::map<std::string, int> m;
    for (const auto& w : words) ++m[w];
    return m;
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out(1);
    for (char c : s) {
        if (c == sep) out.emplace_back();
        else out.back() += c;
    }
    return out;
}
Registry<std::string>& names() {
    static Registry<std::string> r;
    return r;
}
