#include <list>
#include <string>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::list<std::string> l{"b", "d", "a"};
    l.push_back("c");
    l.push_front("e");
    CHECK(l.size() == 5 && l.front() == "e");
    l.sort();
    CHECK(l.front() == "a" && l.back() == "e");
    auto it = l.begin();
    ++it;
    l.insert(it, "a2");
    l.remove("d");
    l.unique();
    std::string all;
    for (const auto& s : l) all += s;
    CHECK(all == "aa2bce");
    std::list<std::string> other{"z"};
    l.splice(l.end(), other);
    CHECK(other.empty() && l.back() == "z");
    l.reverse();
    CHECK(l.front() == "z");
    l.erase(l.begin());
    CHECK(l.size() == 5);
    return 0;
}
