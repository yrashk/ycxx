// N3220 6.7.7.4. A definition requires a complete by-value parameter.
struct Event;
int submit(struct Event item) { return 0; }
//! error[ycxx]@3:19
//! error[gcc]@3:25
//! error[clang]@3:25
