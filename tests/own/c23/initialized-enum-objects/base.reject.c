// N3096 6.7.2.2p18, 6.7.10 and 6.9.2.
enum State : short { Idle, Active };
enum State : short mode = Idle;
//! error[ycxx]@3:20
//! error[gcc]@3:20
//! error[clang]@3:12
