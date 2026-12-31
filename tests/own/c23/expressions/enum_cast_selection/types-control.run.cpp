// [expr.static.cast] and [dcl.enum]. Each cast produces the named type.
enum Step { back = -1, stay = 0, forward = 1 };
enum Other { low = -1, high = 1 };
static_assert(__is_same(decltype(static_cast<Step>(1)), Step));
static_assert(!__is_same(decltype(static_cast<Step>(1)), Other));
static_assert(!__is_same(decltype(static_cast<Step>(1)), int));
// EXIT: 0
int main() {
    int x = -1;
    int value = static_cast<Step>(x++);
    if (value != -1) return 1;
    if (x != 0) return 2;
    return 0;
}
