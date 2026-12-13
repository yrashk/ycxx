#include <scoped_allocator>
#include <vector>
#include <string>
#include <memory>
#define CHECK(...) do { if (!(__VA_ARGS__)) return __LINE__; } while (0)
using Str = std::basic_string<char, std::char_traits<char>, std::allocator<char>>;
using Alloc = std::scoped_allocator_adaptor<std::allocator<Str>>;
int main() {
    std::vector<Str, Alloc> v;
    v.emplace_back("first string long enough to allocate memory");
    v.emplace_back(3, 'x');
    CHECK(v.size() == 2 && v[1] == "xxx");
    Alloc a = v.get_allocator();
    CHECK(a == Alloc{});
    std::scoped_allocator_adaptor<std::allocator<int>> ia;
    int* p = ia.allocate(4);
    ia.construct(p, 5);
    CHECK(*p == 5);
    ia.destroy(p);
    ia.deallocate(p, 4);
    return 0;
}
