#define HAS_TYPE(expression, type) _Generic((expression), type: 1, default: 0)

static_assert(HAS_TYPE(0wb, _BitInt(2)));
static_assert(HAS_TYPE(1WB, _BitInt(2)));
static_assert(HAS_TYPE(2wb, _BitInt(3)));
static_assert(HAS_TYPE(0uwb, unsigned _BitInt(1)));
static_assert(HAS_TYPE(1wbu, unsigned _BitInt(1)));
static_assert(HAS_TYPE(3UWB, unsigned _BitInt(2)));
static_assert(HAS_TYPE(8uwb, unsigned _BitInt(4)));
static_assert(HAS_TYPE(0x100wb, _BitInt(10)));
static_assert(HAS_TYPE(0b100WBU, unsigned _BitInt(3)));
static_assert(0x100wb == 256 && 0b100WBU == 4);
