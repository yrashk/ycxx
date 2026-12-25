// PEER: owner.cpp
// N3096 6.2.2. The subsequent extern retains the array's internal linkage.
static int slots[2] = {40, 2};
extern int slots[2];

int *external_slots(void);

int main(void) {
    int *other = external_slots();
    if (other == slots) return 1;
    if (slots[0] != 40 || slots[1] != 2) return 2;
    if (other[0] != 6 || other[1] != 7) return 3;
    slots[1] = -8;
    other[0] = 31;
    if (slots[0] != 40 || slots[1] != -8) return 4;
    return external_slots()[0] != 31 || other[1] != 7;
}
