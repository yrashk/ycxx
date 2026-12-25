// N3096 6.2.7 and 6.9.2. Retain the declared bound and null-fill unused slots.
int value = 17;
extern int *slots[4];
int *slots[];
int *slots[] = {&value, nullptr};

int main(void) {
    if (sizeof slots != 4 * sizeof(int *)) return 1;
    if (slots[1] || slots[2] || slots[3]) return 2;
    slots[3] = slots[0];
    *slots[3] = 23;
    return value != 23;
}
