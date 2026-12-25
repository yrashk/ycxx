// N3220 6.8.5.3p3,5. The targets have 32-bit unsigned int.
int duplicate(unsigned value) {
    switch (value) {
    case -1:
        return 1;
    case 0xffffffffu: //! error
        return 2;
    }
    return 0;
}
