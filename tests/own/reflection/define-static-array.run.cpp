// [meta.define.static] A temporary input range supplies elements for static storage.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
#include <array>
#include <meta>

constexpr auto numbers = std::define_static_array(std::array<int, 3>{4, 7, 9});
static_assert(numbers.size() == 3);
static_assert(numbers[0] == 4 && numbers[2] == 9);

int main() {
    volatile unsigned index = 1;
    return numbers[index] == 7 ? 0 : 1;
}
