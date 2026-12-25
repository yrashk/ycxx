// N3096 6.5.16.2p4. The expression selecting the destination is evaluated once.
static int choose(int *count) {
    *count += 1;
    return 1;
}

int main(void) {
    int count = 0;
    int values[] = {3, 5, 7};
    values[choose(&count)] += 11;
    if (count != 1)
        return 1;
    if (values[1] != 16)
        return 2;
    if (values[0] != 3 || values[2] != 7)
        return 3;
    return 0;
}
