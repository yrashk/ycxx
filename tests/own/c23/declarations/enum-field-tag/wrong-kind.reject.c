// N3220 6.2.3 and 6.7.3.4. The existing tag denotes a structure.
struct Phase { int value; };
struct Record {
    enum Phase phase;
};
//! error[ycxx]@4:10
//! error[gcc]@4:10
//! error[gcc]@4:10
//! error[gcc]@4:16
//! error[clang]@4:5
