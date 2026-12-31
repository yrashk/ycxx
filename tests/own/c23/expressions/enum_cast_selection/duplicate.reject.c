// N3220 6.5.2.1. A compatible pair is forbidden even if neither association matches.
enum Delta { negative = -2, positive = 2 };
enum Count { empty, full };
int bad(void) {
    return _Generic((enum Count)0, enum Delta: 1, int: 2, default: 3); //! error:51
}
