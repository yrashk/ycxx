// N3096 6.2.4 and 6.9.2. All declarations designate the same zero-initialized array.
static unsigned int counts[3];

static unsigned int *address(void) {
    return counts;
}

extern unsigned int counts[];
static unsigned int counts[3];

int main(void) {
    unsigned int *p = address();
    if (p[0] || p[1] || p[2]) return 1;
    p[1] = 9;
    counts[2] = 7;
    return counts[1] != 9 || p[2] != 7 || p != counts;
}
