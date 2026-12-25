// N3096 6.7.4. Repeated inline specifiers have the effect of one.
inline static inline int bump(int n) {
    return n + 1;
}

int main(void) {
    return bump(16) != 17;
}
