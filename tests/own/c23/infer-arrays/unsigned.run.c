// N3096 6.3.1.3 and 6.7.10p23. Native targets have 32-bit unsigned int.
unsigned int masks[] = {-1, +2, -3U, 0};
extern unsigned int masks[];

int main(void) {
    if (sizeof masks != 4 * sizeof(unsigned int)) return 1;
    if (masks[0] != 4294967295U || masks[1] != 2) return 2;
    if (masks[2] != 4294967293U || masks[3] != 0) return 3;
    masks[3] = masks[0] - masks[2];
    return masks[3] != 2;
}
