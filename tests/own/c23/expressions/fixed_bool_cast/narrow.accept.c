// N3220 6.3.1.1, 6.5.2.1, 6.5.5 and 6.7.3.3. Cast results retain their tag until promotion.
enum Octet : unsigned char;
enum Bias : signed short;
static_assert((enum Octet)-2 == 254);
static_assert((enum Bias)-513 == -513);
static_assert(_Generic((enum Octet)258, enum Octet: 1, default: 0));
static_assert(_Generic((enum Bias)257, enum Bias: 1, default: 0));
enum Octet : unsigned char { empty = 0 };
enum Bias : signed short { base = -1 };
static_assert(_Generic(+(enum Octet)258, int: 1, default: 0));
static_assert(_Generic(+(enum Bias)-513, int: 1, default: 0));
static_assert((enum Octet)258 - 3 == -1);
static_assert((enum Bias)-513 + 513 == 0);
static_assert(sizeof(enum Octet) + 7 == 8);
static_assert(sizeof((enum Octet)+7) == 1);
static_assert(alignof(enum Bias) == alignof(short));
