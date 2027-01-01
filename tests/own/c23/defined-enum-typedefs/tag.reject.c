// N3096 6.7.2.2, 6.7.2.3 and 6.7.8.
struct Event;
typedef enum Event { Open, Closed } Status;
//! error[gcc]@3:14
//! error[ycxx]@3:14
//! error[clang]@3:9
