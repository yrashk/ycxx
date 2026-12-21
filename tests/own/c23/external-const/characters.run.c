// N3096 6.4.5 and 6.7.10. Distinguish exact fits, embedded zeros and padding.
const char exact[2] = "ab";
const char text[] = "x\0" "y";
const char list[4] = {'a', 0, 'b'};

int main(void) {
    if (sizeof exact != 2 || exact[1] != 'b') return 1;
    if (sizeof text != 4 || text[1] || text[2] != 'y' || text[3]) return 2;
    return list[0] != 'a' || list[1] || list[2] != 'b' || list[3];
}
