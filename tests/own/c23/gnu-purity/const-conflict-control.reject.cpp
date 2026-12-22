// [over.load]. An attributed function cannot overload on its result alone.
int inspect(int);
long inspect(int) __attribute__((__const__)); //! error:6
