// [expr.const.core]: recover the exact object type from a void pointer in constant evaluation.
constexpr int load() {
    int value = 42;
    void* erased = &value;
    return *static_cast<int*>(erased);
}
static_assert(load() == 42);
