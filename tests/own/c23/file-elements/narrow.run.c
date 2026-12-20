// N3096 6.2.7 and 6.3.1.3. Native targets use 16-bit shorts.
typedef unsigned short Code;
static Code codes[4];
extern unsigned short codes[];
static Code codes[] = {-1, 7};
short offsets[] = {-300, 11, +2,};
extern signed short offsets[3];

int main(void) {
    if (sizeof codes != 8 || sizeof offsets != 6) return 1;
    if (codes[0] != 65535 || codes[1] != 7 || codes[2] || codes[3]) return 2;
    if (offsets[0] != -300 || offsets[1] != 11 || offsets[2] != 2) return 3;
    codes[2] = offsets[0];
    offsets[1] = -500;
    return codes[2] != 65236 || offsets[1] != -500 || codes[3] != 0;
}
