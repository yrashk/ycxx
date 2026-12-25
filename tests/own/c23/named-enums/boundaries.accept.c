// N3096 6.2.5 and 6.7.2.2. Representable enumerators have type int.
enum Edge { Bottom = -2147483647 - 1, Next, Top = 2147483647 };
enum Count { Small = 11U, Larger };
static_assert(Next == -2147483647 && Top == 2147483647);
static_assert(Small - 12 < 0 && Larger == 12);
