// N3096 6.5.2.1, 6.5.13-15 and 6.5.17. Only selected calls change the index.
static void step(int *i) {
    ++*i;
}

static int choose(int take, int *i) {
    return take ? step(i), *i : 7;
}

int main(void) {
    int i = 0;
    int data[] = {13, 17, 19};
    if (choose(0, &i) != 7 || i != 0) return 1;
    if (choose(1, &i) != 1 || i != 1) return 2;
    if (!(i || (step(&i), 0)) || i != 1) return 3;
    if (data[step(&i), i] != 19) return 4;
    return i != 2;
}
