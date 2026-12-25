// N3096 6.5.1.1 and 6.5.3.2. Only the selected array supplies the address.
int main(void) {
    int a[3] = {2, 3, 5};
    int b[2] = {7, 11};
    if (&(_Generic(0, int: (a), default: b)) != &a) return 1;
    if (sizeof *(&_Generic(0, int: a, default: b)) != sizeof a) return 2;
    (*(&_Generic(0, int: a, default: b)))[0] = 13;
    return a[0] != 13 || b[0] != 7;
}
