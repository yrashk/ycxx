// N3220 6.7.1p5 and 6.7.7.4p14. GNU pure cannot hide a loss of pointee const.
int inspect(const int *) __attribute__((__pure__));
int inspect(int *); //! error:5
