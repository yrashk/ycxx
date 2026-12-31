// N3220 6.5.2.1, 6.7.3.3 and 6.3.1.1. Test compatibility separately from promotion.
enum Delta : signed short {
    cold = -9,
    check = _Generic(cold, signed short: 3, default: 4),
    lifted = _Generic(+cold, int: 5, default: 6)
};
static_assert(check == 3);
static_assert(lifted == 5);
static_assert(_Generic(cold, enum Delta: 1, default: 0));
static_assert(_Generic(+cold, int: 1, default: 0));
enum Stamp : unsigned int { tick = 1 };
static_assert(_Generic(+tick, unsigned int: 1, default: 0));
