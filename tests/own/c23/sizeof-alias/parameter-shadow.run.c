// N3220 6.2.1p4,7 and 6.5.4.4. The parameter is an int expression in the function body.
typedef unsigned char Unit;

static int measure(int Unit) {
    return sizeof(Unit);
}

int main(void) {
    if (measure(19) != sizeof(int))
        return 1;
    if (sizeof(Unit) != 1)
        return 2;
    return 0;
}
