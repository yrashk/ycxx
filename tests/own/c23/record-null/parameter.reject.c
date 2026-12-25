// N3220 6.3.2.3p3 and 6.5.10p2. A runtime int parameter cannot be a null pointer constant.
typedef struct Pending *Handle;
int inspect(int value, Handle p) {
    return value == p; //! error
}
