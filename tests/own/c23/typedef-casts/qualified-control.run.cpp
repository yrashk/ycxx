// [expr.cast], [expr.type] A scalar prvalue loses top-level qualification.
using Number = const unsigned int;
int main() {
    int value = -1;
    decltype((Number)value) result = 0;
    result = (Number)value;
    return result != 0u - 1u;
}
