// N3096 6.2.1, 6.6 and 6.7.2.2. A prior name is visible within and beyond its list.
enum Shift { Left = -3, Center = Left + 3, Right, };
enum Width { Span = Right - Left, DoubleSpan = 2 * Span };
static_assert(Center == 0 && Right == 1);
static_assert(Span == 4 && DoubleSpan == 8);
