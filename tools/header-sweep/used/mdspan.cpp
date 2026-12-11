#include <mdspan>
#include <vector>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
int main() {
    std::vector<int> data(12);
    for (int i = 0; i < 12; ++i) data[i] = i;
    std::mdspan m(data.data(), 3, 4);
    CHECK(m.rank() == 2 && m.extent(0) == 3 && m.extent(1) == 4);
    CHECK(m[1, 2] == 6 && m[2, 3] == 11);
    int sum = 0;
    for (std::size_t i = 0; i < m.extent(0); ++i)
        for (std::size_t j = 0; j < m.extent(1); ++j) sum += m[i, j];
    CHECK(sum == 66);
    std::mdspan<int, std::extents<std::size_t, 2, 6>> s(data.data());
    CHECK(s[1, 0] == 6 && s.size() == 12);
    std::mdspan<int, std::dextents<int, 2>, std::layout_left> l(data.data(), 3, 4);
    CHECK(l[1, 2] == 7);
    m[0, 0] = 100;
    CHECK(data[0] == 100);
    return 0;
}
