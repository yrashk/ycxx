// N3096 6.9. The internal function can be defined after its first call.
static inline int twice(int);
static inline int unused(int);

int main(void) {
    return twice(21) != 42;
}

static int twice(int value) {
    return value * 2;
}
