// N3096 6.7.10 and 6.9.2. Positional, empty and tentative arrays all permit writes.
static unsigned char octets[] = {-1, 0, 17};
signed char offsets[3] = {-7, 4};
char blank[4] = {};
static unsigned char counts[2];

int main(void) {
    if (sizeof octets != 3 || octets[0] != 255 || octets[1] || octets[2] != 17) return 1;
    if (offsets[0] != -7 || offsets[1] != 4 || offsets[2]) return 2;
    if (blank[0] || blank[3] || counts[0] || counts[1]) return 3;
    octets[1] = 19;
    offsets[2] = -8;
    blank[3] = '!';
    counts[0] = 2;
    return octets[1] != 19 || offsets[2] != -8 || blank[3] != '!' || counts[0] != 2;
}
