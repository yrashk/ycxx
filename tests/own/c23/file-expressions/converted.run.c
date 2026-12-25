// N3096 6.6 and 6.7.10. Native targets use eight-bit bytes.
static unsigned char bytes[] = {'A', '0' + 3, 17 * 16, (unsigned char)-1};
char text[4] = {'x', '\0', 'z'};
bool flags[] = {1 << 8, 8 - 8, -1 + 0};

int main(void) {
    if (bytes[0] != 'A' || bytes[1] != '3' || bytes[2] != 16 || bytes[3] != 255) return 1;
    if (text[0] != 'x' || text[1] || text[2] != 'z' || text[3]) return 2;
    return !flags[0] || flags[1] || !flags[2];
}
