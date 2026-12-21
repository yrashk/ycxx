// N3096 6.4.5 and 6.7.10. Concatenation precedes the check for an exact fit.
const char bytes[3][3] = {"a\0" "b", {"c" "de"}, ""};

int main(void) {
    if (bytes[0][0] != 'a' || bytes[0][1] || bytes[0][2] != 'b') return 1;
    if (bytes[1][0] != 'c' || bytes[1][2] != 'e') return 2;
    return bytes[2][0] || bytes[2][1] || bytes[2][2];
}
