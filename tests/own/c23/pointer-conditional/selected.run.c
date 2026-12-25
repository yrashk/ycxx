// N3096 6.5.15p5,7. Only the selected arm may advance its pointer.
static int check(int pick) {
    int a[] = {13, 17};
    const int b[] = {19, 23};
    int *p = a;
    const int *q = b;
    const int *chosen = pick ? p++ : q++;
    if (pick)
        return *chosen != 13 || *p != 17 || *q != 19;
    return *chosen != 19 || *p != 13 || *q != 23;
}

int main(void) {
    if (check(0)) return 1;
    if (check(2)) return 2;
    return 0;
}
