// N3220 6.2.7 and 6.5.2.1. Both tags use int, but only the second is listed.
enum Price { cost = -3 };
enum Rate { discount = -3 };
int bad(void) {
    return _Generic((enum Price)-3, enum Rate: 1); //! error:21
}
