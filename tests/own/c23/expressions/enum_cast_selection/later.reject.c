// N3220 6.2.1 and 6.7.3.4. A later definition cannot supply a type for this conversion.
int bad(void) {
    return _Generic((enum Mark)0, int: 1, default: 2);
}
enum Mark { first, last };
//! error@3:27
//! error[clang]@3:21
