// N3096 6.6p8 and 6.7.11p3. The selected expression reads the variable.
enum Mode : int { Off, On };
extern enum Mode state;
static_assert(_Generic(state, int: state));
//! error[ycxx]@4:36
//! error[gcc]@4:15
//! error[clang]@4:15
