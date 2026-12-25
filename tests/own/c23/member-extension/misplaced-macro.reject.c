#define PREFIX __extension__
struct Packet {
    int lead;
    unsigned int PREFIX code;
    int end;
};
//! error[ycxx]@4:18
//! error[gcc]@1:16
//! error[clang]@4:18
//! error[clang]@4:17
