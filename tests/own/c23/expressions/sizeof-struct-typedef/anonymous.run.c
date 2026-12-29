// N3096 6.5.3.4 and 6.7.8. The unnamed structure has trailing padding.
// EXIT: 0
typedef struct { unsigned long offset; unsigned char flag; } Record;
typedef Record Item;

int main(void) {
    if (sizeof(Item) != 2 * sizeof(unsigned long)) return 1;
    if (sizeof(sizeof(Item)) != sizeof(sizeof(int))) return 2;
    return sizeof(Item) - sizeof(Record) - 1 <= 0;
}
