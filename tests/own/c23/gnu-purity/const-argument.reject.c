// N3220 4p6. GNU const takes no argument.
int inspect(int) __attribute__((__const__(1))); //! error
