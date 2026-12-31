// N3220 6.5.2.1 and 6.7.3.3. The enum and its underlying type cannot both be associations.
enum Zone : unsigned char { home };
int bad(void) {
    return _Generic(+home, enum Zone: 1, unsigned char: 2, int: 3); //! error:42
}
