// N3220 6.7.3.2 and 6.7.7.3. Adjustment cannot make a flexible record a valid array element.
// FLAGS: -pedantic-errors
struct Packet { int size; unsigned char payload[]; };
int transfer(struct Packet packets[2]);
//! error[ycxx]@4:35
//! error[gcc]@4:28
//! error[clang]@4:35
