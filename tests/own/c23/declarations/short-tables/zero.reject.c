// N3220 §6.7.7.3p1. A written constant bound must be positive.
static const unsigned short table[0];
//! error[gcc]@2:29
//! error[clang]@2:35
//! error[ycxx]@2:35
