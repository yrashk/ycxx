// N3096 6.5.2.1, 6.5.16p3 and 6.5.16.1. Count evaluations independently of the index returned.
static int select_slot(int *count) {
    *count += 1;
    return 1;
}

int main(void) {
    int count = 0;
    int values[] = {3, 5, 7};
    int result = values[select_slot(&count)] = 19;
    if (count != 1)
        return 1;
    if (result != 19 || values[1] != 19)
        return 2;
    if (values[0] != 3 || values[2] != 7)
        return 3;
    return 0;
}
