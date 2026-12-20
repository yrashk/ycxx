// PEER: provider.cpp
// N3096 6.2.2 and 6.3.2.1. Array conversion gives the address of the first pointer.
typedef int Item;
extern Item *slots[1 + 2];
extern int *slots[3];
extern const int *views[2];
int observe(void);

int main(void) {
    int **base = slots;
    if (*base != slots[0] || slots[2] != nullptr) return 1;
    if (*views[0] != 7 || *views[1] != 11) return 2;
    *base[1] = 17;
    slots[2] = base[0];
    if (observe()) return 3;
    return *slots[0] != 29 || *views[1] != 17;
}
