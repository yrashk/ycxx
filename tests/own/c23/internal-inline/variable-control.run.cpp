// [dcl.inline]. C++ permits inline variables as well as functions.
static inline int value = 11;
static inline int next() {
    return ++value;
}

int main() {
    return next() != 12;
}
