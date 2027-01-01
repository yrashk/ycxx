// N3096 6.5.1.1 and 6.7.2.3. The other tag has the same base.
enum Drift : short { Behind = -23 };
enum Drift lag = Behind;
enum Gap : short { Wide = 41 };
typedef enum Gap Offset;
static_assert(_Generic(lag, Offset: 1));
//! error[ycxx]@6:24
//! error[gcc]@6:24
//! error[gcc]@6:15
//! error[clang]@6:24
