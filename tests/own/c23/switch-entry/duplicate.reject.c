// N3096 6.8.4.2. An intervening declaration does not separate case values.
void check(int key) {
    switch (key) {
    case 1:
        int n = 3;
        break;
    case 1: //! error
        break;
    }
}
