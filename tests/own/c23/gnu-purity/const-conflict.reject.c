// N3220 6.7.1p5 and 6.7.7.4p14. The annotated declaration changes the result type.
int inspect(int);
long inspect(int) __attribute__((const)); //! error:6
