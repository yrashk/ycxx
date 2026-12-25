// [dcl.link]. Access each exported array through its declared element type.
extern "C" {
extern unsigned short words[3];
extern bool enabled[2];
extern unsigned long long totals[3];
extern long ticks[2];
}

int main() {
    volatile unsigned short *w = words;
    volatile bool *b = enabled;
    volatile unsigned long long *u = totals;
    volatile long *s = ticks;
    if (w[0] != 17 || w[1] != 65535 || w[2] != 9) return 1;
    if (b[0] || !b[1] || u[0] || u[1] || u[2]) return 2;
    if (s[0] != 4294967297L || s[1]) return 3;
    w[1] = 500;
    b[0] = true;
    u[2] = 8589934593ULL;
    s[1] = -3;
    if (w[1] != 500 || !b[0]) return 4;
    return u[2] != 8589934593ULL || s[1] != -3;
}
