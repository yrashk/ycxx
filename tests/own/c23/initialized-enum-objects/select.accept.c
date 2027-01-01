// N3096 6.5.1.1 and 6.7.8. Lvalue conversion leaves the enum unpromoted.
enum Drift : short { Behind = -23, Ahead = 41 };
enum Drift lag = Ahead;
typedef enum Drift Offset;
static_assert(_Generic(lag, Offset: 1));
static_assert(_Generic(lag, int: 0, default: 1));
