// N3096 6.7.4. A direct call to an internal inline helper.
static inline unsigned int fold(unsigned int x) {
    return (x << 2) ^ (x >> 1);
}
int main(void) {
    return fold(6) != 27 || fold(1) != 4;
}
