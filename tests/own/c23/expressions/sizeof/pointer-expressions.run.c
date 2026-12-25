// N3220 6.5.4.4p2. The one-past pointer is never dereferenced at runtime.
static int check(const int *end) {
    if (sizeof end != sizeof(const int *))
        return 1;
    if (sizeof *end != sizeof(int))
        return 2;
    if (sizeof(end - 1) != sizeof end)
        return 3;
    return 0;
}

int main(void) {
    int values[] = {5, 7};
    return check(values + 2);
}
