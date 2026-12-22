// N3220 4p6. GNU pure takes no argument.
int inspect(int) __attribute__((pure(1))); //! error
