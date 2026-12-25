// N3220 6.8.5.3p3.
int select_value(int x, int y) {
    switch (x) {
    case y: //! error
        return 1;
    }
    return 0;
}
