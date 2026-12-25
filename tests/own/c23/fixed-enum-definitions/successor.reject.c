// N3096 6.7.2.2p3,11. The implicit value would exceed the fixed base.
enum Band : unsigned char {
    low = 255,
    high //! error:5
};
