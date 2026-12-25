// N3096 6.7.6.1 and 6.7.8. The array alias remains the pointed-to type.
typedef unsigned short Row[5];

int main(void) {
    Row data = {};
    if (sizeof(Row *) != sizeof &data) return 1;
    if (sizeof(const Row *) != sizeof(const unsigned short (*)[5])) return 2;
    typedef int Pair[2];
    return sizeof(Pair *const) != sizeof(int (*)[2]);
}
