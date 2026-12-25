// [dcl.inline] and GNU attributes. The result is independent of the inlining decision.
static inline __attribute__((always_inline)) int double_value(int x) {
    return x * 2;
}
int main() {
    return double_value(7) != 14;
}
