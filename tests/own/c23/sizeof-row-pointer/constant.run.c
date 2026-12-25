// N3096 6.6. A pointer size is usable in a constant initializer and a bound.
typedef int Row[3];
static unsigned long width = sizeof(int (*)[1 + 2]);
static unsigned char bytes[sizeof(Row *)];

int main(void) {
    int data[3] = {};
    if (width != sizeof &data) return 1;
    return sizeof bytes != sizeof(int (*)[sizeof(char[3])]);
}
