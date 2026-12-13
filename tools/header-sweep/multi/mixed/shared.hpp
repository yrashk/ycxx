#pragma once
#include <string>
#include <vector>
#include <stdexcept>
// One translation unit is built by GCC, the other by ycxx; both use the same
// standard library headers, so these types cross the object boundary.
inline int weight(const std::string& s) { return static_cast<int>(s.size()) * 2; }
template <typename T> T largest(const std::vector<T>& v) {
    T best = v.front();
    for (const auto& x : v) if (best < x) best = x;
    return best;
}
std::vector<std::string> tokens(const std::string& s);
int checked_index(const std::vector<int>& v, int i);
