// [meta.define.static] The materialized string is null terminated.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
#include <meta>
#include <string_view>

constexpr auto text = std::define_static_string(std::string_view{"meta"});
static_assert(text[0] == 'm' && text[3] == 'a' && text[4] == '\0');

int main() {
    volatile unsigned index = 1;
    return text[index] == 'e' ? 0 : 1;
}
