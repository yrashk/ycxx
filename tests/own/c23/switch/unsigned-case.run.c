// N3220 6.3.1.3p2 and 6.8.5.3p5. Convert the case to the controlling unsigned type.
static int select_value(unsigned value) {
    switch (value) {
    case -1:
        return 11;
    case 0:
        return 7;
    }
    return 3;
}

int main(void) {
    if (select_value(0u - 1u) != 11)
        return 1;
    if (select_value(0u) != 7)
        return 2;
    if (select_value(1u) != 3)
        return 3;
    return 0;
}
