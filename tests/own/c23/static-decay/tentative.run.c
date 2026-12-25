// N3096 6.6 and 6.9.2. A visible array name suffices before the bound is supplied.
extern unsigned int counts[];
unsigned int *const first = counts;
unsigned int counts[2];
static short saved[3];
static short *slot = saved;

int main(void) {
    if (first != counts || slot != saved || *first || *slot) return 1;
    *first = 7;
    *slot = -23;
    return counts[0] != 7 || saved[0] != -23 || counts[1] || saved[1];
}
