// N3220 6.8.7.3p1.
int select_value(int x) {
    switch (x) {
    case 1:
        continue; //! error
    }
    return 0;
}
