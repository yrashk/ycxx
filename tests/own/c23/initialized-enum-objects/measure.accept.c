// N3096 6.5.3.4, 6.7.2.2 and 6.7.10. An initialized object retains its narrow type.
enum Drift : short { Behind = -23, Ahead = 41 };
enum Drift lag = Behind;
typedef enum Drift Offset;
static_assert(sizeof(lag) == sizeof(short));
static_assert(sizeof(lag) == sizeof(Offset));
