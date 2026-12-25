// PEER: provider.cpp
// N3096 6.7.6.3 and 6.5.6. The adjusted pointer advances by one pointer slot.
int exercise(void);
int change(int **slots);

int change(int *slots[]) {
    int **next = slots + 1;
    if (next - slots != 1 || **next != 11) return 1;
    **next = 31;
    *next = slots[0];
    return slots[1] != slots[0];
}

int main(void) {
    return exercise();
}
