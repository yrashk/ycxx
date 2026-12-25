// N3096 6.7.6.2 and 6.9.2. The size of a complete array needs no definition.
typedef int Item;
extern Item *items[2 * 3];
extern int *items[6];
extern const int *const fixed[3];

int main(void) {
    if (sizeof items != 6 * sizeof(int *)) return 1;
    if (sizeof items[0] != sizeof(Item *)) return 2;
    return sizeof fixed != 3 * sizeof(const int *);
}
