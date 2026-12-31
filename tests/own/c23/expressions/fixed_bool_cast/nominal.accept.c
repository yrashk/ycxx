// N3220 6.5.2.1 and 6.7.3.3. The cast retains its tag even with a second bool-backed type.
enum Gate : bool { closed, open_gate };
enum Lamp : bool { dark, lit };
static_assert(_Generic((enum Gate)8, enum Gate: 1, enum Lamp: 0, default: 0));
static_assert(_Generic((enum Lamp)-4, enum Gate: 0, enum Lamp: 1, default: 0));
static_assert(_Generic(+(enum Gate)0, int: 1, default: 0));
