// [dcl.link]. Inspect and mutate the arrays defined in the C translation unit.
extern "C" {
extern signed char negative[3];
extern unsigned char positive[5];
extern char payload[2];
}

int main() {
    volatile signed char *s = negative;
    volatile unsigned char *u = positive;
    volatile char *p = payload;
    if (s[0] != -1 || s[1] != 'A' || s[2]) return 1;
    if (u[0] != 128 || u[1] != 'F' || u[2] || u[3] != '!' || u[4]) return 2;
    if (static_cast<unsigned char>(p[0]) != 255 || static_cast<unsigned char>(p[1]) != 128) return 3;
    s[0] = -8;
    u[1] = 200;
    p[0] = 'a';
    return s[0] != -8 || u[1] != 200 || p[0] != 'a';
}
