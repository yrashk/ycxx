#define HAS_TYPE(expression, type) _Generic((expression), type: 1, default: 0)

int main(void) {
    signed _BitInt(2) least = -2;
    _BitInt(2) greatest = 1;
    unsigned _BitInt(1) bit = 1;
    static_assert(HAS_TYPE(least, _BitInt(2)));
    static_assert(HAS_TYPE(least + greatest, _BitInt(2)));
    static_assert(HAS_TYPE(bit + bit, unsigned _BitInt(1)));

    if (least + greatest != -1)
        return 1;
    if (bit + bit != 0)
        return 2;
    return 0;
}
