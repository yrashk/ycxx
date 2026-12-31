// N3096 6.6 and 6.7.10. The initializer of the unnamed object must be constant.
int input = 11;
int *bad = &(int){input};
//! error@3:19
