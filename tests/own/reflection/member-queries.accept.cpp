// [meta.reflection.member.queries] A member query excludes static members and preserves declaration order.
// FLAGS: -freflection
// XFAIL: clang Clang 23 does not implement C++26 reflection.
#include <meta>

struct Record {
    int width;
    bool ready;
    static int ignored;
};

consteval bool correct_members() {
    auto members = std::meta::nonstatic_data_members_of(^^Record, std::meta::access_context::unchecked());
    return members.size() == 2
        && std::meta::identifier_of(members[0]) == "width"
        && std::meta::type_of(members[1]) == ^^bool;
}

static_assert(correct_members());
