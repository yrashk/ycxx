// N3096 6.7.3. Const qualifies each pointer without freezing the target.
typedef int *Slots[2];
typedef const Slots Fixed;

int main(void) {
    int a = 3, b = 9;
    Fixed items = {&a, &b};
    *items[1] += *items[0];
    return b != 12 || sizeof items != 2 * sizeof(int *);
}
