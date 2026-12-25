// N3096 6.3.2.3p3 and 6.5.15p7. A void pointer cast of zero is still
// a null pointer constant. The result can be subscripted as an int pointer.
static int check(int pick, int *p) {
    if (((pick ? p : 0x0UL) != nullptr) != pick) return 1;
    if (((pick ? nullptr : p) == 0) != pick) return 2;
    if (pick)
        return (pick ? p : (void *)0)[1] != 41;
    return (pick ? (void *)0 : p)[1] != 41;
}

int main(void) {
    int values[] = {13, 41};
    if (check(0, values)) return 1;
    if (check(1, values)) return 2;
    return 0;
}
