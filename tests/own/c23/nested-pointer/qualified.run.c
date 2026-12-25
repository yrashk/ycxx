// N3096 6.3.2.3 and 6.5.15. Only the immediately pointed-to type gains const.
static int check(int pick) {
    int a = 11;
    int b = 13;
    int *first = &a;
    int *second = &b;
    int **p = &first;
    int *const *view = &second;
    int *const *chosen = pick ? p : view;
    **chosen = 17;
    if (pick) return a != 17 || b != 13;
    return a != 11 || b != 17;
}

int main(void) {
    if (check(0)) return 1;
    return check(1);
}
