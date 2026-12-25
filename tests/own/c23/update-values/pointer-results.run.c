// N3096 6.5.2.4, 6.5.3.1 and 6.5.6. Each dereference remains within the array.
static int check(const int *p) {
    if (*p++ != 7)
        return 1;
    if (*++p != 29)
        return 2;
    if (*p-- != 29)
        return 3;
    if (*--p != 7)
        return 4;
    if (*p != 7)
        return 5;
    return 0;
}

int main(void) {
    int data[] = {7, 13, 29};
    return check(data);
}
