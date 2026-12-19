// N3096 6.3.1.2 and 6.5.15. Convert the result after evaluating just one arm.
static int check(int pick) {
    int items[] = {0, 1};
    int *p = items;
    bool found = pick ? p++ : nullptr;
    if (found != pick || *p != pick) return 1;
    bool absent = nullptr;
    if (absent != 0 || (bool)nullptr != 0) return 2;
    found = nullptr;
    return found != 0;
}

int main(void) {
    if (check(0)) return 1;
    if (check(1)) return 2;
    return 0;
}
