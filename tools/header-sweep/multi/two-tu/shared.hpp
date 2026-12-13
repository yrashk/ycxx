#pragma once
#include <map>
#include <string>
#include <vector>
// Shared by both translation units: an inline function, a function template and a
// class template, each instantiated in both.
inline std::string join(const std::vector<std::string>& parts, char sep) {
    std::string out;
    for (const auto& p : parts) {
        if (!out.empty()) out += sep;
        out += p;
    }
    return out;
}
template <typename K, typename V> V total(const std::map<K, V>& m) {
    V sum{};
    for (const auto& [k, v] : m) sum += v;
    return sum;
}
template <typename T> struct Registry {
    std::vector<T> items;
    void add(T t) { items.push_back(std::move(t)); }
    std::size_t size() const { return items.size(); }
};
std::map<std::string, int> count_words(const std::vector<std::string>& words);
std::vector<std::string> split(const std::string& s, char sep);
Registry<std::string>& names();
