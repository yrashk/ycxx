// N3096 6.2.7 and 6.7.10. Later declarations retain both inferred bounds.
static int offsets[] = {-3, +8,};
static unsigned int masks[] = {7, -1, 0};
extern unsigned int masks[];
extern int offsets[2];

static void update(int i) {
    offsets[i] = -9;
    masks[i] = 11;
}

int main(void) {
    if (sizeof offsets != 2 * sizeof(int) || sizeof masks != 3 * sizeof(unsigned int)) return 1;
    if (offsets[0] != -3 || offsets[1] != 8) return 2;
    if (masks[0] != 7 || masks[1] != ~0u || masks[2]) return 3;
    update(1);
    return offsets[1] != -9 || masks[1] != 11;
}
