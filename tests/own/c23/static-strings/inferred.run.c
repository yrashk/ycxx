// N3096 6.4.5 and 6.7.10. Escape sequences end at the literal boundary.
int main(void) {
    static const signed char low[] = {"\xff" "A\0b"};
    static unsigned char high[] = "\x80" "F";
    if (sizeof low != 5 || sizeof high != 3) return 1;
    if (low[0] != -1 || low[1] != 'A' || low[2] || low[3] != 'b' || low[4]) return 2;
    if (high[0] != 128 || high[1] != 'F' || high[2]) return 3;
    high[2] = 255;
    return high[2] != 255;
}
