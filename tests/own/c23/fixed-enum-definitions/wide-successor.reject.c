// N3220 6.7.3.3p3,12. Check the maximum before forming a successor at the native width.
enum Wide : unsigned long long {
    maximum = 0xffffffffffffffffULL,
    next //! error:5
};
