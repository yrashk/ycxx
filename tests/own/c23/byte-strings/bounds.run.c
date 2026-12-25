// N3096 6.7.10. Only the terminating null character may be omitted.
int main(void) {
    signed char exact[3] = "a\0b";
    const unsigned char tag[2] = "xy";
    unsigned char padded[5] = "xy";
    signed char empty[] = "";
    if (sizeof exact != 3 || exact[1] != 0 || exact[2] != 'b') return 1;
    if (sizeof tag != 2 || tag[0] != 'x' || tag[1] != 'y') return 2;
    if (padded[2] || padded[3] || padded[4]) return 3;
    if (sizeof empty != 1 || empty[0]) return 4;
    exact[0] = -7;
    padded[1] = '!';
    return exact[0] != -7 || tag[1] != 'y' || padded[1] != '!';
}
