#define HAS_TYPE(expression, type) _Generic((expression), type: 1, default: 0)

static_assert(HAS_TYPE(+(signed char)0, int));
static_assert(HAS_TYPE(+(_BitInt(3))0, _BitInt(3)));
static_assert(HAS_TYPE(~(unsigned _BitInt(3))1, unsigned _BitInt(3)));
static_assert(HAS_TYPE((unsigned _BitInt(3))1 << 1, unsigned _BitInt(3)));

int main(void) {
    unsigned _BitInt(3) small = 7;
    _BitInt(4) negative = -3;
    unsigned _BitInt(4) same_width = 9;
    unsigned _BitInt(5) wider = 31;

    static_assert(HAS_TYPE(small + negative, _BitInt(4)));
    static_assert(HAS_TYPE(same_width + negative, unsigned _BitInt(4)));
    static_assert(HAS_TYPE(wider + (_BitInt(4))4, unsigned _BitInt(5)));
    static_assert(HAS_TYPE(small - 10, int));

    if (small + negative != 4)
        return 1;
    if (same_width + negative != 6)
        return 2;
    if (wider + (_BitInt(4))4 != 3)
        return 3;
    if (small - 10 != -3)
        return 4;
    if (~(unsigned _BitInt(3))1 != 6)
        return 5;
    if (small + 1uwb != 0)
        return 6;
    return 0;
}
