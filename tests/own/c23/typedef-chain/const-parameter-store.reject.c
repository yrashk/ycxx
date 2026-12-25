// N3220 6.3.2.1p1, 6.5.17.1p2 and 6.7.9p3.
typedef const int Fixed;
typedef Fixed Reading;
int change(Reading value) {
    value = 4; //! error
    return value;
}
