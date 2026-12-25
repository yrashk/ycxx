// N3220 6.7.5 and GNU attributes. The underscored spelling also permits empty parentheses.
static __inline__ __attribute__((__always_inline__())) int square(int x) {
    return x * x;
}
int main(void) {
    return square(5) != 25;
}
