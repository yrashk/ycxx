// N3096 6.7.2.2p15, 6.5.1.1p2-4 and 6.7.11. Only the declared type matters.
enum E : int { Zero };
enum E x;
static_assert(_Generic(x, int: 1));
