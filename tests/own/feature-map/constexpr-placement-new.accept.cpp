// [expr.const.core], [expr.new]: placement new can reuse storage from this evaluation.
// XFAIL: ycxx the constant evaluator cannot reuse storage yet (#321)
using Size = decltype(sizeof(0));
constexpr void* operator new(Size, void* destination) noexcept { return destination; }

constexpr int replace() {
    int value = 0;
    int* p = ::new (static_cast<void*>(&value)) int(42);
    return *p;
}
static_assert(replace() == 42);
