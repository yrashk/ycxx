// N3220 6.5.7p3,9-10. Both differences count elements, including a one-past endpoint.
static int check(int *base, const int *end) {
    if (end - base != 3)
        return 1;
    if (base - end != -3)
        return 2;
    if (*(base + 2) != 31)
        return 3;
    return 0;
}

int main(void) {
    int values[] = {7, 19, 31};
    return check(values, values + 3);
}
