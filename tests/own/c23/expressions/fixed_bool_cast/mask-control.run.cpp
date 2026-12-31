// [expr.static.cast] and [conv.bool]. Convert through the fixed underlying type.
// EXIT: 7
enum Switch : bool { off, on };
int main() {
    volatile int a = 8;
    volatile int b = -4;
    volatile int c = 3;
    volatile int d = 0;
    return static_cast<Switch>(static_cast<bool>(a))
         + 2 * static_cast<Switch>(static_cast<bool>(b))
         + 4 * static_cast<Switch>(static_cast<bool>(c))
         + 8 * static_cast<Switch>(static_cast<bool>(d));
}
