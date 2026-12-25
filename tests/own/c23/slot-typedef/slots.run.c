// N3096 6.7.6.2 and 6.7.8. The typedef names the whole array.
typedef int *Slots[2];

int main(void) {
    int a = 3, b = 7;
    Slots p = {&a, &b};
    *p[1] += *p[0];
    return b != 10;
}
