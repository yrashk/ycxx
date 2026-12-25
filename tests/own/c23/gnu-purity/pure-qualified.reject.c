// N3220 4p6 and 6.7.13.1. A scoped attribute name does not belong in a GNU list.
int inspect(int) __attribute__((gnu::pure)); //! error
