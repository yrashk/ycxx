// N3096 6.3.1.2 and 6.7.10. Conversion to bool tests the entire source value.
typedef bool Flag;
extern Flag flags[5];
bool flags[] = {256, 0, -2};
static Flag saved[2];

static void change(bool *p) {
    p[0] = 0;
    p[4] = 512;
}

int main(void) {
    if (sizeof flags != 5 * sizeof(bool)) return 1;
    if (!flags[0] || flags[1] || !flags[2] || flags[3] || flags[4]) return 2;
    if (saved[0] || saved[1]) return 3;
    saved[1] = flags[0];
    change(flags);
    return flags[0] || !flags[4] || !saved[1];
}
