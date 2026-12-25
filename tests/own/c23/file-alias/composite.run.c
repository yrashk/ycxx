// N3096 6.2.7. The typedef supplies a complete bound in either declaration order.
typedef unsigned short Row[4];
extern unsigned short codes[];
Row codes = {1, 2};
extern Row bins;
unsigned short bins[] = {9};
extern unsigned short bins[];

int main(void) {
    if (sizeof codes != sizeof(Row) || sizeof bins != sizeof(Row)) return 1;
    if (codes[0] != 1 || codes[1] != 2 || codes[2] || codes[3]) return 2;
    if (bins[0] != 9 || bins[1] || bins[2] || bins[3]) return 3;
    bins[3] = 11;
    codes[2] = 15;
    return bins[3] != 11 || codes[2] != 15;
}
