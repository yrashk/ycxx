// N3096 6.3.2.3p3 and 6.5.15. A null pointer constant preserves the other arm's type.
static int check(int pick, int *p) {
    if (((pick ? 9 - 9 : p) == nullptr) != pick) return 1;
    if (((pick ? p : (void *)(2 - 2)) != nullptr) != pick) return 2;
    if (pick) return (pick ? p : (void *)(3 * 0))[0] != 17;
    return (pick ? (void *)(6 % 3) : p)[0] != 17;
}

int main(void) {
    int value = 17;
    if (check(0, &value)) return 1;
    return check(1, &value);
}
