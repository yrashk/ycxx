// N3220 6.7.3.2p3 and 6.7.3.4p5. A later definition cannot complete the member in time.
struct Pack {
    struct Unit item;
};
struct Unit { int count; };
//! error[gcc]@3:17
//! error[clang]@3:17
//! error[ycxx]@3:5
