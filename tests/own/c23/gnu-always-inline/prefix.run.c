// N3220 6.7.5 and GNU attributes. Check the result independently of inlining.
static inline __attribute__((always_inline)) int double_value(int x) {
    return x * 2;
}
static int offset(int x) {
    return x + 3;
}
int main(void) {
    return offset(double_value(7)) != 17;
}
