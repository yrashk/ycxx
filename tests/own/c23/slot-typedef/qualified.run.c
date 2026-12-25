// N3096 6.7.3 and 6.7.6.3. Const qualifies the pointers, leaving writable targets.
typedef int *Slots[2];

void copy(int *const *items);
void copy(const Slots items) {
    *items[1] = *items[0];
}

int main(void) {
    int src = 12, dst = 0;
    const Slots pair = {&src, &dst};
    if (sizeof pair != 2 * sizeof(int *)) return 1;
    copy(pair);
    return dst != 12;
}
