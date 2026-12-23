// XFAIL: clang #3838 Clang accepts the unconverted negative value despite N3096 6.7.2.2p3.
enum Band : unsigned char {
    low = -1 //! error:11
};
