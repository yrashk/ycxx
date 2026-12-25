// N3096 6.7.10. A short string leaves a zero-filled tail.
int main(void) {
    static const char empty[] = "";
    static unsigned char bytes[5] = {"Q"};
    if (sizeof empty != 1 || empty[0]) return 1;
    if (bytes[0] != 'Q' || bytes[1] || bytes[2] || bytes[3] || bytes[4]) return 2;
    bytes[4] = 200;
    return bytes[3] || bytes[4] != 200;
}
