// GNU spellings. Both declarations refer to the same internal function.
static __inline int adjust(int);
static __inline__ int adjust(int n) {
    return n - 5;
}

int main(void) {
    return adjust(17) != 12;
}
