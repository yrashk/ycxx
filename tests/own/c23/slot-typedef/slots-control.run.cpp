// [dcl.typedef] and [dcl.fct]. Array adjustment preserves slot qualification.
typedef int *Pair[2];

void copy(const Pair items) {
    *items[1] = *items[0];
}

int main() {
    int a = 7, b = 0;
    Pair slots = {&a, &b};
    copy(slots);
    return b != 7 || sizeof(Pair) != 2 * sizeof(int *);
}
