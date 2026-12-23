// [dcl.enum]. The implicit successor cannot be represented in unsigned char.
enum Band : unsigned char {
    low = 255,
    high //! error:5
};
