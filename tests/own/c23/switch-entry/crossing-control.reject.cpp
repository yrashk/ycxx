// [stmt.dcl]. Direct entry at default would bypass non-vacuous initialization.
int choose(int key) {
    switch (key) {
    case 0:
        int value = 3;
        return value;
    default: //! error
        return 7;
    }
}
