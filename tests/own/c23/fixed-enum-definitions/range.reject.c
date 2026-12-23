// N3096 6.7.2.2p3. The unconverted value exceeds the native unsigned char limit.
enum Band : unsigned char {
    low = 256
};
//! error[ycxx]@3:11
//! error[gcc]@3:11
//! error[clang]@3:5
