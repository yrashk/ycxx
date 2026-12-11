#include "shared.hpp"
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    auto words = split("the cat and the hat and the bat", ' ');
    CHECK(words.size() == 8);
    auto counts = count_words(words);
    CHECK(counts.size() == 5 && counts.at("the") == 3);
    CHECK(total(counts) == 8);
    CHECK(join(split("a,b,c", ','), '-') == "a-b-c");
    names().add("first");
    names().add(join(words, '_'));
    CHECK(names().size() == 2 && names().items[1].size() == 31);
    std::map<int, double> local{{1, 0.5}, {2, 1.5}};
    CHECK(total(local) == 2.0);
    return 0;
}
