// [expr.comma] and [expr.const]. C++ permits the evaluated comma here.
constexpr int value = 1 ? 1, 2 : 13;
static_assert(value == 2);

int main() {
    return value != 2;
}
