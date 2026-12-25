// N3096 6.7.8 and 6.7.10. Exercise the array typedef in an object declaration.
int main(void) {
    typedef short Row[3];
    Row a = {2, 5}, b = {};
    b[2] = a[0] + a[1];
    return sizeof(Row) != 3 * sizeof(short) || b[2] != 7 || a[2];
}
