// N3220 6.2.7 and 6.5.2.1. A compatible integer does not identify two enum tags.
enum Mode { first, last };
enum Kind { start, stop };
struct Entry { enum Mode mode; };
int bad(void) {
    return _Generic(&((struct Entry *)0)->mode, enum Kind *: 1); //! error:21
}
