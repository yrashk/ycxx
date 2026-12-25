// N3220 §6.9.3p3. An internal tentative definition requires a complete type.
static const unsigned short table[];
//! error[gcc]@2:29
//! error[clang]@2:29
//! error[ycxx]@2:34
