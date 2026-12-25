// N3220 6.7.1p5 and 6.7.7.4p14. Dropping restrict cannot also remove pointee const.
int read_values(const int *restrict data);
int read_values(int *data); //! error:5
