// N3096 6.7.8. A pointer typedef applies to both names in the declaration.
typedef unsigned short Code;
typedef Code *Handle;
extern unsigned short *first;
Handle first, second;
static Code codes[2];

int main(void) {
    if (first || second) return 1;
    first = codes;
    second = first + 1;
    *first = 300;
    *second = 500;
    return codes[0] != 300 || codes[1] != 500 || second - first != 1;
}
