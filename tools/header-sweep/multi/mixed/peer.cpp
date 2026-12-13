#include "shared.hpp"
std::vector<std::string> tokens(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == ' ') { if (!cur.empty()) out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
int checked_index(const std::vector<int>& v, int i) {
    if (i < 0 || i >= static_cast<int>(v.size())) throw std::out_of_range("bad index");
    return v[static_cast<std::size_t>(i)] + weight("ab") + largest(v);
}
